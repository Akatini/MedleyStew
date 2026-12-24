#include "footer_word.h"
#include "expression_spec.h"
#include "footer_expression.h"
#include "page_header_footer.h"

#include <QRegularExpression>
#include <QTextDocument>

#include <optional>

namespace FooterWord {
namespace {

using Node = FooterExpression::Node;
using Value = FooterExpression::Value;
using Kind = Node::Kind;

enum class ExprType { Int, Bool, String, Layout };

struct WordContext {
    int sectionIndex = 0;
    int sectionCount = 1;
    bool firstOfSection = false;
    bool pageExactKnown = false;
    long long pageExact = 1;
    bool pageParityKnown = false;
    int pageParity = 1;
    bool sectionStartKnown = false;
    long long sectionStartValue = 1;
    bool indexContinuous = true;
    long long indexOffset = 1;
};

bool hasVariable(const Node& node)
{
    if (node.kind == Kind::Variable) return true;
    if (node.kind == Kind::FString) {
        for (const auto& piece : node.pieces) {
            if (piece.expression && hasVariable(*piece.expression)) return true;
        }
        return false;
    }
    if (node.a && hasVariable(*node.a)) return true;
    if (node.b && hasVariable(*node.b)) return true;
    if (node.c && hasVariable(*node.c)) return true;
    return false;
}

int normalizeParity(long long value)
{
    int parity = int(value % 2);
    if (parity < 0) parity += 2;
    return parity;
}

long long floorDivide(long long left, long long right)
{
    long long quotient = left / right;
    if ((left % right != 0) && ((left < 0) != (right < 0))) --quotient;
    return quotient;
}

QString romanNumber(long long number, bool upper)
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

bool formatConstant(long long number, const QString& spec, QString& output, QString& error)
{
    if (spec.isEmpty() || spec == u"d") {
        output = QString::number(number);
        return true;
    }
    if (spec == u"roman") {
        output = romanNumber(number, false);
        return true;
    }
    if (spec == u"ROMAN") {
        output = romanNumber(number, true);
        return true;
    }
    static const QRegularExpression padded(QStringLiteral(R"(^(0?)([0-9]{1,3})d$)"));
    const auto match = padded.match(spec);
    if (!match.hasMatch()) {
        error = QStringLiteral("不支持的格式说明：%1").arg(spec);
        return false;
    }
    const int width = match.captured(2).toInt();
    const QString digits = QString::number(number < 0 ? -number : number);
    const int padding = qMax(0, width - int(digits.size()));
    output = (number < 0 ? QStringLiteral("-") : QString{})
        + (match.captured(1) == u"0" ? QString(padding, u'0') : QString(padding, u' ')) + digits;
    return true;
}

bool formatSwitch(const QString& spec, QString& output, QString& error)
{
    if (spec.isEmpty() || spec == u"d") {
        output.clear();
        return true;
    }
    if (spec == u"roman") {
        output = QStringLiteral("\\* roman");
        return true;
    }
    if (spec == u"ROMAN") {
        output = QStringLiteral("\\* ROMAN");
        return true;
    }
    static const QRegularExpression padded(QStringLiteral(R"(^(0?)([0-9]{1,3})d$)"));
    const auto match = padded.match(spec);
    if (!match.hasMatch()) {
        error = QStringLiteral("不支持的格式说明：%1").arg(spec);
        return false;
    }
    const int width = match.captured(2).toInt();
    if (width < 1 || width > 9) {
        error = QStringLiteral("格式宽度超出范围");
        return false;
    }
    output = QStringLiteral("\\# \"%1\"").arg(QString(width, u'0'));
    return true;
}

enum class Tri { True, False, Unknown };

struct SymNum {
    bool exact = false;
    long long value = 0;
    bool parityKnown = false;
    int parity = 0;
    enum class Zero { Unknown, Yes, No } zero = Zero::Unknown;
};

void refreshFromExact(SymNum& number)
{
    if (!number.exact) return;
    number.parityKnown = true;
    number.parity = normalizeParity(number.value);
    number.zero = number.value == 0 ? SymNum::Zero::Yes : SymNum::Zero::No;
}

bool isLegacyPageTextVariable(const Node& node)
{
    if (node.kind != Kind::Variable) return false;
    const auto* spec = ExpressionSpec::variable(node.text);
    return spec && spec->id == ExpressionSpec::VariableId::LegacyPageText;
}

std::optional<SymNum> variableSymbol(const QString& name, const WordContext& context)
{
    const auto* spec = ExpressionSpec::variable(name);
    if (!spec) return std::nullopt;
    SymNum number;
    switch (spec->id) {
    case ExpressionSpec::VariableId::Page:
        if (context.firstOfSection && context.pageExactKnown) {
            number.exact = true;
            number.value = context.pageExact;
        }
        if (context.pageParityKnown) {
            number.parityKnown = true;
            number.parity = normalizeParity(context.pageParity);
        }
        if (!number.exact) number.zero = SymNum::Zero::No;
        refreshFromExact(number);
        return number;
    case ExpressionSpec::VariableId::Index:
        if (context.sectionIndex == 0 && context.firstOfSection) {
            number.exact = true;
            number.value = 0;
            refreshFromExact(number);
            return number;
        }
        number.zero = SymNum::Zero::No;
        if (context.indexContinuous && context.pageParityKnown) {
            number.parityKnown = true;
            number.parity = normalizeParity(context.pageParity - context.indexOffset);
        }
        return number;
    case ExpressionSpec::VariableId::Section:
        number.exact = true;
        number.value = context.sectionIndex + 1;
        refreshFromExact(number);
        return number;
    case ExpressionSpec::VariableId::SectionIndex:
        number.exact = true;
        number.value = context.sectionIndex;
        refreshFromExact(number);
        return number;
    case ExpressionSpec::VariableId::Sections:
        number.exact = true;
        number.value = context.sectionCount;
        refreshFromExact(number);
        return number;
    case ExpressionSpec::VariableId::SectionPageIndex:
        if (context.firstOfSection) {
            number.exact = true;
            number.value = 0;
            refreshFromExact(number);
            return number;
        }
        number.zero = SymNum::Zero::No;
        if (context.sectionStartKnown && context.pageParityKnown) {
            number.parityKnown = true;
            number.parity = normalizeParity(context.pageParity - context.sectionStartValue);
        }
        return number;
    case ExpressionSpec::VariableId::Pages:
    case ExpressionSpec::VariableId::SectionPages:
        number.zero = SymNum::Zero::No;
        return number;
    case ExpressionSpec::VariableId::LegacyPageText:
        return std::nullopt;
    }
    return std::nullopt;
}

std::optional<SymNum> evalSymbol(const Node& node, const WordContext& context);

std::optional<bool> compareSymbol(const SymNum& left, const SymNum& right, const QString& op)
{
    if (left.exact && right.exact) {
        const auto& l = left.value;
        const auto& r = right.value;
        if (op == u"==") return l == r;
        if (op == u"!=") return l != r;
        if (op == u"<") return l < r;
        if (op == u"<=") return l <= r;
        if (op == u">") return l > r;
        if (op == u">=") return l >= r;
        return std::nullopt;
    }
    const auto equality = [&](bool equal) {
        if (op == u"==") return equal;
        if (op == u"!=") return !equal;
        return false;
    };
    if (op == u"==" || op == u"!=") {
        if (left.zero == SymNum::Zero::Yes && right.zero == SymNum::Zero::Yes) return equality(true);
        if (left.zero == SymNum::Zero::Yes && right.zero == SymNum::Zero::No) return equality(false);
        if (left.zero == SymNum::Zero::No && right.zero == SymNum::Zero::Yes) return equality(false);
        if (right.exact && right.value == 0 && left.zero == SymNum::Zero::Yes) return equality(true);
        if (right.exact && right.value == 0 && left.zero == SymNum::Zero::No) return equality(false);
        if (left.exact && left.value == 0 && right.zero == SymNum::Zero::Yes) return equality(true);
        if (left.exact && left.value == 0 && right.zero == SymNum::Zero::No) return equality(false);
        if (left.zero == SymNum::Zero::No && right.zero == SymNum::Zero::No && left.exact && right.exact) {
            return equality(left.value == right.value);
        }
        return std::nullopt;
    }
    if (right.exact && right.value == 0) {
        if (left.zero == SymNum::Zero::No) {
            if (op == u">") return true;
            if (op == u">=") return true;
            if (op == u"<") return false;
            if (op == u"<=") return false;
        }
        if (left.zero == SymNum::Zero::Yes) {
            if (op == u">") return false;
            if (op == u">=") return true;
            if (op == u"<") return false;
            if (op == u"<=") return true;
        }
    }
    if (left.exact && left.value == 0 && right.zero == SymNum::Zero::No) {
        if (op == u">") return false;
        if (op == u">=") return false;
        if (op == u"<") return true;
        if (op == u"<=") return true;
    }
    return std::nullopt;
}

std::optional<SymNum> evalSymbol(const Node& node, const WordContext& context)
{
    switch (node.kind) {
    case Kind::Integer: {
        SymNum number;
        number.exact = true;
        number.value = node.integer;
        refreshFromExact(number);
        return number;
    }
    case Kind::Boolean: {
        SymNum number;
        number.exact = true;
        number.value = node.boolean ? 1 : 0;
        refreshFromExact(number);
        return number;
    }
    case Kind::Variable:
        return variableSymbol(node.text, context);
    case Kind::Unary: {
        if (node.text == u"not") return std::nullopt;
        const auto operand = evalSymbol(*node.a, context);
        if (!operand) return std::nullopt;
        if (node.text == u"+") return operand;
        SymNum result = *operand;
        if (result.exact) result.value = -result.value;
        refreshFromExact(result);
        return result;
    }
    case Kind::Binary: {
        using Op = QString;
        const Op& op = node.text;
        if (op != u"+" && op != u"-" && op != u"*" && op != u"//" && op != u"%") return std::nullopt;
        const auto left = evalSymbol(*node.a, context);
        const auto right = evalSymbol(*node.b, context);
        if (!left || !right) return std::nullopt;
        SymNum result;
        if (right->exact && right->value == 0 && (op == u"//" || op == u"%")) return std::nullopt;
        if (left->exact && right->exact) {
            result.exact = true;
            if (op == u"+") result.value = left->value + right->value;
            else if (op == u"-") result.value = left->value - right->value;
            else if (op == u"*") result.value = left->value * right->value;
            else if (op == u"//") result.value = floorDivide(left->value, right->value);
            else result.value = left->value - floorDivide(left->value, right->value) * right->value;
            refreshFromExact(result);
        }
        if ((op == u"+" || op == u"-" || op == u"*") && left->parityKnown && right->parityKnown) {
            result.parityKnown = true;
            if (op == u"+") result.parity = normalizeParity(left->parity + right->parity);
            else if (op == u"-") result.parity = normalizeParity(left->parity - right->parity);
            else result.parity = normalizeParity(left->parity * right->parity);
        }
        if (op == u"%" && right->exact && right->value == 2 && left->parityKnown && !left->exact) {
            result.exact = true;
            result.value = normalizeParity(left->parity);
            refreshFromExact(result);
        }
        if (!result.exact) {
            if (op == u"*" && (left->zero == SymNum::Zero::Yes || right->zero == SymNum::Zero::Yes)) {
                result.zero = SymNum::Zero::Yes;
            } else if (op == u"+" && left->zero == SymNum::Zero::Yes && right->zero == SymNum::Zero::Yes) {
                result.zero = SymNum::Zero::Yes;
            } else if (op != u"-" && left->zero == SymNum::Zero::No && right->zero == SymNum::Zero::No) {
                result.zero = SymNum::Zero::No;
            }
        }
        return result;
    }
    case Kind::Conditional:
    case Kind::String:
    case Kind::FString:
        return std::nullopt;
    }
    return std::nullopt;
}

std::optional<bool> resolveCondition(const Node& node, const WordContext& context);

Tri resolveTri(const Node& node, const WordContext& context)
{
    const auto resolved = resolveCondition(node, context);
    if (!resolved) return Tri::Unknown;
    return *resolved ? Tri::True : Tri::False;
}

std::optional<bool> resolveCondition(const Node& node, const WordContext& context)
{
    if (!hasVariable(node)) {
        const auto evaluated = FooterExpression::evaluate(node, FooterExpression::Context{});
        if (evaluated.ok) return evaluated.value.truthy();
    }
    if (node.kind == Kind::Boolean) return node.boolean;
    if (node.kind == Kind::Unary && node.text == u"not") {
        const auto inner = resolveCondition(*node.a, context);
        return inner ? std::optional<bool>(!*inner) : std::nullopt;
    }
    if (node.kind == Kind::Binary && (node.text == u"and" || node.text == u"or")) {
        const auto left = resolveTri(*node.a, context);
        if (node.text == u"and") {
            if (left == Tri::False) return false;
            if (left == Tri::Unknown) return std::nullopt;
            const auto right = resolveTri(*node.b, context);
            if (right == Tri::True) return true;
            if (right == Tri::False) return false;
            return std::nullopt;
        }
        if (left == Tri::True) return true;
        if (left == Tri::Unknown) return std::nullopt;
        const auto right = resolveTri(*node.b, context);
        if (right == Tri::True) return true;
        if (right == Tri::False) return false;
        return std::nullopt;
    }
    if (node.kind == Kind::Binary && (node.text == u"==" || node.text == u"!=" || node.text == u"<"
        || node.text == u"<=" || node.text == u">" || node.text == u">=")) {
        const auto left = evalSymbol(*node.a, context);
        const auto right = evalSymbol(*node.b, context);
        if (left && right) return compareSymbol(*left, *right, node.text);
        return std::nullopt;
    }
    const auto symbol = evalSymbol(node, context);
    if (!symbol) return std::nullopt;
    if (symbol->exact) return symbol->value != 0;
    if (symbol->zero == SymNum::Zero::Yes) return false;
    if (symbol->zero == SymNum::Zero::No) return true;
    return std::nullopt;
}

class Compiler
{
public:
    Compiler(const QTextDocument& document)
        : document_(document)
    {
        sections_ = PageHeaderFooter::sections(document);
        sectionCount_ = int(sections_.size());
        const auto root = PageHeaderFooter::section(document, 0);
        indexOffset_ = root.numbering.start > 0 ? root.numbering.start : 1;
        indexContinuous_ = true;
        for (int index = 1; index < sections_.size(); ++index) {
            if (sections_.at(index).numbering.start > 0) {
                indexContinuous_ = false;
                break;
            }
        }
    }

    Plan compileScript(const PageHeaderFooter::FooterScript& script)
    {
        Plan plan;
        plan.hasContent = !script.isEmpty();
        if (!plan.hasContent) return plan;
        const auto compiled = FooterExpression::compile(script.expression);
        if (!compiled.ok) {
            plan.error = compiled.error;
            return plan;
        }
        plan.style = compiled.style;
        const auto node = compiled.node;
        for (int index = 0; index < sectionCount_; ++index) {
            SectionPlan sectionPlan;
            const auto& section = sections_.at(index);
            const int startValue = index == 0
                ? (section.numbering.start > 0 ? section.numbering.start : 1)
                : section.numbering.start;
            const bool startKnown = index == 0 || section.numbering.start > 0;
            WordContext first;
            first.sectionIndex = index;
            first.sectionCount = sectionCount_;
            first.firstOfSection = true;
            first.sectionStartKnown = startKnown;
            first.sectionStartValue = startKnown ? startValue : 1;
            first.pageExactKnown = startKnown;
            first.pageExact = startValue;
            first.pageParityKnown = startKnown;
            first.pageParity = normalizeParity(startValue);
            first.indexContinuous = indexContinuous_;
            first.indexOffset = indexOffset_;
            WordContext odd = first;
            odd.firstOfSection = false;
            odd.pageExactKnown = false;
            odd.pageParityKnown = true;
            odd.pageParity = 1;
            WordContext even = first;
            even.firstOfSection = false;
            even.pageExactKnown = false;
            even.pageParityKnown = true;
            even.pageParity = 0;

            const auto compileVariant = [&](const WordContext& context, VariantPlan& variant, QString& errorOut) {
                return compileLayout(*node, context, variant, errorOut);
            };
            QString error;
            if (!compileVariant(odd, sectionPlan.defaultPlan, error)) {
                plan.error = error;
                return plan;
            }
            if (!compileVariant(even, sectionPlan.evenPlan, error)) {
                plan.error = error;
                return plan;
            }
            if (!compileVariant(first, sectionPlan.firstPlan, error)) {
                if (!startKnown) {
                    WordContext firstOdd = first;
                    firstOdd.pageParityKnown = true;
                    firstOdd.pageParity = 1;
                    WordContext firstEven = first;
                    firstEven.pageParityKnown = true;
                    firstEven.pageParity = 0;
                    VariantPlan oddFirst, evenFirst;
                    QString firstError;
                    if (compileVariant(firstOdd, oddFirst, firstError)
                        && compileVariant(firstEven, evenFirst, firstError)
                        && oddFirst == sectionPlan.defaultPlan && evenFirst == sectionPlan.evenPlan) {
                        sectionPlan.firstPlan = sectionPlan.defaultPlan;
                    } else {
                        plan.error = error;
                        return plan;
                    }
                } else {
                    plan.error = error;
                    return plan;
                }
            }
            sectionPlan.useFirst = !(sectionPlan.firstPlan == sectionPlan.defaultPlan);
            if (!(sectionPlan.evenPlan == sectionPlan.defaultPlan)) {
                plan.usesEvenPages = true;
            }
            plan.sections.append(std::move(sectionPlan));
        }
        return plan;
    }

private:
    ExprType inferType(const Node& node, QString& error)
    {
        switch (node.kind) {
        case Kind::Integer: return ExprType::Int;
        case Kind::Boolean: return ExprType::Bool;
        case Kind::String: return ExprType::String;
        case Kind::FString:
            for (const auto& piece : node.pieces) {
                if (!piece.expression) continue;
                const auto type = inferType(*piece.expression, error);
                if (!error.isEmpty()) return ExprType::Int;
                if (type == ExprType::Layout) {
                    error = QStringLiteral("布局函数不能嵌套在文本模板中");
                    return ExprType::Int;
                }
                if (type == ExprType::String && !piece.formatSpec.isEmpty() && piece.formatSpec != u"s") {
                    error = QStringLiteral("字符串不能使用格式 %1").arg(piece.formatSpec);
                    return ExprType::Int;
                }
                if (type != ExprType::String && piece.formatSpec == u"s") {
                    error = QStringLiteral("格式 s 只能用于字符串");
                    return ExprType::Int;
                }
            }
            return ExprType::String;
        case Kind::Variable: {
            const auto* spec = ExpressionSpec::variable(node.text);
            return spec && spec->type == ExpressionSpec::VariableType::String
                ? ExprType::String : ExprType::Int;
        }
        case Kind::Call: {
            const auto argument = inferType(*node.a, error);
            if (!error.isEmpty()) return ExprType::Layout;
            if (argument == ExprType::Layout) {
                error = QStringLiteral("left()/middle()/right() 不能嵌套使用");
            }
            return ExprType::Layout;
        }
        case Kind::Unary:
            if (node.text == u"not") {
                inferType(*node.a, error);
                return ExprType::Bool;
            }
            inferType(*node.a, error);
            return ExprType::Int;
        case Kind::Binary: {
            const auto& op = node.text;
            if (op == u"and" || op == u"or" || op == u"==" || op == u"!=" || op == u"<"
                || op == u"<=" || op == u">" || op == u">=") {
                return ExprType::Bool;
            }
            const auto left = inferType(*node.a, error);
            const auto right = inferType(*node.b, error);
            if (!error.isEmpty()) return ExprType::Int;
            if (op == u"+") {
                if (left == ExprType::Layout || right == ExprType::Layout) {
                    if (left != ExprType::Layout || right != ExprType::Layout) {
                        error = QStringLiteral("布局只能与布局相加");
                    }
                    return ExprType::Layout;
                }
                if (left == ExprType::String || right == ExprType::String) {
                    if (left != ExprType::String || right != ExprType::String) {
                        error = QStringLiteral("字符串与数字不能使用 + 拼接");
                    }
                    return ExprType::String;
                }
            }
            return ExprType::Int;
        }
        case Kind::Conditional: {
            const auto left = inferType(*node.a, error);
            const auto right = inferType(*node.c, error);
            if (!error.isEmpty()) return ExprType::String;
            if (left != right) {
                error = QStringLiteral("条件表达式的两个分支类型不一致");
                return ExprType::String;
            }
            inferType(*node.b, error);
            return left;
        }
        }
        return ExprType::Int;
    }

    static void appendText(Items& items, const QString& text)
    {
        if (text.isEmpty()) return;
        if (!items.isEmpty() && items.last().kind == Item::Kind::Text) {
            items.last().text += text;
        } else {
            items.append(Item::textItem(text));
        }
    }

    Item nestedField(const QString& instruction, const QString& cached = QStringLiteral("1"))
    {
        Items code;
        appendText(code, instruction);
        return Item::field(code, cached);
    }

    bool buildFormula(const Node& node, const WordContext& context, Items& instruction, QString& error)
    {
        if (node.kind == Kind::Conditional) {
            const auto condition = resolveCondition(*node.b, context);
            if (!condition) {
                error = QStringLiteral("条件表达式无法映射为 Word 动态域");
                return false;
            }
            return buildFormula(*condition ? *node.a : *node.c, context, instruction, error);
        }
        switch (node.kind) {
        case Kind::Integer:
            appendText(instruction, QString::number(node.integer));
            return true;
        case Kind::Boolean:
            appendText(instruction, node.boolean ? QStringLiteral("1") : QStringLiteral("0"));
            return true;
        case Kind::Variable: {
            const auto& name = node.text;
            if (name == u"PAGE") {
                instruction.append(nestedField(QStringLiteral(" PAGE \\* Arabic ")));
                return true;
            }
            if (name == u"PAGES") {
                instruction.append(nestedField(QStringLiteral(" NUMPAGES \\* Arabic "),
                    QString::number(qMax(1, document_.pageCount()))));
                return true;
            }
            if (name == u"SECTION_PAGES") {
                instruction.append(nestedField(QStringLiteral(" SECTIONPAGES \\* Arabic ")));
                return true;
            }
            if (name == u"SECTION") {
                appendText(instruction, QString::number(context.sectionIndex + 1));
                return true;
            }
            if (name == u"SECTION_INDEX") {
                appendText(instruction, QString::number(context.sectionIndex));
                return true;
            }
            if (name == u"SECTIONS") {
                appendText(instruction, QString::number(context.sectionCount));
                return true;
            }
            if (name == u"INDEX") {
                if (!context.indexContinuous) {
                    error = QStringLiteral("INDEX 需要 Word 无法表达的动态页码换算（仅支持连续页码编号）");
                    return false;
                }
                appendText(instruction, QStringLiteral("("));
                instruction.append(nestedField(QStringLiteral(" PAGE \\* Arabic ")));
                appendText(instruction, QStringLiteral(" - %1)").arg(context.indexOffset));
                return true;
            }
            if (name == u"SECTION_PAGE_INDEX") {
                if (context.firstOfSection) {
                    appendText(instruction, QStringLiteral("0"));
                    return true;
                }
                if (!context.sectionStartKnown) {
                    error = QStringLiteral("SECTION_PAGE_INDEX 需要该节使用明确的起始页码");
                    return false;
                }
                appendText(instruction, QStringLiteral("("));
                instruction.append(nestedField(QStringLiteral(" PAGE \\* Arabic ")));
                appendText(instruction, QStringLiteral(" - %1)").arg(context.sectionStartValue));
                return true;
            }
            error = QStringLiteral("%1 不能用于数字表达式").arg(name);
            return false;
        }
        case Kind::Unary: {
            if (node.text == u"not") {
                error = QStringLiteral("Word 页脚暂不支持把布尔值作为数字输出");
                return false;
            }
            appendText(instruction, QStringLiteral("(0"));
            appendText(instruction, QStringLiteral(" - "));
            if (!buildFormula(*node.a, context, instruction, error)) return false;
            appendText(instruction, QStringLiteral(")"));
            return true;
        }
        case Kind::Binary: {
            const auto& op = node.text;
            if (op == u"and" || op == u"or" || op == u"==" || op == u"!=" || op == u"<"
                || op == u"<=" || op == u">" || op == u">=") {
                error = QStringLiteral("Word 页脚暂不支持把布尔值作为数字输出");
                return false;
            }
            if (!buildFormula(*node.a, context, instruction, error)) return false;
            if (op == u"%") {
                // a - INT(a / b) * b
                Items left = instruction;
                instruction.clear();
                appendText(instruction, QStringLiteral("("));
                instruction += left;
                appendText(instruction, QStringLiteral(" - INT(("));
                instruction += left;
                appendText(instruction, QStringLiteral(") / ("));
                if (!buildFormula(*node.b, context, instruction, error)) return false;
                appendText(instruction, QStringLiteral(")) * ("));
                if (!buildFormula(*node.b, context, instruction, error)) return false;
                appendText(instruction, QStringLiteral("))"));
                return true;
            }
            if (op == u"//") {
                Items left = instruction;
                instruction.clear();
                appendText(instruction, QStringLiteral("INT(("));
                instruction += left;
                appendText(instruction, QStringLiteral(") / ("));
                if (!buildFormula(*node.b, context, instruction, error)) return false;
                appendText(instruction, QStringLiteral("))"));
                return true;
            }
            appendText(instruction, QStringLiteral(" %1 (").arg(op));
            if (!buildFormula(*node.b, context, instruction, error)) return false;
            appendText(instruction, QStringLiteral(")"));
            return true;
        }
        default:
            error = QStringLiteral("Word 页脚不支持此数字表达式");
            return false;
        }
    }

    bool compileNumericField(const Node& node, const WordContext& context, const QString& spec, Items& output, QString& error)
    {
        QString switchText;
        if (!formatSwitch(spec, switchText, error)) return false;
        QString constantError;
        QString constant;
        if (!hasVariable(node) && formatConstant(0, spec, constant, constantError)) {
            const auto evaluated = FooterExpression::evaluate(node, FooterExpression::Context{});
            if (evaluated.ok) {
                if (evaluated.value.type == FooterExpression::ValueType::String) {
                    error = QStringLiteral("字符串不能使用数字格式");
                    return false;
                }
                long long number = evaluated.value.type == FooterExpression::ValueType::Bool
                    ? (evaluated.value.boolean ? 1 : 0) : evaluated.value.integer;
                if (!formatConstant(number, spec, constant, error)) return false;
                appendText(output, constant);
                return true;
            }
        }
        Items instruction;
        appendText(instruction, QStringLiteral(" = "));
        if (!buildFormula(node, context, instruction, error)) return false;
        if (!switchText.isEmpty()) appendText(instruction, QStringLiteral(" ") + switchText);
        const auto cached = node.kind == Kind::Variable && node.text == u"PAGE" ? QStringLiteral("1") : QStringLiteral("1");
        output.append(Item::field(instruction, cached));
        return true;
    }

    bool compileFormatted(const Node& node, const WordContext& context, const QString& spec, Items& output, QString& error)
    {
        if (node.kind == Kind::Conditional) {
            const auto condition = resolveCondition(*node.b, context);
            if (!condition) {
                error = QStringLiteral("条件表达式无法映射为 Word 动态域");
                return false;
            }
            return compileFormatted(*condition ? *node.a : *node.c, context, spec, output, error);
        }
        const auto type = inferType(node, error);
        if (!error.isEmpty()) return false;
        if (type == ExprType::Layout) {
            error = QStringLiteral("布局函数不能嵌套在文本中");
            return false;
        }
        if (type == ExprType::String) {
            if (!spec.isEmpty() && spec != u"s") {
                error = QStringLiteral("字符串不能使用格式 %1").arg(spec);
                return false;
            }
            return compileText(node, context, output, error);
        }
        if (spec == u"s") {
            error = QStringLiteral("格式 s 只能用于字符串");
            return false;
        }
        if (isLegacyPageTextVariable(node)) {
            Items instruction;
            appendText(instruction, QStringLiteral(" PAGE "));
            output.append(Item::field(instruction, QStringLiteral("1")));
            return true;
        }
        if (node.kind == Kind::Variable) {
            const auto& name = node.text;
            if (name == u"PAGE") {
                QString switchText;
                if (!formatSwitch(spec, switchText, error)) return false;
                if (switchText.isEmpty()) switchText = QStringLiteral("\\* Arabic");
                Items instruction;
                appendText(instruction, QStringLiteral(" PAGE %1 ").arg(switchText));
                output.append(Item::field(instruction, QStringLiteral("1")));
                return true;
            }
            if (name == u"PAGES") {
                QString switchText;
                if (!formatSwitch(spec, switchText, error)) return false;
                if (switchText.isEmpty()) switchText = QStringLiteral("\\* Arabic");
                Items instruction;
                appendText(instruction, QStringLiteral(" NUMPAGES %1 ").arg(switchText));
                output.append(Item::field(instruction, QString::number(qMax(1, document_.pageCount()))));
                return true;
            }
            if (name == u"SECTION_PAGES") {
                QString switchText;
                if (!formatSwitch(spec, switchText, error)) return false;
                if (switchText.isEmpty()) switchText = QStringLiteral("\\* Arabic");
                Items instruction;
                appendText(instruction, QStringLiteral(" SECTIONPAGES %1 ").arg(switchText));
                output.append(Item::field(instruction, QStringLiteral("1")));
                return true;
            }
            if (name == u"SECTION" || name == u"SECTION_INDEX" || name == u"SECTIONS"
                || name == u"SECTION_PAGE_INDEX") {
                const auto symbol = variableSymbol(name, context);
                if (symbol && symbol->exact) {
                    QString formatted;
                    if (!formatConstant(symbol->value, spec, formatted, error)) return false;
                    appendText(output, formatted);
                    return true;
                }
            }
        }
        return compileNumericField(node, context, spec, output, error);
    }

    bool compileLayout(const Node& node, const WordContext& context, VariantPlan& variant, QString& error)
    {
        if (node.kind == Kind::Conditional) {
            const auto condition = resolveCondition(*node.b, context);
            if (!condition) {
                error = QStringLiteral("条件表达式无法映射为 Word 动态页脚");
                return false;
            }
            return compileLayout(*condition ? *node.a : *node.c, context, variant, error);
        }
        const auto type = inferType(node, error);
        if (!error.isEmpty()) return false;
        if (type != ExprType::Layout) {
            return compileText(node, context, variant.middle, error);
        }
        if (node.kind == Kind::Binary && node.text == u"+") {
            return compileLayout(*node.a, context, variant, error)
                && compileLayout(*node.b, context, variant, error);
        }
        if (node.kind == Kind::Call) {
            Items* target = node.text == u"left" ? &variant.left
                : node.text == u"right" ? &variant.right : &variant.middle;
            return compileText(*node.a, context, *target, error);
        }
        error = QStringLiteral("布局表达式无法转换为 Word 动态域");
        return false;
    }

    bool compileText(const Node& node, const WordContext& context, Items& output, QString& error)
    {
        if (node.kind == Kind::Conditional) {
            const auto condition = resolveCondition(*node.b, context);
            if (!condition) {
                error = QStringLiteral("条件表达式无法映射为 Word 动态页脚");
                return false;
            }
            return compileText(*condition ? *node.a : *node.c, context, output, error);
        }
        switch (node.kind) {
        case Kind::String:
            appendText(output, node.text);
            return true;
        case Kind::FString:
            for (const auto& piece : node.pieces) {
                appendText(output, piece.literal);
                if (!piece.expression) continue;
                if (!compileFormatted(*piece.expression, context, piece.formatSpec, output, error)) return false;
            }
            return true;
        case Kind::Variable: {
            if (isLegacyPageTextVariable(node)) {
                Items instruction;
                appendText(instruction, QStringLiteral(" PAGE "));
                output.append(Item::field(instruction, QStringLiteral("1")));
                return true;
            }
            return compileFormatted(node, context, QString(), output, error);
        }
        case Kind::Binary: {
            const auto& op = node.text;
            if (op == u"+") {
                const auto leftType = inferType(*node.a, error);
                if (!error.isEmpty()) return false;
                const auto rightType = inferType(*node.b, error);
                if (!error.isEmpty()) return false;
                if (leftType == ExprType::String || rightType == ExprType::String) {
                    if (!compileText(*node.a, context, output, error)) return false;
                    return compileText(*node.b, context, output, error);
                }
            }
            return compileFormatted(node, context, QString(), output, error);
        }
        default:
            return compileFormatted(node, context, QString(), output, error);
        }
    }

    const QTextDocument& document_;
    QList<PageHeaderFooter::Section> sections_;
    int sectionCount_ = 1;
    bool indexContinuous_ = true;
    long long indexOffset_ = 1;
};

}

bool Item::operator==(const Item& other) const
{
    return kind == other.kind && text == other.text && instruction == other.instruction;
}

Item Item::textItem(QString value)
{
    Item item;
    item.kind = Kind::Text;
    item.text = std::move(value);
    return item;
}

Item Item::field(QList<Item> instruction, QString cached)
{
    Item item;
    item.kind = Kind::Field;
    item.instruction = std::move(instruction);
    item.text = std::move(cached);
    return item;
}

bool VariantPlan::operator==(const VariantPlan& other) const
{
    return left == other.left && middle == other.middle && right == other.right;
}

bool VariantPlan::isEmpty() const
{
    return left.isEmpty() && middle.isEmpty() && right.isEmpty();
}

Plan compile(const QTextDocument& document, PageHeaderFooter::Slot slot)
{
    Compiler compiler(document);
    const auto script = slot == PageHeaderFooter::Slot::Header
        ? PageHeaderFooter::headerScript(document)
        : PageHeaderFooter::footerScript(document);
    return compiler.compileScript(script);
}

}
