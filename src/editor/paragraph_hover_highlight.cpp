#include "paragraph_hover_highlight.h"

#include "document/note_styles.h"

#include <QTextBlock>
#include <QTextCursor>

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

    auto start = QTextCursor(block);
    auto end = start;
    end.movePosition(QTextCursor::EndOfBlock);
    const int top = editor_.cursorRect(start).top() - 2;
    const int bottom = qMax(editor_.cursorRect(start).bottom(), editor_.cursorRect(end).bottom()) + 2;
    if (position.y() < top || position.y() > bottom) {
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
    if (styleId_ < 0) return;
    styleId_ = -1;
    color_ = {};
    editor_.setExtraSelections({});
}

int ParagraphHoverHighlight::styleId() const
{
    return styleId_;
}

QColor ParagraphHoverHighlight::color() const
{
    return color_;
}

void ParagraphHoverHighlight::showParagraph(const QTextBlock& block, int styleId, const QColor& color)
{
    if (styleId_ == styleId && color_ == color) return;
    QTextEdit::ExtraSelection selection;
    selection.cursor = QTextCursor(block);
    selection.cursor.select(QTextCursor::BlockUnderCursor);
    selection.format.setBackground(color);
    selection.format.setProperty(QTextFormat::FullWidthSelection, true);
    editor_.setExtraSelections({selection});
    styleId_ = styleId;
    color_ = color;
}
