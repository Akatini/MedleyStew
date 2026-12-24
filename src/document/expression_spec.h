#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

namespace ExpressionSpec {

enum class VariableId {
    Page,
    Pages,
    Index,
    Section,
    SectionIndex,
    Sections,
    SectionPageIndex,
    SectionPages,
    LegacyPageText,
};

enum class VariableType {
    Int,
    String,
    Bool,
};

struct VariableSpec {
    VariableId id = VariableId::Page;
    QString name;
    QString completionDetail;
    VariableType type = VariableType::Int;
    QString guideMeaning;
    QString guideExample;
    bool legacy = false;
};

enum class FunctionKind {
    Layout,
    LineStyle,
};

enum class StyleSlot {
    None,
    Top,
    Bottom,
};

enum class ParameterType {
    Content,
    Number,
    Color,
};

struct ParameterSpec {
    QString name;
    QString description;
    ParameterType type = ParameterType::Content;
    bool optional = false;
};

struct FunctionSpec {
    QString name;
    FunctionKind kind = FunctionKind::Layout;
    StyleSlot styleSlot = StyleSlot::None;
    QString signature;
    QString completionDetail;
    QString guideSummary;
    QList<ParameterSpec> parameters;
    QString insertText;
    int cursorOffset = 0;
};

struct ColorSpec {
    QString hex;
    QString name;
};

const QList<VariableSpec>& variables();
const QList<FunctionSpec>& functions();
const QList<ColorSpec>& colors();

const VariableSpec* variable(QStringView name);
const FunctionSpec* function(QStringView name);

QStringList documentedVariableNames();
QStringList variableNames();
QStringList functionNames();

}
