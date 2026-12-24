#include "footer_expression.h"
#include "expression_spec.h"

#include <QColor>
#include <QRegularExpression>

#include <algorithm>
#include <limits>
#include <utility>

namespace FooterExpression {
namespace {


QString quoted(const QString& text)
{
    return QStringLiteral("「%1」").arg(text);
}

bool containsLayoutCall(const Node& node)
{
    if (node.kind == Node::Kind::Call) return true;
    if (node.kind == Node::Kind::FString) {
        for (const auto& piece : node.pieces) {
            if (piece.expression && containsLayoutCall(*piece.expression)) return true;
        }
        return false;
    }
    if (node.a && containsLayoutCall(*node.a)) return true;
    if (node.b && containsLayoutCall(*node.b)) return true;
    if (node.c && containsLayoutCall(*node.c)) return true;
    return false;
}

bool containsStyleCall(const Node& node)
{
    if (node.kind == Node::Kind::Style) return true;
    if (node.kind == Node::Kind::FString) {
        for (const auto& piece : node.pieces) {
            if (piece.expression && containsStyleCall(*piece.expression)) return true;
        }
        return false;
    }
    if (node.a && containsStyleCall(*node.a)) return true;
    if (node.b && containsStyleCall(*node.b)) return true;
    if (node.c && containsStyleCall(*node.c)) return true;
    return false;
}

class Parser
{
public:
    Parser(const QString& source, int baseOffset = 0)
        : source_(source), baseOffset_(baseOffset)
    {
    }

    CompileResult parse()
    {
        skipSpaces();
        auto node = parseConditional();
        skipSpaces();
        if (node && !failed_ && position_ != source_.size()) {
            fail(QStringLiteral("多余的内容：%1").arg(quoted(source_.mid(position_, 12))), position_);
        }
        CompileResult result;
        result.ok = node && !failed_;
        result.node = node;
        result.error = error_;
        result.position = baseOffset_ + errorPosition_;
        return result;
    }

private:
    void skipSpaces()
    {
        while (position_ < source_.size() && source_.at(position_).isSpace()) {
            ++position_;
        }
    }

    bool fail(const QString& message, qsizetype position)
    {
        if (!failed_) {
            failed_ = true;
            error_ = message;
            errorPosition_ = int(qMax<qsizetype>(0, position));
        }
        return false;
    }

    bool atEnd() const
    {
        return position_ >= source_.size();
    }

    QChar current() const
    {
        return atEnd() ? QChar{} : source_.at(position_);
    }

    bool startsWith(const char* text) const
    {
        return QStringView(source_).sliced(position_).startsWith(QLatin1StringView(text));
    }

    bool keyword(const char* word) const
    {
        const auto length = qsizetype(qstrlen(word));
        if (QStringView(source_).sliced(position_).first(length) != QLatin1StringView(word)) {
            return false;
        }
        const qsizetype after = position_ + length;
        if (after < source_.size()) {
            const QChar ch = source_.at(after);
            if (ch.isLetterOrNumber() || ch == u'_') {
                return false;
            }
        }
        return true;
    }

    bool consumeKeyword(const char* word)
    {
        skipSpaces();
        if (!keyword(word)) return false;
        position_ += qsizetype(qstrlen(word));
        return true;
    }

    bool consume(const char* op)
    {
        skipSpaces();
        if (!startsWith(op)) return false;
        position_ += qsizetype(qstrlen(op));
        return true;
    }

    bool consumeSingle(QChar ch)
    {
        skipSpaces();
        if (current() != ch) return false;
        ++position_;
        return true;
    }

    using Kind = Node::Kind;

    std::shared_ptr<Node> make(Kind kind)
    {
        auto node = std::make_shared<Node>();
        node->kind = kind;
        return node;
    }

    QChar peekNextNonSpace(qsizetype from) const
    {
        while (from < source_.size() && source_.at(from).isSpace()) ++from;
        return from < source_.size() ? source_.at(from) : QChar{};
    }

    std::shared_ptr<Node> parseConditional()
    {
        auto conditionTrue = parseOr();
        if (!conditionTrue || failed_) return conditionTrue;
        skipSpaces();
        if (!consumeKeyword("if")) return conditionTrue;
        auto condition = parseOr();
        if (!condition || failed_) return {};
        if (!consumeKeyword("else")) {
            fail(QStringLiteral("条件表达式缺少 else"), position_);
            return {};
        }
        auto conditionFalse = parseConditional();
        if (!conditionFalse || failed_) return {};
        auto node = make(Kind::Conditional);
        node->a = conditionTrue;
        node->b = condition;
        node->c = conditionFalse;
        return node;
    }

    std::shared_ptr<Node> parseOr()
    {
        auto left = parseAnd();
        while (left && !failed_ && consumeKeyword("or")) {
            auto right = parseAnd();
            if (!right || failed_) return {};
            auto node = make(Kind::Binary);
            node->text = QStringLiteral("or");
            node->a = std::move(left);
            node->b = std::move(right);
            left = std::move(node);
        }
        return left;
    }

    std::shared_ptr<Node> parseAnd()
    {
        auto left = parseNot();
        while (left && !failed_ && consumeKeyword("and")) {
            auto right = parseNot();
            if (!right || failed_) return {};
            auto node = make(Kind::Binary);
            node->text = QStringLiteral("and");
            node->a = std::move(left);
            node->b = std::move(right);
            left = std::move(node);
        }
        return left;
    }

    std::shared_ptr<Node> parseNot()
    {
        if (consumeKeyword("not")) {
            auto operand = parseNot();
            if (!operand || failed_) return {};
            auto node = make(Kind::Unary);
            node->text = QStringLiteral("not");
            node->a = std::move(operand);
            return node;
        }
        return parseComparison();
    }

    std::shared_ptr<Node> parseComparison()
    {
        auto left = parseAdditive();
        if (!left || failed_) return left;
        skipSpaces();
        for (const char* op : {"==", "!=", "<=", ">=", "<", ">"}) {
            if (!consume(op)) continue;
            auto right = parseAdditive();
            if (!right || failed_) return {};
            auto node = make(Kind::Binary);
            node->text = QString::fromLatin1(op);
            node->a = std::move(left);
            node->b = std::move(right);
            left = std::move(node);
            // Chained comparisons are intentionally parsed as ((a < b) < c), which is rejected by typing later.
            break;
        }
        return left;
    }

    std::shared_ptr<Node> parseAdditive()
    {
        auto left = parseMultiplicative();
        while (left && !failed_) {
            skipSpaces();
            QString op;
            if (current() == u'+' || current() == u'-') {
                op = QString(current());
                ++position_;
            } else {
                break;
            }
            auto right = parseMultiplicative();
            if (!right || failed_) return {};
            auto node = make(Kind::Binary);
            node->text = op;
            node->a = std::move(left);
            node->b = std::move(right);
            left = std::move(node);
        }
        return left;
    }

    std::shared_ptr<Node> parseMultiplicative()
    {
        auto left = parseUnary();
        while (left && !failed_) {
            skipSpaces();
            QString op;
            if (startsWith("//")) {
                op = QStringLiteral("//");
                position_ += 2;
            } else if (current() == u'*' || current() == u'%') {
                op = QString(current());
                ++position_;
            } else {
                break;
            }
            auto right = parseUnary();
            if (!right || failed_) return {};
            auto node = make(Kind::Binary);
            node->text = op;
            node->a = std::move(left);
            node->b = std::move(right);
            left = std::move(node);
        }
        return left;
    }

    std::shared_ptr<Node> parseUnary()
    {
        skipSpaces();
        if (current() == u'+' || current() == u'-') {
            const QString op = QString(current());
            ++position_;
            auto operand = parseUnary();
            if (!operand || failed_) return {};
            if (op == u"+") return operand;
            auto node = make(Kind::Unary);
            node->text = op;
            node->a = std::move(operand);
            return node;
        }
        return parsePrimary();
    }

    std::shared_ptr<Node> parsePrimary()
    {
        skipSpaces();
        if (atEnd()) {
            fail(QStringLiteral("表达式不完整"), position_);
            return {};
        }
        if (consumeSingle(u'(')) {
            auto inner = parseConditional();
            if (!inner || failed_) return {};
            if (!consumeSingle(u')')) {
                fail(QStringLiteral("缺少右括号 )"), position_);
                return {};
            }
            return inner;
        }
        const QChar ch = current();
        if (ch.isDigit()) {
            const qsizetype start = position_;
            qlonglong value = 0;
            while (!atEnd() && current().isDigit()) {
                const int digit = current().digitValue();
                if (value > (std::numeric_limits<qlonglong>::max() - digit) / 10) {
                    fail(QStringLiteral("整数过大"), start);
                    return {};
                }
                value = value * 10 + digit;
                ++position_;
            }
            if (!atEnd() && (current().isLetter() || current() == u'_')) {
                fail(QStringLiteral("数字后缺少运算符"), position_);
                return {};
            }
            auto node = make(Kind::Integer);
            node->integer = value;
            return node;
        }
        if ((ch == u'f' || ch == u'F') && position_ + 1 < source_.size()
            && (source_.at(position_ + 1) == u'"' || source_.at(position_ + 1) == u'\'')) {
            return parseFString();
        }
        if (ch == u'"' || ch == u'\'') {
            return parseString();
        }
        if (ch.isLetter() || ch == u'_') {
            const qsizetype start = position_;
            while (!atEnd() && (current().isLetterOrNumber() || current() == u'_')) ++position_;
            const QString name = source_.mid(start, position_ - start);
            const auto* function = ExpressionSpec::function(name);
            if (function && function->kind == ExpressionSpec::FunctionKind::LineStyle) {
                skipSpaces();
                if (current() != u'(') {
                    fail(QStringLiteral("%1 是线条样式函数，需要使用括号，例如 %1(\"...\")").arg(name), position_);
                    return {};
                }
                ++position_;
                skipSpaces();
                std::shared_ptr<Node> content;
                if (current() == u')') {
                    ++position_;
                    content = make(Kind::String);
                    content->text.clear();
                } else {
                    content = parseConditional();
                    if (!content || failed_) return {};
                    skipSpaces();
                    double width = 0.5;
                    QString color = QStringLiteral("#000000");
                    if (!atEnd() && current() == u',') {
                        ++position_;
                        skipSpaces();
                        const qsizetype numberStart = position_;
                        QString number;
                        while (!atEnd() && (current().isDigit() || current() == u'.')) {
                            number += current();
                            ++position_;
                        }
                        bool numberOk = false;
                        width = number.toDouble(&numberOk);
                        if (number.isEmpty() || !numberOk || width < 0.25 || width > 12.0) {
                            fail(QStringLiteral("线条粗细需为 0.25 到 12 之间的数字（单位 pt），例如 0.5"), numberStart);
                            return {};
                        }
                        skipSpaces();
                        if (!atEnd() && current() == u',') {
                            ++position_;
                            skipSpaces();
                            if (atEnd() || (current() != u'\"' && current() != u'\'')) {
                                fail(QStringLiteral("线条颜色需要带引号，例如 \"#888888\""), position_);
                                return {};
                            }
                            const auto colorNode = parseString();
                            if (!colorNode || failed_) return {};
                            const QColor parsedColor(colorNode->text);
                            if (!parsedColor.isValid()) {
                                fail(QStringLiteral("无法识别线条颜色 %1").arg(quoted(colorNode->text)), position_);
                                return {};
                            }
                            color = parsedColor.name(QColor::HexRgb);
                            skipSpaces();
                        }
                    }
                    if (!consumeSingle(u')')) {
                        fail(QStringLiteral("%1(...) 缺少右括号 )").arg(name), position_);
                        return {};
                    }
                    auto node = make(Kind::Style);
                    node->text = name;
                    node->a = std::move(content);
                    node->borderWidth = width;
                    node->borderColor = std::move(color);
                    return node;
                }
                auto node = make(Kind::Style);
                node->text = name;
                node->a = std::move(content);
                return node;
            }
            if (function && function->kind == ExpressionSpec::FunctionKind::Layout) {
                skipSpaces();
                if (current() != u'(') {
                    fail(QStringLiteral("%1 是布局函数，需要使用括号，例如 %1(\"...\")").arg(name), position_);
                    return {};
                }
                ++position_;
                skipSpaces();
                std::shared_ptr<Node> argument;
                if (current() == u')') {
                    ++position_;
                    auto empty = make(Kind::String);
                    empty->text.clear();
                    argument = std::move(empty);
                } else {
                    argument = parseConditional();
                    if (!argument || failed_) return {};
                    if (!consumeSingle(u')')) {
                        fail(QStringLiteral("%1(...) 缺少右括号 )").arg(name), position_);
                        return {};
                    }
                }
                if (containsLayoutCall(*argument)) {
                    fail(QStringLiteral("left()/middle()/right() 不能嵌套使用"), start);
                    return {};
                }
                auto node = make(Kind::Call);
                node->text = name;
                node->a = std::move(argument);
                return node;
            }
            if (name == u"True" || name == u"true") {
                auto node = make(Kind::Boolean);
                node->boolean = true;
                return node;
            }
            if (name == u"False" || name == u"false") {
                auto node = make(Kind::Boolean);
                node->boolean = false;
                return node;
            }
            if (!ExpressionSpec::variable(name)) {
                fail(QStringLiteral("未知变量 %1；可用变量：%2")
                    .arg(quoted(name), ExpressionSpec::documentedVariableNames().join(QStringLiteral("、"))), start);
                return {};
            }
            auto node = make(Kind::Variable);
            node->text = name;
            return node;
        }
        fail(QStringLiteral("无法识别的字符：%1").arg(quoted(QString(ch))), position_);
        return {};
    }

    QChar parseEscape()
    {
        if (atEnd()) {
            fail(QStringLiteral("转义序列不完整"), position_);
            return {};
        }
        const QChar ch = source_.at(position_++);
        switch (ch.unicode()) {
        case 'n': return u'\n';
        case 't': return u'\t';
        case 'r': return u'\r';
        case '\\': return u'\\';
        case '\'': return u'\'';
        case '"': return u'"';
        case '{': return u'{';
        case '}': return u'}';
        default: return ch;
        }
    }

    std::shared_ptr<Node> parseString()
    {
        const QChar quote = source_.at(position_++);
        QString value;
        while (!atEnd()) {
            const QChar ch = source_.at(position_++);
            if (ch == quote) {
                auto node = make(Kind::String);
                node->text = value;
                return node;
            }
            if (ch == u'\\') {
                const QChar escaped = parseEscape();
                if (failed_) return {};
                value += escaped;
            } else {
                value += ch;
            }
        }
        fail(QStringLiteral("字符串没有结束引号"), position_);
        return {};
    }

    static bool validFormatSpec(const QString& spec)
    {
        if (spec.isEmpty() || spec == u"d" || spec == u"roman" || spec == u"ROMAN" || spec == u"s") {
            return true;
        }
        static const QRegularExpression digits(QStringLiteral(R"(^0?[0-9]{1,3}d$)"));
        return digits.match(spec).hasMatch();
    }

    std::shared_ptr<Node> parseFString()
    {
        ++position_; // f
        const QChar quote = source_.at(position_++);
        return parseTemplateBody(true, quote);
    }

    std::shared_ptr<Node> parseTemplateBody(bool withQuote, QChar quote)
    {
        QList<Piece> pieces;
        QString literal;
        const auto flushLiteral = [&] {
            if (!literal.isEmpty()) {
                Piece piece;
                piece.literal = std::exchange(literal, {});
                pieces.append(std::move(piece));
            }
        };
        const auto finish = [&] {
            flushLiteral();
            auto node = make(Kind::FString);
            node->pieces = std::move(pieces);
            return node;
        };
        while (true) {
            if (atEnd()) {
                if (!withQuote) return finish();
                fail(QStringLiteral("字符串没有结束引号"), position_);
                return {};
            }
            const QChar ch = source_.at(position_++);
            if (withQuote && ch == quote) {
                return finish();
            }
            if (quoted && ch == u'\\') {
                const QChar escaped = parseEscape();
                if (failed_) return {};
                literal += escaped;
                continue;
            }
            if (ch == u'{') {
                if (!atEnd() && source_.at(position_) == u'{') {
                    ++position_;
                    literal += u'{';
                    continue;
                }
                flushLiteral();
                const qsizetype expressionStart = position_;
                qsizetype colon = -1;
                int parentheses = 0;
                bool inQuote = false;
                QChar quoteChar;
                bool closed = false;
                while (!atEnd()) {
                    const QChar inner = source_.at(position_);
                    if (inQuote) {
                        if (inner == u'\\') {
                            position_ += 2;
                            continue;
                        }
                        if (inner == quoteChar) {
                            inQuote = false;
                        }
                        ++position_;
                        continue;
                    }
                    if (inner == u'"' || inner == u'\'') {
                        inQuote = true;
                        quoteChar = inner;
                        ++position_;
                        continue;
                    }
                    if (inner == u'(') ++parentheses;
                    if (inner == u')') --parentheses;
                    if (inner == u':' && parentheses == 0 && colon < 0) {
                        colon = position_;
                    }
                    if (inner == u'}' && parentheses == 0) {
                        closed = true;
                        break;
                    }
                    ++position_;
                }
                if (!closed) {
                    fail(QStringLiteral("花括号中的表达式缺少右花括号 }"), expressionStart);
                    return {};
                }
                const qsizetype expressionEnd = colon >= 0 ? colon : position_;
                const QString expressionText = source_.mid(expressionStart, expressionEnd - expressionStart).trimmed();
                const QString formatSpec = colon >= 0 ? source_.mid(colon + 1, position_ - colon - 1).trimmed() : QString{};
                if (expressionText.isEmpty()) {
                    fail(QStringLiteral("花括号中的表达式为空"), expressionStart);
                    return {};
                }
                if (!validFormatSpec(formatSpec)) {
                    fail(QStringLiteral("不支持的格式说明：%1").arg(quoted(formatSpec)), colon + 1);
                    return {};
                }
                Parser nested(expressionText, baseOffset_ + int(expressionStart));
                const auto compiled = nested.parse();
                if (!compiled.ok) {
                    fail(compiled.error, qMax<qsizetype>(0, compiled.position - baseOffset_));
                    return {};
                }
                Piece piece;
                piece.expression = std::const_pointer_cast<Node>(compiled.node);
                piece.formatSpec = formatSpec;
                pieces.append(std::move(piece));
                ++position_; // closing }
                continue;
            }
            if (ch == u'}') {
                if (!atEnd() && source_.at(position_) == u'}') {
                    ++position_;
                    literal += u'}';
                    continue;
                }
                fail(QStringLiteral("模板中有单独的右花括号 }；需要写成 }}"), position_ - 1);
                return {};
            }
            literal += ch;
        }
    }

public:
    CompileResult parseTemplate()
    {
        const auto node = parseTemplateBody(false, QChar{});
        CompileResult result;
        result.ok = node && !failed_;
        result.node = node;
        result.error = error_;
        result.position = baseOffset_ + errorPosition_;
        return result;
    }

private:
    const QString& source_;
    qsizetype position_ = 0;
    int baseOffset_ = 0;
    bool failed_ = false;
    QString error_;
    qsizetype errorPosition_ = 0;
};

struct EvalContext
{
    const Context& context;
    QString error;
    int position = 0;

    bool fail(const QString& message, int pos = 0)
    {
        if (error.isEmpty()) {
            error = message;
            position = pos;
        }
        return false;
    }
};

qlonglong numeric(const Value& value, EvalContext& state, bool* ok)
{
    if (value.type == ValueType::Int) {
        *ok = true;
        return value.integer;
    }
    if (value.type == ValueType::Bool) {
        *ok = true;
        return value.boolean ? 1 : 0;
    }
    *ok = false;
    state.fail(QStringLiteral("此处需要数字，但得到了字符串"));
    return 0;
}

bool stringValue(const Value& value, EvalContext& state, bool* ok)
{
    if (value.type == ValueType::String) {
        *ok = true;
        return true;
    }
    *ok = false;
    state.fail(QStringLiteral("此处需要字符串，但得到了数字"));
    return false;
}

QString romanNumber(qlonglong number, bool upper)
{
    if (number <= 0 || number > 3999) return QString::number(number);
    static const std::pair<int, const char*> values[] = {
        {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"},
        {50, "L"}, {40, "XL"}, {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"},
    };
    QString result;
    for (const auto& [value, symbol] : values) {
        while (number >= value) {
            result += QString::fromLatin1(symbol);
            number -= value;
        }
    }
    return upper ? result : result.toLower();
}

QString formatValue(const Value& value, const QString& spec, EvalContext& state)
{
    if (value.type == ValueType::Layout) {
        state.fail(QStringLiteral("布局函数 left()/middle()/right() 不能嵌套在文本模板中"));
        return {};
    }
    if (value.type == ValueType::String) {
        if (spec.isEmpty() || spec == u"s") return value.string;
        state.fail(QStringLiteral("字符串不能使用格式 %1").arg(quoted(spec)));
        return {};
    }
    bool ok = false;
    const qlonglong number = numeric(value, state, &ok);
    if (!ok) return {};
    if (spec.isEmpty() || spec == u"d") return QString::number(number);
    if (spec == u"roman") return romanNumber(number, false);
    if (spec == u"ROMAN") return romanNumber(number, true);
    static const QRegularExpression padded(QStringLiteral(R"(^(0?)([0-9]{1,3})d$)"));
    const auto match = padded.match(spec);
    if (match.hasMatch()) {
        const int width = match.captured(2).toInt();
        const QString digits = QString::number(number < 0 ? -number : number);
        const int padding = qMax(0, width - int(digits.size()));
        const QString prefix = number < 0 ? QStringLiteral("-") : QString{};
        return prefix + (match.captured(1) == u"0" ? QString(padding, u'0') : QString(padding, u' ')) + digits;
    }
    state.fail(QStringLiteral("不支持的格式说明：%1").arg(quoted(spec)));
    return {};
}

EvalResult evalNode(const Node& node, EvalContext& state)
{
    EvalResult result;
    const auto finish = [&](Value value) {
        if (state.error.isEmpty()) {
            result.ok = true;
            result.value = std::move(value);
        } else {
            result.ok = false;
            result.error = state.error;
            result.position = state.position;
        }
        return result;
    };
    switch (node.kind) {
    case Node::Kind::Integer:
        return finish(Value::fromInt(node.integer));
    case Node::Kind::Boolean:
        return finish(Value::fromBool(node.boolean));
    case Node::Kind::String:
        return finish(Value::fromString(node.text));
    case Node::Kind::Variable: {
        const auto* spec = ExpressionSpec::variable(node.text);
        if (!spec) {
            state.fail(QStringLiteral("未知变量 %1").arg(quoted(node.text)));
            return finish({});
        }
        const auto& c = state.context;
        switch (spec->id) {
        case ExpressionSpec::VariableId::Page: return finish(Value::fromInt(c.page));
        case ExpressionSpec::VariableId::Pages: return finish(Value::fromInt(c.pages));
        case ExpressionSpec::VariableId::Index: return finish(Value::fromInt(c.index));
        case ExpressionSpec::VariableId::Section: return finish(Value::fromInt(c.section));
        case ExpressionSpec::VariableId::SectionIndex:
            return finish(Value::fromInt(c.section - 1));
        case ExpressionSpec::VariableId::Sections: return finish(Value::fromInt(c.sections));
        case ExpressionSpec::VariableId::SectionPageIndex:
            return finish(Value::fromInt(c.sectionPageIndex));
        case ExpressionSpec::VariableId::SectionPages:
            return finish(Value::fromInt(c.sectionPages));
        case ExpressionSpec::VariableId::LegacyPageText:
            return finish(Value::fromString(c.pageText));
        }
        state.fail(QStringLiteral("未知变量 %1").arg(quoted(node.text)));
        return finish({});
    }
    case Node::Kind::FString: {
        QString text;
        for (const auto& piece : node.pieces) {
            if (!piece.literal.isEmpty()) {
                text += piece.literal;
            }
            if (!piece.expression) continue;
            const auto value = evalNode(*piece.expression, state);
            if (!value.ok) return finish({});
            const QString formatted = formatValue(value.value, piece.formatSpec, state);
            if (!state.error.isEmpty()) return finish({});
            text += formatted;
        }
        return finish(Value::fromString(text));
    }
    case Node::Kind::Unary: {
        const auto operand = evalNode(*node.a, state);
        if (!operand.ok) return finish({});
        if (node.text == u"not") return finish(Value::fromBool(!operand.value.truthy()));
        bool ok = false;
        const qlonglong number = numeric(operand.value, state, &ok);
        if (!ok) return finish({});
        return finish(Value::fromInt(node.text == u"-" ? -number : number));
    }
    case Node::Kind::Binary: {
        if (node.text == u"and" || node.text == u"or") {
            const auto left = evalNode(*node.a, state);
            if (!left.ok) return finish({});
            const bool truth = left.value.truthy();
            if (node.text == u"and" && !truth) return finish(Value::fromBool(false));
            if (node.text == u"or" && truth) return finish(Value::fromBool(true));
            const auto right = evalNode(*node.b, state);
            if (!right.ok) return finish({});
            return finish(Value::fromBool(right.value.truthy()));
        }
        const auto left = evalNode(*node.a, state);
        if (!left.ok) return finish({});
        const auto right = evalNode(*node.b, state);
        if (!right.ok) return finish({});
        const auto& op = node.text;
        if (op == u"+") {
            if (left.value.type == ValueType::Layout || right.value.type == ValueType::Layout) {
                if (left.value.type != ValueType::Layout || right.value.type != ValueType::Layout) {
                    state.fail(QStringLiteral("布局只能与布局相加"));
                    return finish({});
                }
                return finish(Value::fromLayout(left.value.left + right.value.left,
                    left.value.middle + right.value.middle, left.value.right + right.value.right));
            }
            if (left.value.type == ValueType::String || right.value.type == ValueType::String) {
                bool lok = false, rok = false;
                stringValue(left.value, state, &lok);
                stringValue(right.value, state, &rok);
                if (!lok || !rok) return finish({});
                return finish(Value::fromString(left.value.string + right.value.string));
            }
            bool lok = false, rok = false;
            const auto l = numeric(left.value, state, &lok);
            const auto r = numeric(right.value, state, &rok);
            if (!lok || !rok) return finish({});
            return finish(Value::fromInt(l + r));
        }
        if (op == u"-" || op == u"*" || op == u"//" || op == u"%") {
            bool lok = false, rok = false;
            const auto l = numeric(left.value, state, &lok);
            const auto r = numeric(right.value, state, &rok);
            if (!lok || !rok) return finish({});
            if ((op == u"//" || op == u"%") && r == 0) {
                state.fail(QStringLiteral("除数不能为 0"));
                return finish({});
            }
            if (op == u"-") return finish(Value::fromInt(l - r));
            if (op == u"*") return finish(Value::fromInt(l * r));
            qlonglong quotient = l / r;
            if ((l % r != 0) && ((l < 0) != (r < 0))) --quotient;
            if (op == u"//") return finish(Value::fromInt(quotient));
            return finish(Value::fromInt(l - quotient * r));
        }
        if (op == u"==" || op == u"!=" || op == u"<" || op == u"<=" || op == u">" || op == u">=") {
            if (left.value.type == ValueType::String || right.value.type == ValueType::String) {
                if (left.value.type != ValueType::String || right.value.type != ValueType::String) {
                    if (op == u"==") return finish(Value::fromBool(false));
                    if (op == u"!=") return finish(Value::fromBool(true));
                    state.fail(QStringLiteral("字符串与数字不能比较大小"));
                    return finish({});
                }
                const auto& l = left.value.string;
                const auto& r = right.value.string;
                if (op == u"==") return finish(Value::fromBool(l == r));
                if (op == u"!=") return finish(Value::fromBool(l != r));
                if (op == u"<") return finish(Value::fromBool(l < r));
                if (op == u"<=") return finish(Value::fromBool(l <= r));
                if (op == u">") return finish(Value::fromBool(l > r));
                return finish(Value::fromBool(l >= r));
            }
            bool lok = false, rok = false;
            const auto l = numeric(left.value, state, &lok);
            const auto r = numeric(right.value, state, &rok);
            if (!lok || !rok) return finish({});
            if (op == u"==") return finish(Value::fromBool(l == r));
            if (op == u"!=") return finish(Value::fromBool(l != r));
            if (op == u"<") return finish(Value::fromBool(l < r));
            if (op == u"<=") return finish(Value::fromBool(l <= r));
            if (op == u">") return finish(Value::fromBool(l > r));
            return finish(Value::fromBool(l >= r));
        }
        state.fail(QStringLiteral("不支持的运算符 %1").arg(quoted(op)));
        return finish({});
    }
    case Node::Kind::Call: {
        const auto argument = evalNode(*node.a, state);
        if (!argument.ok) return finish({});
        if (argument.value.type == ValueType::Layout) {
            state.fail(QStringLiteral("left()/middle()/right() 不能嵌套使用"));
            return finish({});
        }
        const QString text = argument.value.text();
        if (node.text == u"left") return finish(Value::fromLayout(text, {}, {}));
        if (node.text == u"middle") return finish(Value::fromLayout({}, text, {}));
        if (node.text == u"right") return finish(Value::fromLayout({}, {}, text));
        state.fail(QStringLiteral("未知函数 %1").arg(node.text));
        return finish({});
    }
    case Node::Kind::Conditional: {
        const auto condition = evalNode(*node.b, state);
        if (!condition.ok) return finish({});
        return evalNode(condition.value.truthy() ? *node.a : *node.c, state);
    }
    }
    state.fail(QStringLiteral("无效表达式"));
    return finish({});
}

}

Value Value::fromInt(qlonglong value)
{
    Value result;
    result.type = ValueType::Int;
    result.integer = value;
    return result;
}

Value Value::fromBool(bool value)
{
    Value result;
    result.type = ValueType::Bool;
    result.boolean = value;
    return result;
}

Value Value::fromString(QString value)
{
    Value result;
    result.type = ValueType::String;
    result.string = std::move(value);
    return result;
}

Value Value::fromLayout(QString left, QString middle, QString right)
{
    Value result;
    result.type = ValueType::Layout;
    result.left = std::move(left);
    result.middle = std::move(middle);
    result.right = std::move(right);
    return result;
}

QString Value::text() const
{
    switch (type) {
    case ValueType::Int: return QString::number(integer);
    case ValueType::Bool: return boolean ? QStringLiteral("True") : QStringLiteral("False");
    case ValueType::String: return string;
    case ValueType::Layout: return middle;
    }
    return {};
}

bool Value::truthy() const
{
    switch (type) {
    case ValueType::Int: return integer != 0;
    case ValueType::Bool: return boolean;
    case ValueType::String: return !string.isEmpty();
    case ValueType::Layout: return !left.isEmpty() || !middle.isEmpty() || !right.isEmpty();
    }
    return false;
}

CompileResult normalizeStyle(CompileResult result)
{
    if (!result.ok || !result.node) return result;
    const Node* root = result.node.get();
    while (root && root->kind == Node::Kind::Style) {
        const auto* function = ExpressionSpec::function(root->text);
        if (!function || function->kind != ExpressionSpec::FunctionKind::LineStyle
            || function->styleSlot == ExpressionSpec::StyleSlot::None) {
            result.ok = false;
            result.error = QStringLiteral("不支持的样式函数 %1").arg(quoted(root->text));
            result.node.reset();
            return result;
        }
        const bool top = function->styleSlot == ExpressionSpec::StyleSlot::Top;
        BorderLine& line = top ? result.style.top : result.style.bottom;
        if (line.enabled) {
            result.ok = false;
            result.error = QStringLiteral("同一侧不能重复设置线条样式");
            result.node.reset();
            return result;
        }
        line.enabled = true;
        line.width = root->borderWidth;
        line.color = root->borderColor;
        root = root->a.get();
    }
    if (!root) {
        result.ok = false;
        result.error = QStringLiteral("线条样式缺少内容");
        result.node.reset();
        return result;
    }
    if (containsStyleCall(*root)) {
        result.ok = false;
        result.error = QStringLiteral("line_above()/line_below() 只能放在整个表达式最外层");
        result.node.reset();
        return result;
    }
    result.node = std::shared_ptr<const Node>(result.node, root);
    return result;
}

CompileResult compile(const QString& source)
{
    const auto trimmed = source.trimmed();
    if (trimmed.isEmpty()) {
        CompileResult result;
        result.ok = false;
        result.error = QStringLiteral("表达式不能为空");
        return result;
    }
    Parser parser(source);
    const auto expression = parser.parse();
    if (expression.ok) return normalizeStyle(expression);

    if (source.contains(u'{') || source.contains(u'}')) {
        Parser templateParser(source);
        return normalizeStyle(templateParser.parseTemplate());
    }
    static const QRegularExpression expressionStart = [] {
        QStringList names = ExpressionSpec::variableNames();
        names += ExpressionSpec::functionNames();
        std::sort(names.begin(), names.end(), [](const QString& left, const QString& right) {
            return left.size() > right.size();
        });
        QStringList escaped;
        for (const auto& name : names) escaped.append(QRegularExpression::escape(name));
        return QRegularExpression(QStringLiteral(R"(^(?:(?:%1)\b|True\b|False\b|not\b))")
            .arg(escaped.join(u'|')));
    }();
    const bool looksLikeExpression = expressionStart.match(trimmed).hasMatch()
        || trimmed.startsWith(u'(') || trimmed.startsWith(u'"') || trimmed.startsWith(u'\'')
        || (trimmed.size() > 1 && (trimmed.at(0) == u'f' || trimmed.at(0) == u'F')
            && (trimmed.at(1) == u'"' || trimmed.at(1) == u'\''))
        || trimmed.front().isDigit() || trimmed.front() == u'-' || trimmed.front() == u'+';
    if (looksLikeExpression) return expression;

    Parser templateParser(source);
    const auto templated = normalizeStyle(templateParser.parseTemplate());
    if (templated.ok) return templated;
    return expression;
}

EvalResult evaluate(const Node& node, const Context& context)
{
    EvalContext state{context};
    return evalNode(node, state);
}

EvalResult evaluate(const QString& source, const Context& context)
{
    const auto compiled = compile(source);
    if (!compiled.ok) {
        EvalResult result;
        result.ok = false;
        result.error = compiled.error;
        result.position = compiled.position;
        return result;
    }
    return evaluate(*compiled.node, context);
}

QStringList variableNames()
{
    return ExpressionSpec::documentedVariableNames();
}

}
