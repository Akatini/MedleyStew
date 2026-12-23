#include "inline_format.h"

#include <QBrush>
#include <QFont>

#include <functional>

namespace {

constexpr int InlineBold = QTextFormat::UserProperty + 7;
constexpr int InlineItalic = QTextFormat::UserProperty + 8;
constexpr int InlineUnderline = QTextFormat::UserProperty + 35;
constexpr int InlineStrike = QTextFormat::UserProperty + 36;
constexpr int InlineVertical = QTextFormat::UserProperty + 37;
constexpr int InlineColor = QTextFormat::UserProperty + 38;
constexpr int InlineBackground = QTextFormat::UserProperty + 39;

void setBooleanOverride(QTextCharFormat& format, int property, const std::optional<bool>& value,
                        const std::function<void(bool)>& effect)
{
    if (!value) {
        return;
    }
    format.setProperty(property, *value);
    effect(*value);
}

}

bool InlineOverride::hasAny() const
{
    return bold.has_value() || italic.has_value() || underline.has_value() || strike.has_value()
        || vertical != Vertical::Inherit || color.isValid() || background.isValid();
}

namespace InlineFormat {

void clearProperties(QTextCharFormat& format)
{
    for (const int property : {InlineBold, InlineItalic, InlineUnderline, InlineStrike,
                               InlineVertical, InlineColor, InlineBackground}) {
        format.clearProperty(property);
    }
}

InlineOverride read(const QTextCharFormat& format)
{
    InlineOverride overrides;
    if (format.hasProperty(InlineBold)) {
        overrides.bold = format.boolProperty(InlineBold);
    }
    if (format.hasProperty(InlineItalic)) {
        overrides.italic = format.boolProperty(InlineItalic);
    }
    if (format.hasProperty(InlineUnderline)) {
        overrides.underline = format.boolProperty(InlineUnderline);
    }
    if (format.hasProperty(InlineStrike)) {
        overrides.strike = format.boolProperty(InlineStrike);
    }
    if (format.hasProperty(InlineVertical)) {
        switch (format.intProperty(InlineVertical)) {
        case 0: overrides.vertical = InlineOverride::Vertical::Normal; break;
        case 1: overrides.vertical = InlineOverride::Vertical::Superscript; break;
        case 2: overrides.vertical = InlineOverride::Vertical::Subscript; break;
        default: break;
        }
    }
    if (format.hasProperty(InlineColor)) {
        const QColor color = format.property(InlineColor).value<QColor>();
        if (color.isValid()) {
            overrides.color = color;
        }
    }
    if (format.hasProperty(InlineBackground)) {
        const QColor background = format.property(InlineBackground).value<QColor>();
        if (background.isValid()) {
            overrides.background = background;
        }
    }
    return overrides;
}

QTextCharFormat apply(const QTextCharFormat& base, const InlineOverride& overrides)
{
    QTextCharFormat result = base;
    clearProperties(result);
    setBooleanOverride(result, InlineBold, overrides.bold, [&](bool enabled) {
        result.setFontWeight(enabled ? QFont::Bold : QFont::Normal);
    });
    setBooleanOverride(result, InlineItalic, overrides.italic, [&](bool enabled) {
        result.setFontItalic(enabled);
    });
    setBooleanOverride(result, InlineUnderline, overrides.underline, [&](bool enabled) {
        result.setFontUnderline(enabled);
    });
    setBooleanOverride(result, InlineStrike, overrides.strike, [&](bool enabled) {
        result.setFontStrikeOut(enabled);
    });
    if (overrides.vertical != InlineOverride::Vertical::Inherit) {
        int value = 0;
        QTextCharFormat::VerticalAlignment alignment = QTextCharFormat::AlignNormal;
        if (overrides.vertical == InlineOverride::Vertical::Superscript) {
            value = 1;
            alignment = QTextCharFormat::AlignSuperScript;
        } else if (overrides.vertical == InlineOverride::Vertical::Subscript) {
            value = 2;
            alignment = QTextCharFormat::AlignSubScript;
        }
        result.setProperty(InlineVertical, value);
        result.setVerticalAlignment(alignment);
    }
    if (overrides.color.isValid()) {
        result.setProperty(InlineColor, overrides.color);
        result.setForeground(overrides.color);
    }
    if (overrides.background.isValid()) {
        result.setProperty(InlineBackground, overrides.background);
        result.setBackground(QBrush(overrides.background));
    }
    return result;
}

}
