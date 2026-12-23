#include "paragraph_hover_highlight.h"

#include "document/note_styles.h"

#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>

#include <utility>

ParagraphHoverHighlight::ParagraphHoverHighlight(QTextEdit& editor) : editor_(editor)
{
}

void ParagraphHoverHighlight::setEnabled(bool enabled)
{
    if (enabled_ == enabled) return;
    enabled_ = enabled;
    if (enabled_ && hasPosition_) updatePosition(lastPosition_);
    else clear();
}

void ParagraphHoverHighlight::setColors(QMap<int, QColor> colors)
{
    if (colors_ == colors) return;
    colors_ = std::move(colors);
    if (styleId_ >= 0) updatePosition(lastPosition_);
}

void ParagraphHoverHighlight::updatePosition(const QPoint& position)
{
    lastPosition_ = position;
    hasPosition_ = true;
    if (!enabled_ || !editor_.viewport()->rect().contains(position)) {
        clear();
        return;
    }

    const auto cursor = editor_.cursorForPosition(position);
    const auto block = cursor.block();
    if (!block.isValid()) {
        clear();
        return;
    }

    const auto* layout = block.layout();
    const int relativePosition = qBound(0, cursor.position() - block.position(), block.length() - 1);
    const auto line = layout ? layout->lineForTextPosition(relativePosition) : QTextLine{};
    if (!line.isValid()) {
        clear();
        return;
    }
    const auto caret = editor_.cursorRect(cursor);
    if (qAbs(position.y() - caret.center().y()) > line.height() / 2 + 4) {
        clear();
        return;
    }

    const int id = NoteStyles::styleIdOf(block);
    const QColor color = colors_.value(id);
    if (!color.isValid()) {
        clear();
        return;
    }
    showParagraph(block, id, color);
}

void ParagraphHoverHighlight::clear()
{
    if (styleId_ < 0 && !block_.isValid()) return;
    block_ = {};
    styleId_ = -1;
    color_ = {};
    editor_.viewport()->update();
}

int ParagraphHoverHighlight::styleId() const
{
    return styleId_;
}

QColor ParagraphHoverHighlight::color() const
{
    return color_;
}

void ParagraphHoverHighlight::paint(QPainter& painter) const
{
    if (!block_.isValid() || !block_.layout() || block_.layout()->lineCount() == 0) return;

    const auto* layout = block_.layout();
    const auto firstLine = layout->lineAt(0);
    const auto lastLine = layout->lineAt(layout->lineCount() - 1);
    const auto startCaret = editor_.cursorRect(QTextCursor(block_));
    const qreal documentOffset = startCaret.top() - firstLine.y();
    const qreal top = documentOffset + firstLine.y() - 3;
    const qreal bottom = documentOffset + lastLine.y() + lastLine.height() + 3;
    QRectF bounds(0, top, editor_.viewport()->width(), bottom - top);
    bounds = bounds.intersected(QRectF(editor_.viewport()->rect()));
    if (bounds.isEmpty()) return;

    auto fill = color_;
    fill.setAlpha(76);
    auto edge = color_;
    edge.setAlpha(150);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(edge, 1));
    painter.setBrush(fill);
    painter.drawRoundedRect(bounds.adjusted(1, 0, -1, 0), 4, 4);
    painter.restore();
}

void ParagraphHoverHighlight::showParagraph(const QTextBlock& block, int styleId, const QColor& color)
{
    if (block_ == block && styleId_ == styleId && color_ == color) return;
    block_ = block;
    styleId_ = styleId;
    color_ = color;
    editor_.viewport()->update();
}
