#include "page_header_footer.h"
#include "expression_spec.h"
#include "footer_word.h"

#include <QAbstractTextDocumentLayout>
#include <QFont>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>

#include <algorithm>
#include <limits>

namespace PageHeaderFooter {
namespace {

constexpr auto FooterLatexBegin = "% MedleyStew footer begin";
constexpr auto FooterLatexEnd = "% MedleyStew footer end";

QString numberFormatName(NumberFormat format)
{
    switch (format) {
    case NumberFormat::Arabic: return QStringLiteral("arabic");
    case NumberFormat::LowerRoman: return QStringLiteral("lowerRoman");
    case NumberFormat::UpperRoman: return QStringLiteral("upperRoman");
    }
    return QStringLiteral("arabic");
}

std::optional<NumberFormat> numberFormatFromName(const QString& name)
{
    if (name == u"arabic") return NumberFormat::Arabic;
    if (name == u"lowerRoman") return NumberFormat::LowerRoman;
    if (name == u"upperRoman") return NumberFormat::UpperRoman;
    return std::nullopt;
}

QByteArray sectionProperty(const QTextBlock& block)
{
    return block.blockFormat().property(SectionSettingsProperty).toByteArray();
}

QByteArray sectionProperty(const QTextDocument& document)
{
    return document.rootFrame()->frameFormat().property(SectionSettingsProperty).toByteArray();
}

QString romanNumber(int number, bool upper)
{
    static const std::pair<int, const char*> values[] = {
        {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"},
        {50, "L"}, {40, "XL"}, {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"},
    };
    if (number <= 0 || number > 3999) return QString::number(number);
    QString result;
    for (const auto& [value, symbol] : values) {
        while (number >= value) {
            result += QString::fromLatin1(symbol);
            number -= value;
        }
    }
    return upper ? result : result.toLower();
}

QJsonObject scriptToJson(const FooterScript& script)
{
    return QJsonObject{
        {"expression", script.expression},
    };
}

FooterScript scriptFromJson(const QJsonObject& object)
{
    FooterScript script;
    if (object.contains("expression")) {
        script.expression = object.value("expression").toString();
        return script;
    }
    // Previous format: left / center / right zones. Prefer the center zone,
    // then left, then right when migrating to the single expression slot.
    const auto left = object.value("left").toString();
    const auto center = object.value("center").toString();
    const auto right = object.value("right").toString();
    if (!center.trimmed().isEmpty()) script.expression = center;
    else if (!left.trimmed().isEmpty()) script.expression = left;
    else if (!right.trimmed().isEmpty()) script.expression = right;
    else script.expression.clear();
    return script;
}

QString escapeFStringLiteral(QString text)
{
    text.replace(QChar(u'\\'), QStringLiteral("\\\\"));
    text.replace(QChar(u'"'), QStringLiteral("\\\""));
    text.replace(QChar(u'{'), QStringLiteral("{{"));
    text.replace(QChar(u'}'), QStringLiteral("}}"));
    text.replace(QChar(u'\n'), QStringLiteral("\\n"));
    text.replace(QChar(u'\t'), QStringLiteral("\\t"));
    return text;
}

QString migrateOldContent(const QJsonObject& content)
{
    if (!content.contains("runs")) return {};
    QString expression = QStringLiteral("f\"");
    bool any = false;
    for (const auto& value : content.value("runs").toArray()) {
        if (!value.isObject()) continue;
        const auto run = value.toObject();
        const auto type = run.value("t").toString();
        if (type == u"text") {
            const auto text = run.value("v").toString();
            if (!text.isEmpty()) any = true;
            expression += escapeFStringLiteral(text);
        } else if (type == u"page") {
            any = true;
            expression += QStringLiteral("{PAGE}");
        } else if (type == u"total") {
            any = true;
            expression += QStringLiteral("{PAGES}");
        }
    }
    if (!any) return {};
    expression += u'"';
    return expression;
}

FooterScript migrateOldFooter(const QJsonObject& object, bool enabled)
{
    FooterScript script;
    script.expression.clear();
    if (!enabled) return script;
    const auto slot = object.value("footer");
    if (!slot.isObject()) return script;
    const auto content = slot.toObject().value("content");
    if (!content.isObject()) return script;
    const auto expression = migrateOldContent(content.toObject());
    if (expression.isEmpty()) return script;
    script.expression = expression;
    return script;
}

QByteArray sectionPropertyData(const Section& section)
{
    return QJsonDocument(QJsonObject{
        {"headerScript", scriptToJson(section.header)},
        {"footerScript", scriptToJson(section.footer)},
        {"numbering", QJsonObject{
            {"format", numberFormatName(section.numbering.format)},
            {"start", section.numbering.start},
        }},
    }).toJson(QJsonDocument::Compact);
}

QList<QTextBlock> sectionBreakBlocks(const QTextDocument& document)
{
    QList<QTextBlock> blocks;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (isSectionBreak(block)) blocks.append(block);
    }
    return blocks;
}

FooterExpression::Context evalContext(const QTextDocument& document, const PageInfo& info)
{
    FooterExpression::Context context;
    context.page = info.pageNumber;
    context.pages = info.pages;
    context.index = info.index;
    context.section = info.sectionIndex + 1;
    context.sections = info.sections;
    context.sectionPageIndex = info.sectionPageIndex;
    context.sectionPages = info.sectionPages;
    context.pageText = info.pageText;
    Q_UNUSED(document);
    return context;
}

// ---------------------------------------------------------------------------
// LaTeX code generation for footer expressions.

enum class ExprType { Int, Bool, String, Layout };

bool isLegacyPageText(const FooterExpression::Node& node)
{
    if (node.kind != FooterExpression::Node::Kind::Variable) return false;
    const auto* spec = ExpressionSpec::variable(node.text);
    return spec && spec->id == ExpressionSpec::VariableId::LegacyPageText;
}

class LatexGenerator
{
public:
    LatexGenerator(int sectionCount, QString& error) : sectionCount_(sectionCount), error_(error) {}

    bool generate(const FooterExpression::Node& node, QString& left, QString& middle, QString& right)
    {
        const auto type = inferType(node, error_);
        if (!error_.isEmpty()) return false;
        if (type == ExprType::Layout) {
            return emitLayout(node, 0, left, middle, right);
        }
        if (type == ExprType::String) {
            return emitText(node, 0, middle);
        }
        QString code;
        if (!emitNumeric(node, 0, code)) return false;
        middle = code + QStringLiteral("\\number\\MedleyCalcA ");
        return true;
    }

    bool usesPages = false;
    bool usesSectionPages = false;

private:
    static QString registerName(int slot)
    {
        return QStringLiteral("\\MedleyCalc") + QChar(u'A' + slot);
    }

    bool tooDeep(int slot)
    {
        if (slot >= 22) {
            error_ = QStringLiteral("表达式嵌套过深，无法转换到 LaTeX");
            return true;
        }
        return false;
    }

    ExprType variableType(const QString& name) const
    {
        const auto* spec = ExpressionSpec::variable(name);
        return spec && spec->type == ExpressionSpec::VariableType::String
            ? ExprType::String : ExprType::Int;
    }

    ExprType inferType(const FooterExpression::Node& node, QString& error)
    {
        using Kind = FooterExpression::Node::Kind;
        switch (node.kind) {
        case Kind::Integer: return ExprType::Int;
        case Kind::Boolean: return ExprType::Bool;
        case Kind::String: return ExprType::String;
        case Kind::FString: {
            for (const auto& piece : node.pieces) {
                if (!piece.expression) continue;
                const auto type = inferType(*piece.expression, error);
                if (!error.isEmpty()) return ExprType::Int;
                if (type == ExprType::Layout) {
                    error = QStringLiteral("布局函数不能嵌套在文本模板中");
                    return ExprType::Int;
                }
                if (!piece.formatSpec.isEmpty() && piece.formatSpec != u"s" && type == ExprType::String) {
                    error = QStringLiteral("字符串不能使用格式 %1").arg(piece.formatSpec);
                    return ExprType::Int;
                }
                if (piece.formatSpec == u"s" && type != ExprType::String) {
                    error = QStringLiteral("格式 s 只能用于字符串");
                    return ExprType::Int;
                }
            }
            return ExprType::String;
        }
        case Kind::Variable:
            return variableType(node.text);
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
                if (op != u"and" && op != u"or") {
                    const auto left = inferType(*node.a, error);
                    const auto right = inferType(*node.b, error);
                    if (!error.isEmpty()) return ExprType::Bool;
                    if (left == ExprType::Layout || right == ExprType::Layout) {
                        error = QStringLiteral("布局不能用于比较");
                    } else if ((left == ExprType::String) != (right == ExprType::String)) {
                        if (op != u"==" && op != u"!=") {
                            error = QStringLiteral("字符串与数字不能比较大小");
                        }
                    }
                }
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
                return ExprType::Int;
            }
            return ExprType::Int;
        }
        case Kind::Conditional: {
            const auto first = inferType(*node.a, error);
            const auto second = inferType(*node.c, error);
            if (!error.isEmpty()) return ExprType::String;
            if (first != second) {
                error = QStringLiteral("条件表达式的两个分支类型不一致");
                return ExprType::String;
            }
            inferType(*node.b, error);
            return first;
        }
        }
        return ExprType::Int;
    }

    QString expandableText(const FooterExpression::Node& node) const
    {
        using Kind = FooterExpression::Node::Kind;
        switch (node.kind) {
        case Kind::String:
            return texEscape(node.text);
        case Kind::Variable:
            return isLegacyPageText(node) ? QStringLiteral("\\thepage") : QString{};
        case Kind::FString: {
            QString result;
            for (const auto& piece : node.pieces) {
                result += texEscape(piece.literal);
                if (!piece.expression) continue;
                if (piece.formatSpec == u"roman" || piece.formatSpec == u"ROMAN"
                    || piece.formatSpec == u"02d" || piece.formatSpec == u"03d"
                    || piece.formatSpec == u"2d" || piece.formatSpec == u"3d") {
                    if (isLegacyPageText(*piece.expression)) {
                        return {};
                    }
                }
                const auto text = expandableText(*piece.expression);
                if (text.isEmpty()) return {};
                result += text;
            }
            return result;
        }
        default:
            return {};
        }
    }

    bool emitNumeric(const FooterExpression::Node& node, int slot, QString& out)
    {
        if (tooDeep(slot)) return false;
        using Kind = FooterExpression::Node::Kind;
        const auto reg = registerName(slot);
        switch (node.kind) {
        case Kind::Integer:
            out += reg + u'=' + QString::number(node.integer) + QStringLiteral("\\relax ");
            return true;
        case Kind::Boolean:
            out += reg + u'=' + (node.boolean ? QStringLiteral("1") : QStringLiteral("0")) + QStringLiteral("\\relax ");
            return true;
        case Kind::Variable: {
            if (isLegacyPageText(node)) {
                error_ = QStringLiteral("此处需要数字，但得到了字符串");
                return false;
            }
            if (node.text == u"PAGE") {
                out += reg + QStringLiteral("=\\c@page\\relax ");
            } else if (node.text == u"PAGES") {
                usesPages = true;
                out += reg + QStringLiteral("=\\MedleyPhysicalPages\\relax ");
            } else if (node.text == u"INDEX") {
                out += reg + QStringLiteral("=\\ReadonlyShipoutCounter\\relax ");
            } else if (node.text == u"SECTION") {
                out += reg + QStringLiteral("=\\numexpr\\MedleySectionIndex+1\\relax ");
            } else if (node.text == u"SECTION_INDEX") {
                out += reg + QStringLiteral("=\\MedleySectionIndex\\relax ");
            } else if (node.text == u"SECTIONS") {
                out += reg + u'=' + QString::number(sectionCount_) + QStringLiteral("\\relax ");
            } else if (node.text == u"SECTION_PAGE_INDEX") {
                out += reg + QStringLiteral("=\\numexpr\\ReadonlyShipoutCounter-\\MedleySectionStart\\relax ");
            } else if (node.text == u"SECTION_PAGES") {
                usesSectionPages = true;
                out += reg + QStringLiteral("=\\MedleyCurrentSectionPages\\relax ");
            } else {
                error_ = QStringLiteral("未知变量 %1").arg(node.text);
                return false;
            }
            return true;
        }
        case Kind::Unary: {
            if (node.text == u"not") {
                return emitCondition(node, slot, out);
            }
            if (!emitNumeric(*node.a, slot + 1, out)) return false;
            out += reg + QStringLiteral("=\\numexpr 0-") + registerName(slot + 1) + QStringLiteral("\\relax ");
            return true;
        }
        case Kind::Binary: {
            const auto& op = node.text;
            if (op == u"and" || op == u"or" || op == u"==" || op == u"!=" || op == u"<"
                || op == u"<=" || op == u">" || op == u">=") {
                return emitCondition(node, slot, out);
            }
            if (!emitNumeric(*node.a, slot + 1, out)) return false;
            if (!emitNumeric(*node.b, slot + 2, out)) return false;
            const auto left = registerName(slot + 1);
            const auto right = registerName(slot + 2);
            if (op == u"+") out += reg + QStringLiteral("=\\numexpr") + left + u'+' + right + QStringLiteral("\\relax ");
            else if (op == u"-") out += reg + QStringLiteral("=\\numexpr") + left + u'-' + right + QStringLiteral("\\relax ");
            else if (op == u"*") out += reg + QStringLiteral("=\\numexpr") + left + u'*' + right + QStringLiteral("\\relax ");
            else if (op == u"//") out += reg + QStringLiteral("=\\numexpr") + left + u'/' + right + QStringLiteral("\\relax ");
            else if (op == u"%") {
                out += reg + QStringLiteral("=\\numexpr") + left + QStringLiteral("-((") + left + u'/' + right
                    + QStringLiteral(")*") + right + QStringLiteral(")\\relax ");
            } else {
                error_ = QStringLiteral("不支持的运算符 %1").arg(op);
                return false;
            }
            return true;
        }
        case Kind::Conditional: {
            if (!emitCondition(*node.b, slot + 1, out)) return false;
            out += QStringLiteral("\\ifnum") + registerName(slot + 1) + QStringLiteral("=1 ");
            if (!emitNumeric(*node.a, slot, out)) return false;
            out += QStringLiteral("\\else ");
            if (!emitNumeric(*node.c, slot, out)) return false;
            out += QStringLiteral("\\fi ");
            return true;
        }
        default:
            error_ = QStringLiteral("此处需要数字");
            return false;
        }
    }

    bool emitCompareRaw(int targetSlot, const QString& left, const QString& right, const QString& op, QString& out)
    {
        if (tooDeep(targetSlot + 3)) return false;
        const auto target = registerName(targetSlot);
        QString texOp;
        bool invert = false;
        if (op == u"==") texOp = QStringLiteral("=");
        else if (op == u"!=") { texOp = QStringLiteral("="); invert = true; }
        else if (op == u"<") texOp = QStringLiteral("<");
        else if (op == u">") texOp = QStringLiteral(">");
        else if (op == u"<=") { texOp = QStringLiteral(">"); invert = true; }
        else if (op == u">=") { texOp = QStringLiteral("<"); invert = true; }
        else {
            error_ = QStringLiteral("不支持的比较运算符");
            return false;
        }
        out += QStringLiteral("\\ifnum") + left + texOp + right + u' '
            + target + (invert ? QStringLiteral("=0\\relax\\else ") : QStringLiteral("=1\\relax\\else "))
            + target + (invert ? QStringLiteral("=1\\relax\\fi ") : QStringLiteral("=0\\relax\\fi "));
        return true;
    }

    bool emitCondition(const FooterExpression::Node& node, int slot, QString& out)
    {
        if (tooDeep(slot)) return false;
        using Kind = FooterExpression::Node::Kind;
        const auto reg = registerName(slot);
        if (node.kind == Kind::Boolean) {
            out += reg + u'=' + (node.boolean ? QStringLiteral("1") : QStringLiteral("0")) + QStringLiteral("\\relax ");
            return true;
        }
        if (node.kind == Kind::Unary && node.text == u"not") {
            if (!emitCondition(*node.a, slot + 1, out)) return false;
            out += QStringLiteral("\\ifnum") + registerName(slot + 1) + QStringLiteral("=1 ") + reg
                + QStringLiteral("=0\\relax\\else ") + reg + QStringLiteral("=1\\relax\\fi ");
            return true;
        }
        if (node.kind == Kind::Binary && (node.text == u"and" || node.text == u"or")) {
            if (!emitCondition(*node.a, slot + 1, out)) return false;
            if (!emitCondition(*node.b, slot + 2, out)) return false;
            const auto left = registerName(slot + 1);
            const auto right = registerName(slot + 2);
            if (node.text == u"and") {
                out += QStringLiteral("\\ifnum") + left + QStringLiteral("=1 \\ifnum") + right
                    + QStringLiteral("=1 ") + reg + QStringLiteral("=1\\relax\\else ") + reg
                    + QStringLiteral("=0\\relax\\fi \\else ") + reg + QStringLiteral("=0\\relax\\fi ");
            } else {
                out += QStringLiteral("\\ifnum") + left + QStringLiteral("=1 ") + reg
                    + QStringLiteral("=1\\relax\\else \\ifnum") + right + QStringLiteral("=1 ") + reg
                    + QStringLiteral("=1\\relax\\else ") + reg + QStringLiteral("=0\\relax\\fi \\fi ");
            }
            return true;
        }
        if (node.kind == Kind::Binary && (node.text == u"==" || node.text == u"!=" || node.text == u"<"
            || node.text == u"<=" || node.text == u">" || node.text == u">=")) {
            QString typeError;
            const auto leftType = inferType(*node.a, typeError);
            const auto rightType = inferType(*node.b, typeError);
            if (!typeError.isEmpty()) {
                error_ = typeError;
                return false;
            }
            if (leftType == ExprType::String || rightType == ExprType::String) {
                const auto left = expandableText(*node.a);
                const auto right = expandableText(*node.b);
                if (left.isEmpty() || right.isEmpty()) {
                    error_ = QStringLiteral("LaTeX 导出暂不支持对动态字符串做比较");
                    return false;
                }
                const auto sign = registerName(slot + 1);
                const auto zero = registerName(slot + 2);
                out += sign + QStringLiteral("=\\numexpr\\strcmp{") + left + QStringLiteral("}{") + right
                    + QStringLiteral("}\\relax ");
                out += zero + QStringLiteral("=0\\relax ");
                return emitCompareRaw(slot, sign, zero, node.text, out);
            }
            if (!emitNumeric(*node.a, slot + 1, out)) return false;
            if (!emitNumeric(*node.b, slot + 2, out)) return false;
            return emitCompareRaw(slot, registerName(slot + 1), registerName(slot + 2), node.text, out);
        }
        const auto type = inferType(node, error_);
        if (!error_.isEmpty()) return false;
        if (type == ExprType::String) {
            const auto text = expandableText(node);
            if (text.isEmpty()) {
                error_ = QStringLiteral("LaTeX 导出暂不支持对动态字符串做真值判断");
                return false;
            }
            const auto sign = registerName(slot + 1);
            const auto zero = registerName(slot + 2);
            out += sign + QStringLiteral("=\\numexpr\\strcmp{") + text + QStringLiteral("}{}\\relax ");
            out += zero + QStringLiteral("=0\\relax ");
            return emitCompareRaw(slot, sign, zero, QStringLiteral("!="), out);
        }
        if (!emitNumeric(node, slot, out)) return false;
        out += QStringLiteral("\\ifnum") + reg + QStringLiteral("=0 ") + reg + QStringLiteral("=0\\relax\\else ")
            + reg + QStringLiteral("=1\\relax\\fi ");
        return true;
    }

    bool emitLayout(const FooterExpression::Node& node, int slot, QString& left, QString& middle, QString& right)
    {
        if (tooDeep(slot)) return false;
        using Kind = FooterExpression::Node::Kind;
        if (node.kind == Kind::Conditional) {
            QString conditionCode;
            if (!emitCondition(*node.b, slot + 1, conditionCode)) return false;
            QString l, m, r;
            if (!emitLayout(*node.a, slot, l, m, r)) return false;
            QString l2, m2, r2;
            if (!emitLayout(*node.c, slot, l2, m2, r2)) return false;
            const QString prefix = conditionCode + QStringLiteral("\\ifnum") + registerName(slot + 1) + QStringLiteral("=1 ");
            left += prefix + l + QStringLiteral("\\else ") + l2 + QStringLiteral("\\fi ");
            middle += prefix + m + QStringLiteral("\\else ") + m2 + QStringLiteral("\\fi ");
            right += prefix + r + QStringLiteral("\\else ") + r2 + QStringLiteral("\\fi ");
            return true;
        }
        if (node.kind == Kind::Binary && node.text == u"+") {
            return emitLayout(*node.a, slot, left, middle, right)
                && emitLayout(*node.b, slot, left, middle, right);
        }
        if (node.kind == Kind::Call) {
            QString* target = node.text == u"left" ? &left : node.text == u"right" ? &right : &middle;
            return emitText(*node.a, slot, *target);
        }
        error_ = QStringLiteral("布局表达式无效，请使用 left()/middle()/right()");
        return false;
    }

    bool emitText(const FooterExpression::Node& node, int slot, QString& out)
    {
        if (tooDeep(slot)) return false;
        using Kind = FooterExpression::Node::Kind;
        if (node.kind == Kind::Call || (node.kind == Kind::Conditional && inferType(node, error_) == ExprType::Layout)) {
            if (error_.isEmpty()) error_ = QStringLiteral("布局函数不能嵌套在文本中");
            return false;
        }
        switch (node.kind) {
        case Kind::String:
            out += texEscape(node.text);
            return true;
        case Kind::FString:
            for (const auto& piece : node.pieces) {
                out += texEscape(piece.literal);
                if (!piece.expression) continue;
                const auto type = inferType(*piece.expression, error_);
                if (!error_.isEmpty()) return false;
                if (type == ExprType::String) {
                    if (!piece.formatSpec.isEmpty() && piece.formatSpec != u"s") {
                        error_ = QStringLiteral("字符串不能使用格式 %1").arg(piece.formatSpec);
                        return false;
                    }
                    if (!emitText(*piece.expression, slot, out)) return false;
                } else {
                    if (piece.formatSpec == u"s") {
                        error_ = QStringLiteral("格式 s 只能用于字符串");
                        return false;
                    }
                    if (!emitNumeric(*piece.expression, slot, out)) return false;
                    if (!appendFormattedCount(slot, piece.formatSpec, out)) return false;
                }
            }
            return true;
        case Kind::Variable:
            if (isLegacyPageText(node)) {
                out += QStringLiteral("\\thepage ");
                return true;
            }
            if (!emitNumeric(node, slot, out)) return false;
            out += QStringLiteral("\\number") + registerName(slot) + u' ';
            return true;
        case Kind::Unary:
        case Kind::Binary: {
            const auto type = inferType(node, error_);
            if (!error_.isEmpty()) return false;
            if (type == ExprType::String) {
                if (node.kind == Kind::Binary && node.text == u"+") {
                    return emitText(*node.a, slot, out) && emitText(*node.b, slot, out);
                }
                error_ = QStringLiteral("不支持的字符串表达式");
                return false;
            }
            if (!emitNumeric(node, slot, out)) return false;
            out += QStringLiteral("\\number") + registerName(slot) + u' ';
            return true;
        }
        case Kind::Conditional: {
            const auto type = inferType(node, error_);
            if (!error_.isEmpty()) return false;
            if (!emitCondition(*node.b, slot + 1, out)) return false;
            out += QStringLiteral("\\ifnum") + registerName(slot + 1) + QStringLiteral("=1 ");
            if (type == ExprType::String) {
                if (!emitText(*node.a, slot, out)) return false;
                out += QStringLiteral("\\else ");
                if (!emitText(*node.c, slot, out)) return false;
                out += QStringLiteral("\\fi ");
            } else {
                if (!emitNumeric(*node.a, slot, out)) return false;
                out += QStringLiteral("\\number") + registerName(slot) + QStringLiteral(" \\else ");
                if (!emitNumeric(*node.c, slot, out)) return false;
                out += QStringLiteral("\\number") + registerName(slot) + QStringLiteral(" \\fi ");
            }
            return true;
        }
        default:
            if (!emitNumeric(node, slot, out)) return false;
            out += QStringLiteral("\\number") + registerName(slot) + u' ';
            return true;
        }
    }

    bool appendFormattedCount(int slot, const QString& spec, QString& out)
    {
        const auto reg = registerName(slot);
        if (spec.isEmpty() || spec == u"d") {
            out += QStringLiteral("\\number") + reg + u' ';
            return true;
        }
        if (spec == u"roman") {
            out += QStringLiteral("\\romannumeral") + reg + u' ';
            return true;
        }
        if (spec == u"ROMAN") {
            out += QStringLiteral("\\uppercase\\expandafter{\\romannumeral") + reg + QStringLiteral("} ");
            return true;
        }
        static const QRegularExpression padded(QStringLiteral(R"(^(0?)([0-9]{1,3})d$)"));
        const auto match = padded.match(spec);
        if (!match.hasMatch()) {
            error_ = QStringLiteral("不支持的格式说明：%1").arg(spec);
            return false;
        }
        const int width = match.captured(2).toInt();
        if (width < 1 || width > 6) {
            error_ = QStringLiteral("格式宽度超出范围");
            return false;
        }
        const bool zero = match.captured(1) == u"0";
        qlonglong threshold = 1;
        for (int i = 1; i < width; ++i) threshold *= 10;
        for (int i = width - 1; i >= 1; --i) {
            out += QStringLiteral("\\ifnum") + reg + u'<' + QString::number(threshold) + u' '
                + (zero ? QStringLiteral("0") : QStringLiteral("\\ ")) + QStringLiteral("\\fi ");
            threshold /= 10;
        }
        out += QStringLiteral("\\number") + reg + u' ';
        return true;
    }

    static QString texEscape(QString text)
    {
        QString result;
        result.reserve(text.size() + 16);
        for (const QChar ch : text) {
            switch (ch.unicode()) {
            case '\\': result += QStringLiteral("\\textbackslash{}"); break;
            case '{': result += QStringLiteral("\\{"); break;
            case '}': result += QStringLiteral("\\}"); break;
            case '$': result += QStringLiteral("\\$"); break;
            case '&': result += QStringLiteral("\\&"); break;
            case '#': result += QStringLiteral("\\#"); break;
            case '%': result += QStringLiteral("\\%"); break;
            case '_': result += QStringLiteral("\\_"); break;
            case '~': result += QStringLiteral("\\textasciitilde{}"); break;
            case '^': result += QStringLiteral("\\textasciicircum{}"); break;
            case ' ': result += QStringLiteral("\\ "); break;
            case '\t':
            case '\n':
            case '\r': result += QStringLiteral("\\ "); break;
            default: result += ch; break;
            }
        }
        return result;
    }

    int sectionCount_ = 1;
    QString& error_;
};

void collectVariables(const FooterExpression::Node& node, bool& pages, bool& sectionPages)
{
    using Kind = FooterExpression::Node::Kind;
    if (node.kind == Kind::Variable) {
        const auto* spec = ExpressionSpec::variable(node.text);
        if (!spec) return;
        if (spec->id == ExpressionSpec::VariableId::Pages) pages = true;
        if (spec->id == ExpressionSpec::VariableId::SectionPages) sectionPages = true;
        return;
    }
    if (node.kind == Kind::FString) {
        for (const auto& piece : node.pieces) {
            if (piece.expression) collectVariables(*piece.expression, pages, sectionPages);
        }
        return;
    }
    if (node.a) collectVariables(*node.a, pages, sectionPages);
    if (node.b) collectVariables(*node.b, pages, sectionPages);
    if (node.c) collectVariables(*node.c, pages, sectionPages);
}

QString sectionSuffix(int sectionIndex)
{
    QString suffix;
    int value = sectionIndex;
    do {
        suffix.prepend(QChar('A' + value % 26));
        value = value / 26 - 1;
    } while (value >= 0);
    return suffix;
}

}

bool FooterScript::isEmpty() const
{
    return expression.trimmed().isEmpty();
}

bool FooterText::isEmpty() const
{
    return left.isEmpty() && middle.isEmpty() && right.isEmpty() && style.isEmpty();
}

Section defaultSection()
{
    Section section;
    section.footer.expression = QStringLiteral("{PAGE}");
    return section;
}

Section blankSection()
{
    Section section;
    section.header.expression.clear();
    section.footer.expression.clear();
    return section;
}

Section newSectionAfter(const Section& previous)
{
    Section section;
    section.header.expression.clear();
    section.footer.expression.clear();
    section.numbering.format = previous.numbering.format;
    section.numbering.start = 0;
    return section;
}

int sectionCount(const QTextDocument& document)
{
    int count = 1;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (isSectionBreak(block)) ++count;
    }
    return count;
}

int sectionIndexAt(const QTextDocument& document, int position)
{
    const auto target = document.findBlock(qBound(0, position, qMax(0, document.characterCount() - 1)));
    if (!target.isValid()) return 0;
    int index = 0;
    for (auto block = document.begin(); block.isValid() && block.position() <= target.position(); block = block.next()) {
        if (isSectionBreak(block)) ++index;
    }
    return index;
}

Section section(const QTextDocument& document, int index)
{
    if (index <= 0) {
        const auto data = sectionProperty(document);
        if (data.isEmpty()) return defaultSection();
        return decodeSection(data).value_or(defaultSection());
    }
    int current = 0;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (!isSectionBreak(block)) continue;
        ++current;
        if (current == index) {
            const auto data = sectionProperty(block);
            Section result;
            if (!data.isEmpty()) {
                result = decodeSection(data).value_or(result);
            }
            result.header.expression.clear();
            result.footer.expression.clear();
            return result;
        }
    }
    return newSectionAfter(defaultSection());
}

QList<Section> sections(const QTextDocument& document)
{
    QList<Section> result;
    result.append(section(document, 0));
    int index = 0;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (!isSectionBreak(block)) continue;
        ++index;
        result.append(section(document, index));
    }
    return result;
}

void setSection(QTextDocument& document, int index, const Section& value)
{
    const auto data = sectionPropertyData(value);
    if (index <= 0) {
        auto* root = document.rootFrame();
        auto format = root->frameFormat();
        if (format.property(SectionSettingsProperty).toByteArray() == data) return;
        format.setProperty(SectionSettingsProperty, data);
        root->setFrameFormat(format);
        return;
    }
    int current = 0;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (!isSectionBreak(block)) continue;
        ++current;
        if (current != index) continue;
        auto format = block.blockFormat();
        if (format.property(SectionSettingsProperty).toByteArray() == data) return;
        format.setProperty(SectionSettingsProperty, data);
        QTextCursor cursor(block);
        cursor.setBlockFormat(format);
        return;
    }
}

void setInitialSection(QTextDocument& document, const Section& value)
{
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    format.setProperty(SectionSettingsProperty, sectionPropertyData(value));
    root->setFrameFormat(format);
}

FooterScript headerScript(const QTextDocument& document)
{
    return section(document, 0).header;
}

void setHeaderScript(QTextDocument& document, const FooterScript& script)
{
    auto root = section(document, 0);
    root.header = script;
    setSection(document, 0, root);
}

FooterScript footerScript(const QTextDocument& document)
{
    return section(document, 0).footer;
}

void setFooterScript(QTextDocument& document, const FooterScript& script)
{
    auto root = section(document, 0);
    root.footer = script;
    setSection(document, 0, root);
}

bool isSectionBreak(const QTextBlock& block)
{
    return block.isValid() && block.blockFormat().boolProperty(SectionBreakProperty);
}

bool isBlankSectionSetup(const Section& value)
{
    return value == blankSection();
}

bool hasSectionsOrPageSetup(const QTextDocument& document)
{
    return sectionCount(document) > 1 || !isBlankSectionSetup(section(document, 0));
}

QString validateFooterScript(const FooterScript& script, int* zone)
{
    if (zone) *zone = -1;
    if (script.expression.trimmed().isEmpty()) return {};
    const auto compiled = FooterExpression::compile(script.expression);
    return compiled.ok ? QString{} : compiled.error;
}

QString validateScript(const FooterScript& script)
{
    return validateFooterScript(script);
}

QList<PageInfo> pageInfos(const QTextDocument& document)
{
    const int count = qMax(1, document.pageCount());
    const auto all = sections(document);
    const auto breaks = sectionBreakBlocks(document);
    QList<int> startPages{0};
    const qreal stride = document.pageSize().height();
    auto* layout = document.documentLayout();
    for (const auto& block : breaks) {
        int page = 0;
        if (stride > 0) {
            const qreal top = layout->blockBoundingRect(block).top();
            page = qBound(0, int(top / stride), count - 1);
        }
        startPages.append(qMax(startPages.last(), page));
    }
    QList<PageInfo> infos;
    for (int page = 0; page < count; ++page) {
        PageInfo info;
        info.index = page;
        info.pages = count;
        info.sections = int(all.size());
        info.sectionIndex = 0;
        info.sectionFirstPage = 0;
        info.pageNumber = page + 1;
        info.sectionPageIndex = page;
        info.sectionPages = count;
        info.format = all.value(0).numbering.format;
        info.pageText = formatPageNumber(info.pageNumber, info.format);
        infos.append(info);
    }
    int previousNumber = 0;
    for (int index = 0; index < all.size(); ++index) {
        const auto& current = all.at(index);
        const int first = startPages.value(index, count - 1);
        const int next = index + 1 < startPages.size() ? startPages.at(index + 1) : count;
        const int last = qMin(count, next);
        if (first >= last) continue;
        int number = current.numbering.start > 0 ? current.numbering.start
            : index == 0 ? 1 : previousNumber + 1;
        for (int page = first; page < last; ++page) {
            auto& info = infos[page];
            info.sectionIndex = index;
            info.sectionFirstPage = first;
            info.pageNumber = number;
            info.format = current.numbering.format;
            info.pageText = formatPageNumber(number, current.numbering.format);
            info.sectionPageIndex = page - first;
            previousNumber = number;
            ++number;
        }
        for (int page = first; page < last; ++page) {
            infos[page].sectionPages = last - first;
        }
    }
    return infos;
}

FooterText evaluatePart(const QTextDocument& document, const FooterScript& script, int pageIndex)
{
    FooterText result;
    if (script.isEmpty()) return result;
    const auto infos = pageInfos(document);
    if (pageIndex < 0 || pageIndex >= infos.size()) return result;
    const auto compiled = FooterExpression::compile(script.expression);
    if (!compiled.ok) {
        result.error = compiled.error;
        return result;
    }
    const auto context = evalContext(document, infos.at(pageIndex));
    const auto evaluated = FooterExpression::evaluate(*compiled.node, context);
    if (!evaluated.ok) {
        result.error = evaluated.error;
        return result;
    }
    result.style = compiled.style;
    if (evaluated.value.type == FooterExpression::ValueType::Layout) {
        result.left = evaluated.value.left;
        result.middle = evaluated.value.middle;
        result.right = evaluated.value.right;
    } else {
        result.middle = evaluated.value.text();
    }
    return result;
}

FooterText headerText(const QTextDocument& document, int pageIndex)
{
    return evaluatePart(document, headerScript(document), pageIndex);
}

FooterText footerText(const QTextDocument& document, int pageIndex)
{
    return evaluatePart(document, footerScript(document), pageIndex);
}

void paintPart(QPainter& painter, const FooterText& text, int pageIndex,
    const QRectF& paperRect, qreal margin, qreal pixelsPerPoint, bool header)
{
    Q_UNUSED(pageIndex);
    if (text.isEmpty()) return;
    QFont font;
    font.setFamilies({QStringLiteral("Times New Roman"), QStringLiteral("SimSun")});
    font.setPointSizeF(10.5);
    const QFontMetricsF metrics(font, painter.device());
    const qreal available = qMax(0.0, paperRect.width() - 2.0 * margin);
    const qreal left = paperRect.left() + margin;
    const qreal baseline = header
        ? paperRect.top() + 42.0 * pixelsPerPoint + metrics.ascent()
        : paperRect.bottom() - 42.0 * pixelsPerPoint;
    painter.save();
    painter.setClipRect(paperRect);
    painter.setFont(font);
    painter.setPen(QColor(QStringLiteral("#202a27")));
    const auto drawBorder = [&](const FooterExpression::BorderLine& border, qreal y) {
        if (!border.enabled || available <= 0.0) return;
        QColor color(border.color);
        if (!color.isValid()) color = QColor(QStringLiteral("#000000"));
        QPen pen(color);
        pen.setWidthF(qMax(0.5, border.width * pixelsPerPoint));
        painter.setPen(pen);
        painter.drawLine(QPointF(left, y), QPointF(left + available, y));
    };
    const qreal topLine = baseline - metrics.ascent() - 2.0 * pixelsPerPoint;
    const qreal bottomLine = baseline + metrics.descent() + 2.0 * pixelsPerPoint;
    drawBorder(text.style.top, topLine);
    drawBorder(text.style.bottom, bottomLine);
    painter.setPen(QColor(QStringLiteral("#202a27")));
    if (!text.left.isEmpty()) {
        painter.drawText(QPointF(left, baseline), text.left);
    }
    if (!text.middle.isEmpty()) {
        const qreal x = left + (available - metrics.horizontalAdvance(text.middle)) / 2.0;
        painter.drawText(QPointF(x, baseline), text.middle);
    }
    if (!text.right.isEmpty()) {
        const qreal x = left + available - metrics.horizontalAdvance(text.right);
        painter.drawText(QPointF(x, baseline), text.right);
    }
    painter.restore();
}

void paintHeader(QPainter& painter, const QTextDocument& document, int pageIndex,
    const QRectF& paperRect, qreal margin, qreal pixelsPerPoint)
{
    paintPart(painter, headerText(document, pageIndex), pageIndex, paperRect, margin, pixelsPerPoint, true);
}

void paintFooter(QPainter& painter, const QTextDocument& document, int pageIndex,
    const QRectF& paperRect, qreal margin, qreal pixelsPerPoint)
{
    paintPart(painter, footerText(document, pageIndex), pageIndex, paperRect, margin, pixelsPerPoint, false);
}

WordCompatibility wordCompatibility(const QTextDocument& document)
{
    if (const auto plan = FooterWord::compile(document, Slot::Footer); !plan.error.isEmpty()) {
        return WordCompatibility{false, plan.error};
    }
    if (const auto plan = FooterWord::compile(document, Slot::Header); !plan.error.isEmpty()) {
        return WordCompatibility{false, plan.error};
    }
    return WordCompatibility{true, {}};
}

QString formatPageNumber(int number, NumberFormat format)
{
    switch (format) {
    case NumberFormat::Arabic:
        return QString::number(number);
    case NumberFormat::LowerRoman:
        return romanNumber(number, false);
    case NumberFormat::UpperRoman:
        return romanNumber(number, true);
    }
    return QString::number(number);
}

QString pageHeaderFooterLatex(const QTextDocument& document)
{
    const auto header = headerScript(document);
    const auto footer = footerScript(document);
    if (header.isEmpty() && footer.isEmpty()) return {};
    const auto allSections = sections(document);
    const int sectionCountValue = int(allSections.size());
    bool usesPages = false;
    bool usesSectionPages = false;
    const auto generatePart = [&](const FooterScript& script, QString& leftCode,
                                  QString& middleCode, QString& rightCode,
                                  FooterExpression::LineStyle& style) {
        if (script.isEmpty()) return true;
        const auto compiled = FooterExpression::compile(script.expression);
        if (!compiled.ok) return false;
        style = compiled.style;
        QString error;
        LatexGenerator generator(sectionCountValue, error);
        if (!generator.generate(*compiled.node, leftCode, middleCode, rightCode)) return false;
        usesPages = usesPages || generator.usesPages;
        usesSectionPages = usesSectionPages || generator.usesSectionPages;
        collectVariables(*compiled.node, usesPages, usesSectionPages);
        return true;
    };
    QString headLeft, headMiddle, headRight;
    QString footLeft, footMiddle, footRight;
    FooterExpression::LineStyle headStyle, footStyle;
    if (!generatePart(header, headLeft, headMiddle, headRight, headStyle)
        || !generatePart(footer, footLeft, footMiddle, footRight, footStyle)) {
        return {};
    }
    const auto ruleFor = [](const FooterExpression::BorderLine& border, bool above) {
        if (!border.enabled) return QString{};
        QString color = border.color;
        if (color.startsWith(u'#')) color.remove(0, 1);
        color = color.toUpper();
        const QString width = QString::number(border.width, 'g', 4) + QStringLiteral("bp");
        const QString raise = above ? QStringLiteral("10bp") : QStringLiteral("-5bp");
        return QStringLiteral("\\rlap{\\smash{\\raisebox{%1}{\\textcolor[HTML]{%2}{\\rule{\\textwidth}{%3}}}}}")
            .arg(raise, color, width);
    };
    const QString headTopRule = ruleFor(headStyle.top, true);
    const QString headBottomRule = ruleFor(headStyle.bottom, false);
    const QString footTopRule = ruleFor(footStyle.top, true);
    const QString footBottomRule = ruleFor(footStyle.bottom, false);
    const bool usesAux = usesPages || usesSectionPages;

    QString result;
    result += QString::fromLatin1(FooterLatexBegin) + u'\n';
    result += QStringLiteral("\\makeatletter\n");
    result += QStringLiteral("\\newcount\\MedleySectionIndex\\relax\n");
    result += QStringLiteral("\\newcount\\MedleySectionStart\\relax\n");
    for (int slot = 0; slot < 26; ++slot) {
        result += QStringLiteral("\\newcount\\MedleyCalc%1\\relax\n").arg(QChar(u'A' + slot));
    }
    result += QStringLiteral("\\providecommand\\MedleyPhysicalPages{0}\n");
    for (int index = 0; index < sectionCountValue; ++index) {
        result += QStringLiteral("\\providecommand\\MedleySecPages%1{0}\n").arg(sectionSuffix(index));
    }
    result += QStringLiteral("\\let\\MedleyCurrentSectionPages\\MedleySecPagesA\n");
    if (usesAux) {
        result += QStringLiteral("\\def\\MedleyFinishSection#1{\\protected@write\\@auxout{}{\\string\\gdef\\string\\MedleySecPages#1{\\number\\numexpr\\ReadonlyShipoutCounter-\\MedleySectionStart\\relax}}}\n");
        result += QStringLiteral("\\def\\MedleyFinishSectionAtEnd#1{\\protected@write\\@auxout{}{\\string\\gdef\\string\\MedleyPhysicalPages{\\number\\numexpr\\ReadonlyShipoutCounter+1\\relax}\\string\\gdef\\string\\MedleySecPages#1{\\number\\numexpr\\ReadonlyShipoutCounter+1-\\MedleySectionStart\\relax}}}\n");
    } else {
        result += QStringLiteral("\\def\\MedleyFinishSection#1{}\n");
        result += QStringLiteral("\\def\\MedleyFinishSectionAtEnd#1{}\n");
    }
    result += QStringLiteral("\\newcommand\\MedleyHeadRuleTop{%1}\n").arg(headTopRule);
    result += QStringLiteral("\\newcommand\\MedleyHeadRuleBottom{%1}\n").arg(headBottomRule);
    result += QStringLiteral("\\newcommand\\MedleyFootRuleTop{%1}\n").arg(footTopRule);
    result += QStringLiteral("\\newcommand\\MedleyFootRuleBottom{%1}\n").arg(footBottomRule);
    result += QStringLiteral("\\newcommand\\MedleyHeadLeft{%1}\n").arg(headLeft);
    result += QStringLiteral("\\newcommand\\MedleyHeadMiddle{%1}\n").arg(headMiddle);
    result += QStringLiteral("\\newcommand\\MedleyHeadRight{%1}\n").arg(headRight);
    result += QStringLiteral("\\newcommand\\MedleyFootLeft{%1}\n").arg(footLeft);
    result += QStringLiteral("\\newcommand\\MedleyFootMiddle{%1}\n").arg(footMiddle);
    result += QStringLiteral("\\newcommand\\MedleyFootRight{%1}\n").arg(footRight);
    result += QStringLiteral("\\newcommand\\MedleyHeadLine{\\hb@xt@\\textwidth{\\normalfont\\fontsize{10.5bp}{12.6bp}\\selectfont\\MedleyHeadRuleTop\\MedleyHeadRuleBottom\\rlap{\\MedleyHeadLeft}\\hfil\\MedleyHeadMiddle\\hfil\\llap{\\MedleyHeadRight}}}\n");
    result += QStringLiteral("\\newcommand\\MedleyFootLine{\\hb@xt@\\textwidth{\\normalfont\\fontsize{10.5bp}{12.6bp}\\selectfont\\MedleyFootRuleTop\\MedleyFootRuleBottom\\rlap{\\MedleyFootLeft}\\hfil\\MedleyFootMiddle\\hfil\\llap{\\MedleyFootRight}}}\n");
    result += QStringLiteral("\\def\\ps@Medley{\\let\\@mkboth\\@gobbletwo\\def\\@oddhead{\\MedleyHeadLine}\\let\\@evenhead\\@oddhead\\def\\@oddfoot{\\MedleyFootLine}\\let\\@evenfoot\\@oddfoot}\n");
    result += QStringLiteral("\\makeatother\n");
    result += QStringLiteral("\\pagestyle{Medley}\n");
    for (int index = 0; index < sectionCountValue; ++index) {
        const auto& current = allSections.at(index);
        const auto suffix = sectionSuffix(index);
        result += QStringLiteral("\\newcommand\\MedleySection%1{%\n").arg(suffix);
        if (current.numbering.start > 0) {
            result += QStringLiteral("  \\setcounter{page}{%1}%\n").arg(current.numbering.start);
        }
        const auto pageCommand = current.numbering.format == NumberFormat::LowerRoman ? QStringLiteral("\\roman{page}")
            : current.numbering.format == NumberFormat::UpperRoman ? QStringLiteral("\\Roman{page}")
            : QStringLiteral("\\arabic{page}");
        result += QStringLiteral("  \\renewcommand\\thepage{%1}%\n").arg(pageCommand);
        result += QStringLiteral("  \\MedleySectionIndex=%1\\relax\n").arg(index);
        result += QStringLiteral("  \\MedleySectionStart=\\ReadonlyShipoutCounter\\relax\n");
        result += QStringLiteral("  \\let\\MedleyCurrentSectionPages\\MedleySecPages%1\n").arg(suffix);
        result += QStringLiteral("}\n");
    }
    result += QString::fromLatin1(FooterLatexEnd) + u'\n';
    return result;
}

QString sectionLatexCommand(int sectionIndex)
{
    return QStringLiteral("\\MedleySection") + sectionSuffix(qMax(0, sectionIndex));
}

QString sectionLatexSuffix(int sectionIndex)
{
    return sectionSuffix(qMax(0, sectionIndex));
}

bool needsLastPageLabel(const QTextDocument& document)
{
    Q_UNUSED(document);
    return false;
}

QString lastPageLabelLatex()
{
    return {};
}

QByteArray encodeSection(const Section& value)
{
    return sectionPropertyData(value);
}

std::optional<Section> decodeSection(const QByteArray& data)
{
    if (data.size() > 256 * 1024) return std::nullopt;
    const auto document = QJsonDocument::fromJson(data);
    if (!document.isObject()) return std::nullopt;
    const auto object = document.object();
    const auto numberingValue = object.value("numbering");
    if (!numberingValue.isObject()) return std::nullopt;
    const auto numbering = numberingValue.toObject();
    Section result;
    result.header.expression.clear();
    result.footer.expression.clear();
    const auto format = numberFormatFromName(numbering.value("format").toString("arabic"));
    if (!format) return std::nullopt;
    result.numbering.format = *format;
    const int start = numbering.value("start").toInt(0);
    if (start < 0 || start > 99999) return std::nullopt;
    result.numbering.start = start;
    if (object.contains("headerScript")) {
        const auto script = object.value("headerScript");
        if (!script.isObject()) return std::nullopt;
        result.header = scriptFromJson(script.toObject());
    }
    if (object.contains("footerScript")) {
        const auto script = object.value("footerScript");
        if (!script.isObject()) return std::nullopt;
        result.footer = scriptFromJson(script.toObject());
    } else if (object.contains("footer")) {
        const bool enabled = numbering.value("enabled").toBool(true);
        result.footer = migrateOldFooter(object, enabled);
    } else {
        result.footer.expression.clear();
    }
    return result;
}

QString encodeSectionBase64(const Section& value)
{
    return QString::fromLatin1(encodeSection(value).toBase64());
}

std::optional<Section> decodeSectionBase64(QStringView text)
{
    const auto bytes = QByteArray::fromBase64(text.toLatin1());
    if (bytes.size() > 256 * 1024) return std::nullopt;
    return decodeSection(bytes);
}

}
