#pragma once

#include <QtTypes>

namespace NoteStyles {

enum class LengthUnit { Points, Lines, Characters, Centimeters };
enum class LineRule { Multiple, AtLeast, Exact };
enum class IndentKind { None, FirstLine, Hanging };

struct ParagraphLength {
    qreal value = 0;
    LengthUnit unit = LengthUnit::Points;
    qreal points(qreal singleLine, qreal characterWidth) const;
    bool operator==(const ParagraphLength&) const = default;
};

struct LineSpacing {
    LineRule rule = LineRule::Exact;
    qreal value = 17;
    qreal baseline(qreal singleLine) const;
    bool operator==(const LineSpacing&) const = default;
};

struct ParagraphLayout {
    LineSpacing line;
    IndentKind indentKind = IndentKind::FirstLine;
    ParagraphLength indent{22};
    ParagraphLength left;
    ParagraphLength right;
    ParagraphLength before;
    ParagraphLength after{5};

    bool isValid() const;
    bool usesLegacyFormat() const;
    bool operator==(const ParagraphLayout&) const = default;
};

}
