#include "paged_editor.h"

#include "document/note_styles.h"

#include <QAbstractTextDocumentLayout>
#include <QFontMetricsF>
#include <QGraphicsProxyWidget>
#include <QGraphicsScene>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>

namespace {

constexpr qreal PixelsPerPoint = 4.0 / 3.0;
constexpr int PaperGap = 34;
constexpr int HalfGap = PaperGap / 2;
const QColor PaperSurround("#e4ebe6");
const QColor PaperEdge("#cdd9d1");

}

PagedEditor::PagedEditor()
{
    const auto templatePage = NoteStyles::pageLayout();
    paperWidth_ = qRound(templatePage.width * PixelsPerPoint);
    paperHeight_ = qRound(templatePage.height * PixelsPerPoint);
    margin_ = templatePage.margin * PixelsPerPoint;
    firstBaseline_ = templatePage.firstBaseline * PixelsPerPoint;
    setFrameShape(QFrame::NoFrame);
    // Reserve the scrollbar gutter so its appearance cannot reflow the paper.
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setLineWrapMode(QTextEdit::FixedPixelWidth);
    setLineWrapColumnOrWidth(paperWidth_);
    document()->setUseDesignMetrics(true);
    setStyleSheet(QStringLiteral(R"css(
        QTextEdit {
            background: #fffefa; color: #202a27;
            selection-background-color: #d8eae0; selection-color: #17352b;
        }
        QScrollBar:vertical { background: #e4ebe6; width: 12px; }
        QScrollBar::handle:vertical { background: #c1cec6; border-radius: 3px; min-height: 28px; }
        QScrollBar::handle:vertical:disabled { background: transparent; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
    )css"));
    connect(verticalScrollBar(), &QScrollBar::rangeChanged, this, &PagedEditor::extendPageScrollRange);
    connect(document()->documentLayout(), &QAbstractTextDocumentLayout::pageCountChanged,
            this, &PagedEditor::extendPageScrollRange, Qt::QueuedConnection);
    resetPageLayout();
}

int PagedEditor::paperWidth() const
{
    return paperWidth_;
}

int PagedEditor::pageStride() const
{
    return paperHeight_ + PaperGap;
}

int PagedEditor::visiblePage() const
{
    const int y = verticalScrollBar()->value() + viewport()->height() * 2 / 5;
    return qBound(1, y / pageStride() + 1, qMax(1, document()->pageCount()));
}

void PagedEditor::resetPageLayout()
{
    auto* frame = document()->rootFrame();
    auto format = frame->frameFormat();
    const auto body = NoteStyles::previewFormat(NoteStyles::Style::Body, {}).font();
    // Reserve the extra baseline space TeX uses above the first line of a page.
    const qreal bodyAscent = QFontMetricsF(body, viewport()).ascent();
    const qreal bottom = margin_ + HalfGap + qMax(0.0, firstBaseline_ - bodyAscent);
    if (format.leftMargin() != margin_ || format.rightMargin() != margin_
        || format.topMargin() != margin_ + HalfGap || format.bottomMargin() != bottom) {
        format.setLeftMargin(margin_);
        format.setRightMargin(margin_);
        format.setTopMargin(margin_ + HalfGap);
        format.setBottomMargin(bottom);
        frame->setFrameFormat(format);
    }
    applyPageSize();
}

void PagedEditor::applyPageSize()
{
    const QSizeF size(paperWidth_, pageStride());
    if (document()->pageSize() != size) {
        document()->setPageSize(size);
    }
}

void PagedEditor::extendPageScrollRange()
{
    // The text layout can end at the last paragraph. Keep the blank paper below it scrollable.
    const auto end = qMax(1, document()->pageCount()) * pageStride();
    auto* scroll = verticalScrollBar();
    const int maximum = qMax(0, end - viewport()->height());
    scroll->setMaximum(maximum);
    scroll->setEnabled(maximum > 0);
}

void PagedEditor::resizeEvent(QResizeEvent* event)
{
    QTextEdit::resizeEvent(event);
    applyPageSize();
    extendPageScrollRange();
}

void PagedEditor::paintEvent(QPaintEvent* event)
{
    QTextEdit::paintEvent(event);
    QPainter painter(viewport());
    const int offset = verticalScrollBar()->value();
    const int stride = pageStride();
    const int count = qMax(1, document()->pageCount());
    const int first = offset / stride;
    const int last = qMin(count - 1, (offset + viewport()->height()) / stride);
    for (int page = first; page <= last; ++page) {
        const int y = page * stride - offset;
        painter.fillRect(0, y, viewport()->width(), HalfGap, PaperSurround);
        painter.fillRect(0, y + HalfGap + paperHeight_, viewport()->width(), HalfGap, PaperSurround);
        painter.setPen(PaperEdge);
        painter.drawRect(0, y + HalfGap, viewport()->width() - 1, paperHeight_ - 1);
    }
    const int end = count * stride - offset;
    if (end < viewport()->height()) {
        painter.fillRect(0, end, viewport()->width(), viewport()->height() - end, PaperSurround);
    }
}

void PagedEditor::keyPressEvent(QKeyEvent* event)
{
    auto cursor = textCursor();
    const bool pageBreak = NoteStyles::hasPageBreak(cursor.block());
    if (event->modifiers() == Qt::NoModifier && !cursor.hasSelection()) {
        if (event->key() == Qt::Key_Backspace && cursor.atBlockStart() && pageBreak) {
            NoteStyles::setPageBreak(cursor, false);
            return;
        }
        if (event->key() == Qt::Key_Delete && cursor.atBlockEnd()
            && NoteStyles::hasPageBreak(cursor.block().next())) {
            NoteStyles::setPageBreak(QTextCursor(cursor.block().next()), false);
            return;
        }
    }

    const auto style = NoteStyles::styleOf(cursor.block());
    const bool enter = (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
                       && !event->modifiers().testFlag(Qt::ShiftModifier);
    const bool bodyOnEnter = style != NoteStyles::Style::Body && style != NoteStyles::Style::Checklist;
    if (!enter || (!pageBreak && !bodyOnEnter)) {
        QTextEdit::keyPressEvent(event);
        return;
    }

    const int previousBlock = cursor.blockNumber();
    cursor.beginEditBlock();
    QTextEdit::keyPressEvent(event);
    auto next = textCursor();
    if (next.blockNumber() != previousBlock && next.atBlockStart()) {
        NoteStyles::setPageBreak(next, false);
        if (bodyOnEnter) {
            NoteStyles::applyStyle(next, NoteStyles::Style::Body);
        }
        setTextCursor(next);
    }
    cursor.endEditBlock();
}

void PagedEditor::insertFromMimeData(const QMimeData* source)
{
    if (!source->hasText()) {
        QTextEdit::insertFromMimeData(source);
        return;
    }

    auto cursor = textCursor();
    const auto first = document()->findBlock(cursor.selectionStart());
    cursor.beginEditBlock();
    // A plain-text fragment can reset the inherited paragraph format after the first line.
    cursor.insertText(source->text());
    const auto last = cursor.block();
    for (auto block = first.next(); block.isValid() && block.position() <= last.position(); block = block.next()) {
        NoteStyles::setPageBreak(QTextCursor(block), false);
    }
    cursor.endEditBlock();
    setTextCursor(cursor);
}

PaperView::PaperView(PagedEditor* editor, QWidget* parent)
    : QGraphicsView(parent), editor_(editor), proxy_(new QGraphicsProxyWidget)
{
    setScene(new QGraphicsScene(this));
    scene()->addItem(proxy_);
    proxy_->setWidget(editor_);
    setFrameShape(QFrame::NoFrame);
    setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setBackgroundBrush(PaperSurround);
    setTransformationAnchor(QGraphicsView::NoAnchor);
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, &PaperView::reportViewport);
    connect(editor_->verticalScrollBar(), &QScrollBar::valueChanged, this, &PaperView::reportViewport);
    viewport()->installEventFilter(this);
    horizontalScrollBar()->installEventFilter(this);
    editor_->viewport()->installEventFilter(this);
    editor_->verticalScrollBar()->installEventFilter(this);
}

bool PaperView::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Wheel) {
        const auto motion = wheelInput_.motion(*static_cast<QWheelEvent*>(event));
        if (motion.kind == ViewZoom::WheelMotion::Kind::Zoom) {
            changeZoom(motion.amount);
            return true;
        }
        if (motion.kind == ViewZoom::WheelMotion::Kind::Pan) {
            panHorizontally(motion.amount);
            return true;
        }
    }
    return QGraphicsView::eventFilter(watched, event);
}

void PaperView::panHorizontally(int pixels)
{
    auto* scroll = horizontalScrollBar();
    scroll->setValue(scroll->value() + pixels);
}

void PaperView::resizeEvent(QResizeEvent* event)
{
    QGraphicsView::resizeEvent(event);
    fitPaper();
}

void PaperView::changeZoom(int steps)
{
    const int next = ViewZoom::boundedSteps(zoomSteps_ + steps);
    if (next != zoomSteps_) {
        zoomSteps_ = next;
        fitPaper(true);
    }
}

void PaperView::fitPaper(bool keepPosition)
{
    if (fitting_) {
        return;
    }
    fitting_ = true;
    const int width = editor_->paperWidth() + editor_->verticalScrollBar()->sizeHint().width();
    const int height = editor_->pageStride();
    auto* scroll = editor_->verticalScrollBar();
    const int start = scroll->value();
    const qreal anchorY = start + editor_->viewport()->height() * 0.4;
    const qreal anchorX = mapToScene(viewport()->rect().center()).x();
    const auto available = maximumViewportSize();
    fitScale_ = qBound(0.1, qMin((available.width() - 32.0) / width,
                                qreal(available.height()) / height), 1.0);
    const qreal scale = fitScale_ * ViewZoom::factor(zoomSteps_);
    setTransform(QTransform::fromScale(scale, scale));
    // A zoomed page still uses the same text layout. Resize only the visible slice of it.
    const int visibleHeight = zoomSteps_ == 0 ? height : qMax(1, qFloor(viewport()->height() / scale));
    editor_->resize(width, visibleHeight);
    setSceneRect(proxy_->boundingRect());
    if (keepPosition) {
        horizontalScrollBar()->setValue(qRound(anchorX * scale - viewport()->width() / 2.0));
        scroll->setValue(qRound(anchorY - visibleHeight * 0.4));
    } else {
        scroll->setValue(start);
    }
    fitting_ = false;
    reportViewport();
}

void PaperView::reportViewport()
{
    if (!fitting_) {
        const QPoint offset(qMax(0, mapToScene(QPoint(0, 0)).toPoint().x()), editor_->verticalScrollBar()->value());
        emit paperViewportChanged(fitScale_, transform().m11(), offset, editor_->viewport()->height(), zoomSteps_);
    }
}
