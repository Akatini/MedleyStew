#include "paragraph_layout.h"

#include <QtMinMax>

#include <cmath>

namespace NoteStyles {

qreal ParagraphLength::points(qreal singleLine, qreal characterWidth) const
{
    switch (unit) {
    case LengthUnit::Lines: return value * singleLine;
    case LengthUnit::Characters: return value * characterWidth;
    case LengthUnit::Centimeters: return value * 72.0 / 2.54;
    case LengthUnit::Points: return value;
    }
    return value;
}

qreal LineSpacing::baseline(qreal singleLine) const
{
    switch (rule) {
    case LineRule::Multiple: return singleLine * value;
    case LineRule::AtLeast: return qMax(singleLine, value);
    case LineRule::Exact: return value;
    }
    return value;
}

bool ParagraphLayout::isValid() const
{
    const auto spacing = [](ParagraphLength length) {
        return (length.unit == LengthUnit::Lines && length.value >= 0 && length.value <= 20)
            || (length.unit == LengthUnit::Points && length.value >= 0 && length.value <= 720);
    };
    const auto indentation = [](ParagraphLength length) {
        const auto amount = std::abs(length.value);
        return (length.unit == LengthUnit::Characters && amount <= 100)
            || (length.unit == LengthUnit::Centimeters && amount <= 30)
            || (length.unit == LengthUnit::Points && amount <= 720);
    };
    const bool validLine = (line.rule == LineRule::Multiple && line.value >= 0.06 && line.value <= 20)
        || (line.rule == LineRule::AtLeast && line.value >= 0 && line.value <= 720)
        || (line.rule == LineRule::Exact && line.value >= 1 && line.value <= 720);
    const bool validIndent = indentKind == IndentKind::None || indentKind == IndentKind::FirstLine
        || indentKind == IndentKind::Hanging;
    return validLine && validIndent && spacing(before) && spacing(after)
        && indentation(left) && indentation(right) && indentation(indent) && indent.value >= 0;
}

bool ParagraphLayout::usesLegacyFormat() const
{
    return line.rule == LineRule::Exact && left == ParagraphLength{} && right == ParagraphLength{}
        && (indentKind == IndentKind::FirstLine || (indentKind == IndentKind::None && indent.value == 0))
        && indent.unit == LengthUnit::Points && before.unit == LengthUnit::Points && after.unit == LengthUnit::Points;
}

}
