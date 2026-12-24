#include "expression_spec.h"

namespace ExpressionSpec {
namespace {

QList<VariableSpec> buildVariables()
{
    QList<VariableSpec> result;
    const auto add = [&](VariableId id, const char* name, const char* completionDetail,
                         VariableType type, const char* guideMeaning,
                         const char* guideExample, bool legacy = false) {
        VariableSpec spec;
        spec.id = id;
        spec.name = QString::fromLatin1(name);
        spec.completionDetail = QString::fromUtf8(completionDetail);
        spec.type = type;
        spec.guideMeaning = QString::fromUtf8(guideMeaning);
        spec.guideExample = QString::fromUtf8(guideExample);
        spec.legacy = legacy;
        result.append(std::move(spec));
    };
    add(VariableId::Page, "PAGE", "当前逻辑页码数值", VariableType::Int,
        "当前页逻辑页码数值，受分节起始页码影响。",
        "<code>{PAGE}</code> → 1；<code>{PAGE:roman}</code> → i");
    add(VariableId::Pages, "PAGES", "文档总页数", VariableType::Int,
        "文档总页数。",
        "<code>共 {PAGES} 页</code> → 共 3 页");
    add(VariableId::Index, "INDEX", "物理页下标（从 0 开始）", VariableType::Int,
        "物理页下标，从 0 开始，跨分节连续。",
        "<code>{INDEX}</code> → 0");
    add(VariableId::Section, "SECTION", "当前节序号（从 1 开始）", VariableType::Int,
        "当前节序号，从 1 开始。",
        "<code>第 {SECTION} 节</code> → 第 1 节");
    add(VariableId::SectionIndex, "SECTION_INDEX", "当前节序号（从 0 开始）", VariableType::Int,
        "当前节序号，从 0 开始。",
        "<code>{SECTION_INDEX}</code> → 0");
    add(VariableId::Sections, "SECTIONS", "文档总节数", VariableType::Int,
        "文档总节数。",
        "<code>共 {SECTIONS} 节</code> → 共 2 节");
    add(VariableId::SectionPageIndex, "SECTION_PAGE_INDEX", "本节内页下标（从 0 开始）",
        VariableType::Int,
        "当前页在本节内的页下标，从 0 开始。",
        "<code>{SECTION_PAGE_INDEX}</code> → 0");
    add(VariableId::SectionPages, "SECTION_PAGES", "本节总页数", VariableType::Int,
        "当前节总页数。",
        "<code>本节共 {SECTION_PAGES} 页</code> → 本节共 2 页");
    add(VariableId::LegacyPageText, "PAGE_TEXT", "", VariableType::String,
        "", "", true);
    return result;
}

QList<FunctionSpec> buildFunctions()
{
    QList<FunctionSpec> result;
    const auto addLayout = [&](const char* name, const char* signature, const char* detail,
                               const char* summary, const char* parameterDescription) {
        FunctionSpec spec;
        spec.name = QString::fromLatin1(name);
        spec.kind = FunctionKind::Layout;
        spec.signature = QString::fromUtf8(signature);
        spec.completionDetail = QString::fromUtf8(detail);
        spec.guideSummary = QString::fromUtf8(summary);
        ParameterSpec parameter;
        parameter.name = QStringLiteral("内容");
        parameter.description = QString::fromUtf8(parameterDescription);
        spec.parameters.append(std::move(parameter));
        spec.insertText = spec.name + QStringLiteral("()");
        spec.cursorOffset = int(spec.name.size()) + 1;
        result.append(std::move(spec));
    };
    addLayout("left", "left(内容)", "布局函数 · 左栏",
        "放在左栏；如 <code>left(\"文档标题\")</code>。<code>left()</code> 表示空左栏。",
        "内容：文本或表达式，例如 left(\"标题\")");
    addLayout("middle", "middle(内容)", "布局函数 · 中栏",
        "放在中间栏；默认页脚模板就输出在中间栏。",
        "内容：文本或表达式");
    addLayout("right", "right(内容)", "布局函数 · 右栏",
        "放在右栏；如 <code>right(f\"第 {PAGE} 页\")</code>。<code>right()</code> 表示空右栏。",
        "内容：文本或表达式，例如 right(f\"第 {PAGE} 页\")");

    const auto addLine = [&](const char* name, StyleSlot slot, const char* signature,
                             const char* detail, const char* summary) {
        FunctionSpec spec;
        spec.name = QString::fromLatin1(name);
        spec.kind = FunctionKind::LineStyle;
        spec.styleSlot = slot;
        spec.signature = QString::fromUtf8(signature);
        spec.completionDetail = QString::fromUtf8(detail);
        spec.guideSummary = QString::fromUtf8(summary);
        ParameterSpec content;
        content.name = QStringLiteral("内容");
        content.description = QStringLiteral("内容：表达式或文本；含插值时请用 f-string");
        content.type = ParameterType::Content;
        spec.parameters.append(std::move(content));
        ParameterSpec width;
        width.name = QStringLiteral("粗细");
        width.description = QStringLiteral("粗细：单位 pt，范围 0.25～12，默认 0.5");
        width.type = ParameterType::Number;
        width.optional = true;
        spec.parameters.append(std::move(width));
        ParameterSpec color;
        color.name = QStringLiteral("颜色");
        color.description = QStringLiteral("颜色：带引号的颜色，如 \"#7a8a82\" 或 \"gray\"，默认 #000000");
        color.type = ParameterType::Color;
        color.optional = true;
        spec.parameters.append(std::move(color));
        spec.insertText = spec.name + QStringLiteral("()");
        spec.cursorOffset = int(spec.name.size()) + 1;
        result.append(std::move(spec));
    };
    addLine("line_above", StyleSlot::Top, "line_above(内容[, 粗细, 颜色])",
        "线条样式 · 内容上方划线",
        "在整行内容上方画一条横线。粗细单位 pt，范围 0.25～12，默认 0.5；颜色默认 <code>#000000</code>，如 <code>\"#7a8a82\"</code>。<br>例：<code>line_above(f\"第 {PAGE} 页\")</code>");
    addLine("line_below", StyleSlot::Bottom, "line_below(内容[, 粗细, 颜色])",
        "线条样式 · 内容下方划线",
        "在整行内容下方画一条横线，参数同上。<br>例：<code>line_below(left(\"标题\") + right(f\"第 {PAGE} 页\"))</code>");
    return result;
}

QList<ColorSpec> buildColors()
{
    const struct {
        const char* hex;
        const char* name;
    } entries[] = {
        {"#000000", "黑色"},
        {"#333333", "深灰"},
        {"#506962", "墨灰"},
        {"#7a8a82", "灰绿"},
        {"#2e6b59", "绿色"},
        {"#2b5f8a", "蓝色"},
        {"#c0564b", "红色"},
        {"#d08a2e", "橙色"},
        {"#8e6bb0", "紫色"},
    };
    QList<ColorSpec> result;
    for (const auto& entry : entries) {
        result.append(ColorSpec{QString::fromLatin1(entry.hex), QString::fromUtf8(entry.name)});
    }
    return result;
}

}

const QList<VariableSpec>& variables()
{
    static const QList<VariableSpec> specs = buildVariables();
    return specs;
}

const QList<FunctionSpec>& functions()
{
    static const QList<FunctionSpec> specs = buildFunctions();
    return specs;
}

const QList<ColorSpec>& colors()
{
    static const QList<ColorSpec> specs = buildColors();
    return specs;
}

const VariableSpec* variable(QStringView name)
{
    for (const auto& spec : variables()) {
        if (spec.name == name) return &spec;
    }
    return nullptr;
}

const FunctionSpec* function(QStringView name)
{
    for (const auto& spec : functions()) {
        if (spec.name == name) return &spec;
    }
    return nullptr;
}

QStringList documentedVariableNames()
{
    QStringList result;
    for (const auto& spec : variables()) {
        if (!spec.legacy) result.append(spec.name);
    }
    return result;
}

QStringList variableNames()
{
    QStringList result;
    for (const auto& spec : variables()) result.append(spec.name);
    return result;
}

QStringList functionNames()
{
    QStringList result;
    for (const auto& spec : functions()) result.append(spec.name);
    return result;
}

}
