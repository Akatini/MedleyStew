#pragma once

#include <QColor>
#include <QMap>
#include <QPainter>
#include <QPoint>
#include <QTextBlock>
#include <QTextEdit>

class ParagraphHoverHighlight final
{
public:
    explicit ParagraphHoverHighlight(QTextEdit& editor);

    void setEnabled(bool enabled);
    void setColors(QMap<int, QColor> colors);
    void updatePosition(const QPoint& position);
    void paint(QPainter& painter) const;
    void clear();

    int styleId() const;
    QColor color() const;

private:
    void showParagraph(const QTextBlock& block, int styleId, const QColor& color);

    QTextEdit& editor_;
    QMap<int, QColor> colors_;
    QTextBlock block_;
    QPoint lastPosition_;
    int styleId_ = -1;
    QColor color_;
    bool enabled_ = false;
    bool hasPosition_ = false;
};
