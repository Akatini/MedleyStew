#pragma once

#include <QColor>
#include <QTextCharFormat>

#include <optional>

struct InlineOverride {
    enum class Vertical {
        Inherit,
        Normal,
        Superscript,
        Subscript,
    };

    std::optional<bool> bold;
    std::optional<bool> italic;
    std::optional<bool> underline;
    std::optional<bool> strike;
    Vertical vertical = Vertical::Inherit;
    QColor color;
    QColor background;

    bool hasAny() const;
    bool operator==(const InlineOverride&) const = default;
};

enum class InlineProperty {
    Bold,
    Italic,
    Underline,
    Strike,
    Superscript,
    Subscript,
};

struct InlineFormatState {
    enum class Toggle {
        Off,
        On,
        Mixed,
    };
    enum class Vertical {
        Normal,
        Superscript,
        Subscript,
        Mixed,
    };

    bool hasSelection = false;
    bool hasOverride = false;
    Toggle bold = Toggle::Off;
    Toggle italic = Toggle::Off;
    Toggle underline = Toggle::Off;
    Toggle strike = Toggle::Off;
    Vertical vertical = Vertical::Normal;
    QColor color;
    QColor background;
};

namespace InlineFormat {

InlineOverride read(const QTextCharFormat& format);
QTextCharFormat apply(const QTextCharFormat& base, const InlineOverride& overrides);
void clearProperties(QTextCharFormat& format);

}
