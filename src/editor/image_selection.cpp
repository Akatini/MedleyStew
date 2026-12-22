#include "image_selection.h"

#include "document/document_image.h"
#include "document/image_styles.h"
#include "document/note_styles.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextEdit>
#include <QTextFrame>
#include <QTextLayout>
#include <QUrl>

#include <algorithm>
#include <tuple>

namespace {

constexpr qreal Side = 9;

bool hasIndependentLayout(const QTextBlock& block)
{
    const auto image = DocumentImage::standalone(block);
    return image && (image->independent || block.blockFormat().boolProperty(DocumentImage::LegacyLayout));
}

Qt::CursorShape cursorForHandle(Qt::Edges handle)
{
    if (handle == (Qt::TopEdge | Qt::LeftEdge) || handle == (Qt::BottomEdge | Qt::RightEdge)) {
        return Qt::SizeFDiagCursor;
    }
    if (handle == (Qt::TopEdge | Qt::RightEdge) || handle == (Qt::BottomEdge | Qt::LeftEdge)) {
        return Qt::SizeBDiagCursor;
    }
    return handle & (Qt::LeftEdge | Qt::RightEdge) ? Qt::SizeHorCursor : Qt::SizeVerCursor;
}

}

ImageSelection::ImageSelection(QTextEdit& editor) : editor_(editor)
{
    scrollTimer_.setInterval(35);
    QObject::connect(&scrollTimer_, &QTimer::timeout, &editor_, [this] { scrollWhileDragging(); });
}

QRectF ImageSelection::bounds(const QTextCursor& image) const
{
    const auto format = DocumentImage::selectedFormat(image);
    if (format.name().isEmpty()) {
        return {};
    }
    if (auto* frame = qobject_cast<QTextFrame*>(editor_.document()->objectForFormat(format));
        frame && frame->frameFormat().position() != QTextFrameFormat::InFlow) {
        const auto box = editor_.document()->documentLayout()->frameBoundingRect(frame);
        return box.translated(-editor_.horizontalScrollBar()->value(), -editor_.verticalScrollBar()->value());
    }
    auto start = image;
    start.setPosition(image.selectionStart());
    const auto block = start.block();
    const int relative = start.position() - block.position();
    const auto caret = editor_.cursorRect(start);
    const auto line = block.layout()->lineForTextPosition(relative);
    if (!line.isValid()) {
        return {};
    }
    const qreal left = caret.left() + qMin(0.0, line.cursorToX(relative + 1) - line.cursorToX(relative));
    return {left, caret.top() + line.ascent() - format.height(), format.width(), format.height()};
}

QTextCursor ImageSelection::imageAt(const QPointF& point) const
{
    const int position = editor_.cursorForPosition(point.toPoint()).position();
    for (int offset : {position, position - 1}) {
        if (offset >= 0) {
            const auto selection = DocumentImage::selectAt(editor_.document(), offset);
            if (bounds(selection).contains(point)) {
                return selection;
            }
        }
    }
    for (auto* frame : editor_.document()->rootFrame()->childFrames()) {
        if (frame->frameFormat().position() == QTextFrameFormat::InFlow) continue;
        const int start = frame->firstPosition() - 1;
        if (start >= 0 && start < editor_.document()->characterCount() - 1) {
            const auto selection = DocumentImage::selectAt(editor_.document(), start);
            if (bounds(selection).contains(point)) return selection;
        }
    }
    return {};
}

Qt::Edges ImageSelection::handleAt(const QRectF& rect, const QPointF& point) const
{
    if (rect.isEmpty() || !rect.adjusted(-Side, -Side, Side, Side).contains(point)) {
        return {};
    }
    Qt::Edges edges;
    if (qAbs(point.x() - rect.left()) <= Side) edges |= Qt::LeftEdge;
    else if (qAbs(point.x() - rect.right()) <= Side) edges |= Qt::RightEdge;
    if (qAbs(point.y() - rect.top()) <= Side) edges |= Qt::TopEdge;
    else if (qAbs(point.y() - rect.bottom()) <= Side) edges |= Qt::BottomEdge;
    return edges;
}

bool ImageSelection::mouseEvent(QMouseEvent& event)
{
    pointer_ = event.position();
    if ((event.type() == QEvent::MouseButtonPress || event.type() == QEvent::MouseButtonDblClick)
        && event.button() == Qt::LeftButton && event.modifiers() == Qt::NoModifier) {
        auto selection = editor_.textCursor();
        auto rect = bounds(selection);
        handle_ = handleAt(rect, pointer_);
        if (!handle_) {
            selection = imageAt(pointer_);
            rect = bounds(selection);
        }
        if (!selection.isNull() && !rect.isEmpty()) {
            image_ = selection;
            startBounds_ = rect;
            start_ = pointer_;
            editor_.setFocus(Qt::MouseFocusReason);
            editor_.setTextCursor(selection);
            editor_.viewport()->update();
            event.accept();
            return true;
        }
    }
    if (event.type() == QEvent::MouseMove) {
        if (!image_.isNull() && event.buttons().testFlag(Qt::LeftButton)) {
            dragging_ |= (pointer_ - start_).manhattanLength() >= QApplication::startDragDistance();
            if (dragging_ && !handle_ && !scrollTimer_.isActive()) {
                scrollTimer_.start();
            }
            editor_.viewport()->setCursor(handle_ ? cursorForHandle(handle_) : Qt::ClosedHandCursor);
            editor_.viewport()->update();
            event.accept();
            return true;
        }
        const auto hover = handleAt(bounds(editor_.textCursor()), pointer_);
        if (hover || !imageAt(pointer_).isNull()) {
            editor_.viewport()->setCursor(hover ? cursorForHandle(hover) : Qt::OpenHandCursor);
            event.accept();
            return true;
        }
        editor_.viewport()->setCursor(Qt::IBeamCursor);
    }
    if (event.type() == QEvent::MouseButtonRelease && event.button() == Qt::LeftButton && !image_.isNull()) {
        if (dragging_) {
            if (handle_) resize();
            else if (hasIndependentLayout(image_.block())) move(insertionBoundary());
            else moveInline(editor_.cursorForPosition(pointer_.toPoint()));
        }
        cancel();
        event.accept();
        return true;
    }
    return false;
}

bool ImageSelection::cancel()
{
    const bool active = !image_.isNull();
    image_ = {};
    dragging_ = false;
    scrollTimer_.stop();
    editor_.viewport()->update();
    return active;
}

ImageSelection::Boundary ImageSelection::insertionBoundary() const
{
    const auto block = editor_.cursorForPosition(pointer_.toPoint()).block();
    const auto layout = editor_.document()->documentLayout()->blockBoundingRect(block);
    return {block, pointer_.y() + editor_.verticalScrollBar()->value() >= layout.center().y()};
}

qreal ImageSelection::resizeFactor() const
{
    const auto delta = pointer_ - start_;
    const qreal x = handle_.testFlag(Qt::LeftEdge) ? -startBounds_.width()
        : handle_.testFlag(Qt::RightEdge) ? startBounds_.width() : 0;
    const qreal y = handle_.testFlag(Qt::TopEdge) ? -startBounds_.height()
        : handle_.testFlag(Qt::BottomEdge) ? startBounds_.height() : 0;
    const qreal factor = 1 + (x * delta.x() + y * delta.y()) / (x * x + y * y);
    const auto limit = DocumentImage::displayLimit(image_.blockFormat());
    const qreal maximum = qMin(limit.width() / startBounds_.width(), limit.height() / startBounds_.height());
    return qBound(qMin(maximum, 8 / qMax(startBounds_.width(), startBounds_.height())), factor, maximum);
}

void ImageSelection::resize()
{
    const auto format = DocumentImage::selectedFormat(image_);
    auto image = DocumentImage::fromFormat(format);
    if (!image) {
        return;
    }
    const auto preview = image->preview(*editor_.document());
    if (preview.isNull()) {
        return;
    }
    const qreal factor = resizeFactor();
    const qreal gap = image->independent ? 0.0 : 2 * image->spacing * 4.0 / 3.0;
    image->extent = {qMax(1, qRound((startBounds_.width() * factor - gap) * DocumentImage::EmuPerPixel)),
        qMax(1, qRound(startBounds_.height() * factor * DocumentImage::EmuPerPixel))};
    image->width = 60;
    auto updated = image->format(preview, image_.blockFormat(), editor_.document());
    ImageStyles::carryBinding(format, updated, ImageStyles::Width);
    DocumentImage::replace(image_, updated);
    editor_.setTextCursor(image_);
}

void ImageSelection::move(const Boundary& destination)
{
    if (!destination.block.isValid() || !editor_.viewport()->rect().contains(pointer_.toPoint())) {
        return;
    }
    auto format = DocumentImage::selectedFormat(image_);
    const auto source = editor_.document()->findBlock(image_.selectionStart());
    const auto first = destination.after ? destination.block.next() : destination.block;
    const bool standalone = DocumentImage::standalone(source).has_value();
    if (format.name().isEmpty() || first == source || (standalone && first == source.next())) {
        return;
    }

    auto target = QTextCursor(editor_.document());
    const bool insertBefore = first.isValid();
    if (insertBefore) target.setPosition(first.position());
    else target.movePosition(QTextCursor::End);
    const auto sourceFormat = standalone ? source.blockFormat() : QTextBlockFormat{};
    const auto sourceText = QTextCursor(source).blockCharFormat();
    const auto style = NoteStyles::styleOf(source);
    const auto styleId = NoteStyles::styleIdOf(source);

    image_.beginEditBlock();
    if (standalone && source.next().isValid()) {
        const auto next = QTextCursor(source.next());
        const auto nextFormat = next.blockFormat();
        const auto nextText = next.blockCharFormat();
        image_.setPosition(source.position());
        image_.setPosition(source.next().position(), QTextCursor::KeepAnchor);
        image_.removeSelectedText();
        image_.setBlockFormat(nextFormat);
        image_.setBlockCharFormat(nextText);
    } else if (standalone && source.previous().isValid()) {
        image_.setPosition(source.position() - 1);
        image_.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
        image_.removeSelectedText();
    } else {
        image_.removeSelectedText();
    }

    if (insertBefore) {
        target.setPosition(target.block().position());
        target.insertBlock(target.blockFormat(), target.blockCharFormat());
        target.movePosition(QTextCursor::PreviousBlock);
        target.setBlockFormat(sourceFormat);
        target.setBlockCharFormat(sourceText);
    } else {
        target.movePosition(QTextCursor::End);
        target.insertBlock(sourceFormat, sourceText);
    }
    const int position = target.position();
    ImageStyles::clearLayoutTransition(format);
    target.insertImage(format);
    if (!standalone) {
        NoteStyles::applyStyle(QTextCursor(target.block()), style, {}, styleId);
    }
    image_.endEditBlock();
    editor_.setTextCursor(DocumentImage::selectAt(editor_.document(), position));
}

void ImageSelection::moveInline(QTextCursor target)
{
    if (!editor_.viewport()->rect().contains(pointer_.toPoint()) || target.isNull()
        || hasIndependentLayout(target.block())) {
        return;
    }
    const auto format = DocumentImage::selectedFormat(image_);
    const auto image = DocumentImage::fromFormat(format);
    if (!image) {
        return;
    }
    if (image->wrapped) {
        const auto block = target.block();
        if (block.textList() || block.text().trimmed().isEmpty()
            || std::ranges::any_of(NoteStyles::runsOf(block), [](const NoteStyles::Run& run) {
                return run.image && run.image->wrapped;
            })) return;
        target.movePosition(QTextCursor::StartOfBlock);
    }
    if (target.position() >= image_.selectionStart() && target.position() <= image_.selectionEnd()) {
        return;
    }
    image_.beginEditBlock();
    image_.removeSelectedText();
    NoteStyles::updateImageLineHeight(image_.block());
    const int position = target.position();
    const auto preview = image->preview(*editor_.document());
    auto adjusted = preview.isNull() ? format : image->format(preview, target.blockFormat(), editor_.document());
    ImageStyles::carryBinding(format, adjusted);
    ImageStyles::clearLayoutTransition(adjusted);
    DocumentImage::insertFormat(target, adjusted);
    NoteStyles::updateImageLineHeight(target.block());
    image_.endEditBlock();
    editor_.setTextCursor(DocumentImage::selectAt(editor_.document(), position));
}

void ImageSelection::scrollWhileDragging()
{
    constexpr int edge = 26;
    const auto area = editor_.viewport()->rect();
    if (pointer_.x() < area.left() || pointer_.x() > area.right()) {
        return;
    }
    auto* scroll = editor_.verticalScrollBar();
    if (pointer_.y() < edge) scroll->setValue(scroll->value() - edge);
    else if (pointer_.y() > area.bottom() - edge) scroll->setValue(scroll->value() + edge);
    editor_.viewport()->update();
}

void ImageSelection::paint(QPainter& painter) const
{
    const auto selection = editor_.textCursor();
    const auto rect = bounds(selection);
    if (rect.isEmpty()) {
        return;
    }
    const QColor accent("#255c4d");
    const auto format = DocumentImage::selectedFormat(selection);
    const auto image = editor_.document()->resource(QTextDocument::ImageResource, QUrl(format.name())).value<QImage>();
    if (!image.isNull()) {
        painter.fillRect(rect, editor_.viewport()->palette().brush(QPalette::Base));
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(rect, image);
    }
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(accent, 1, Qt::DashLine));
    painter.drawRect(rect);
    painter.setPen(QPen(accent, 2, Qt::SolidLine, Qt::SquareCap));
    for (const auto& [corner, x, y] : {std::tuple{rect.topLeft(), 1, 1}, std::tuple{rect.topRight(), -1, 1},
            std::tuple{rect.bottomLeft(), 1, -1}, std::tuple{rect.bottomRight(), -1, -1}}) {
        painter.drawLine(corner, corner + QPointF(Side * x, 0));
        painter.drawLine(corner, corner + QPointF(0, Side * y));
    }
    if (dragging_ && handle_) {
        auto preview = startBounds_;
        const auto size = preview.size() * resizeFactor();
        if (handle_.testFlag(Qt::LeftEdge)) preview.setLeft(preview.right() - size.width());
        else preview.setWidth(size.width());
        if (handle_.testFlag(Qt::TopEdge)) preview.setTop(preview.bottom() - size.height());
        else preview.setHeight(size.height());
        painter.setPen(QPen(accent, 1, Qt::DashLine));
        painter.drawRect(preview);
    } else if (dragging_ && hasIndependentLayout(image_.block())) {
        const auto drop = insertionBoundary();
        const auto block = editor_.document()->documentLayout()->blockBoundingRect(drop.block);
        const qreal y = (drop.after ? block.bottom() : block.top()) - editor_.verticalScrollBar()->value();
        const auto margins = NoteStyles::pageLayout().margin * 4 / 3;
        painter.drawLine(QPointF(margins, y), QPointF(editor_.viewport()->width() - margins, y));
    } else if (dragging_) {
        auto target = editor_.cursorForPosition(pointer_.toPoint());
        if (const auto image = DocumentImage::fromFormat(format); image && image->wrapped) {
            target.movePosition(QTextCursor::StartOfBlock);
        }
        const auto caret = editor_.cursorRect(target);
        painter.drawLine(caret.topLeft(), caret.bottomLeft());
    }
}
