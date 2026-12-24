#include "paged_editor.h"
#include "image_clipboard.h"
#include "table_tool_bar.h"

#include "document/document_break.h"
#include "document/document_image.h"
#include "document/image_styles.h"
#include "document/note_styles.h"
#include "document/page_header_footer.h"
#include "document/table_clipboard.h"
#include "document/table_edit.h"
#include "document/table_styles.h"
#include "formats/word_note.h"

#include <QAbstractTextDocumentLayout>
#include <QBuffer>
#include <QContextMenuEvent>
#include <QCursor>
#include <QFontMetricsF>
#include <QGraphicsProxyWidget>
#include <QGraphicsScene>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QScrollBar>
#include <QShowEvent>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>
#include <QTimer>
#include <QToolTip>

#include <algorithm>

namespace {

constexpr qreal PixelsPerPoint = 4.0 / 3.0;
constexpr int PaperGap = 34;
constexpr int HalfGap = PaperGap / 2;
constexpr int BreakMarkerSize = DocumentBreak::MarkerSize;
constexpr int BreakMarkerGap = 5;
const QColor PaperSurround("#e4ebe6");
const QColor PaperEdge("#cdd9d1");

bool usesEastAsianFont(char32_t character)
{
    switch (QChar::script(character)) {
    case QChar::Script_Han:
    case QChar::Script_Bopomofo:
    case QChar::Script_Hiragana:
    case QChar::Script_Katakana:
    case QChar::Script_Hangul:
        return true;
    default:
        return (character >= 0x3000 && character <= 0x303f)
            || (character >= 0xfe30 && character <= 0xfe4f)
            || (character >= 0xff01 && character <= 0xffef);
    }
}

class PageFontHighlighter final : public QSyntaxHighlighter
{
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    void highlightBlock(const QString& text) override
    {
        const auto block = currentBlock();
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto families = fragment.charFormat().fontFamilies().toStringList();
            if (families.size() < 2 || families[0] == families[1]) {
                continue;
            }

            // Give CJK glyphs their own family without changing the underlying document or undo history.
            QTextCharFormat eastAsian;
            eastAsian.setFontFamilies({families[1]});
            const int end = fragment.position() - block.position() + fragment.length();
            int runStart = -1;
            for (int offset = fragment.position() - block.position(); offset < end;) {
                const QChar first = text.at(offset);
                const bool pair = first.isHighSurrogate() && offset + 1 < end && text.at(offset + 1).isLowSurrogate();
                const char32_t character = pair ? QChar::surrogateToUcs4(first, text.at(offset + 1)) : first.unicode();
                if (usesEastAsianFont(character)) {
                    if (runStart < 0) {
                        runStart = offset;
                    }
                } else if (runStart >= 0) {
                    setFormat(runStart, offset - runStart, eastAsian);
                    runStart = -1;
                }
                offset += pair ? 2 : 1;
            }
            if (runStart >= 0) {
                setFormat(runStart, end - runStart, eastAsian);
            }
        }
    }
};

struct SpacerTableInfo {
    QTextTable* table = nullptr;
    bool beforeTable = false;
    QTextBlock block;
};

SpacerTableInfo spacerTableInfo(const QTextBlock& block)
{
    SpacerTableInfo info;
    if (!block.isValid() || !TableEdit::isLayoutSpacer(block)) return info;
    auto* document = block.document();
    if (!document) return info;
    for (auto* frame : document->rootFrame()->childFrames()) {
        auto* table = qobject_cast<QTextTable*>(frame);
        if (!table) continue;
        if (table->firstPosition() == block.position() + block.length()) {
            info.table = table;
            info.beforeTable = true;
            info.block = block;
            return info;
        }
        if (table->lastPosition() + 1 == block.position()) {
            info.table = table;
            info.beforeTable = false;
            info.block = block;
            return info;
        }
    }
    return info;
}

}

PagedEditor::PagedEditor(const ProjectFiles& imageResources)
    : imageResources_(imageResources), imageSelection_(*this), paragraphHover_(*this)
{
    const auto templatePage = NoteStyles::pageLayout();
    paperWidth_ = qRound(templatePage.width * PixelsPerPoint);
    paperHeight_ = qRound(templatePage.height * PixelsPerPoint);
    margin_ = templatePage.margin * PixelsPerPoint;
    firstBaseline_ = templatePage.firstBaseline * PixelsPerPoint;
    setFrameShape(QFrame::NoFrame);
    viewport()->setMouseTracking(true);
    connect(this, &QTextEdit::selectionChanged, viewport(), qOverload<>(&QWidget::update));
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        updateParagraphHover(viewport()->mapFromGlobal(QCursor::pos()));
    });
    connect(document(), &QTextDocument::contentsChanged, this, [this] {
        if (paragraphHover_.styleId() >= 0) updateParagraphHover(viewport()->mapFromGlobal(QCursor::pos()));
    });
    // Reserve the scrollbar gutter so its appearance cannot reflow the paper.
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setLineWrapMode(QTextEdit::FixedPixelWidth);
    setLineWrapColumnOrWidth(paperWidth_);
    document()->setUseDesignMetrics(true);
    new PageFontHighlighter(document());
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
    connect(this, &QTextEdit::cursorPositionChanged, this, &PagedEditor::revealCursorPage);
    connect(document()->documentLayout(), &QAbstractTextDocumentLayout::pageCountChanged,
            this, &PagedEditor::extendPageScrollRange, Qt::QueuedConnection);
    tableToolBar_ = new TableToolBar(viewport());
    connect(tableToolBar_, &TableToolBar::operationRequested, this, [this](TableOperation operation) {
        const auto target = TableEdit::apply(textCursor(), operation);
        setTextCursor(target);
        ensureCursorVisible();
        setFocus();
        updateTableToolBar();
    });
    connect(tableToolBar_, &TableToolBar::alignmentRequested, this, [this](Qt::Alignment alignment) {
        auto cursor = textCursor();
        TableEdit::setAlignment(cursor, alignment);
        setTextCursor(cursor);
        ensureCursorVisible();
        setFocus();
        updateTableToolBar();
    });
    connect(this, &QTextEdit::cursorPositionChanged, this, &PagedEditor::updateTableToolBar);
    connect(this, &QTextEdit::selectionChanged, this, &PagedEditor::updateTableToolBar);
    connect(this, &QTextEdit::textChanged, this, &PagedEditor::updateTableToolBar);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, &PagedEditor::updateTableToolBar);
    connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
            this, [this](const QSizeF&) { updateTableToolBar(); });
    QTimer::singleShot(0, this, &PagedEditor::updateTableToolBar);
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
    if (pageMode_ == PageMode::SinglePage) {
        return page_ + 1;
    }
    const int y = verticalScrollBar()->value() + viewport()->height() * 2 / 5;
    return qBound(1, y / pageStride() + 1, qMax(1, document()->pageCount()));
}

void PagedEditor::setPageMode(PageMode mode)
{
    if (mode != pageMode_) {
        page_ = visiblePage() - 1;
        pageMode_ = mode;
        extendPageScrollRange();
        if (mode == PageMode::SinglePage) {
            verticalScrollBar()->setValue(verticalScrollBar()->minimum());
        }
    }
}

void PagedEditor::showPage(int page, bool startAtBottom)
{
    if (page < 0 || page >= document()->pageCount()) {
        return;
    }
    page_ = page;
    extendPageScrollRange();
    auto* scroll = verticalScrollBar();
    const int position = page * pageStride();
    scroll->setValue(startAtBottom ? position + qMax(0, pageStride() - viewport()->height()) : position);
}

void PagedEditor::revealCursorPage()
{
    if (pageMode_ != PageMode::SinglePage) {
        return;
    }
    const QRect cursor = cursorRect();
    const int y = cursor.top() + verticalScrollBar()->value();
    const int page = qBound(0, y / pageStride(), qMax(0, document()->pageCount() - 1));
    if (page != page_) {
        showPage(page);
        ensureCursorVisible();
    }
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

QByteArray PagedEditor::renderPdf() const
{
    QBuffer output;
    if (!output.open(QIODevice::WriteOnly)) return {};
    {
        QPdfWriter writer(&output);
        writer.setResolution(96);
        writer.setPageSize(QPageSize(QSizeF(paperWidth_, paperHeight_) / PixelsPerPoint, QPageSize::Point,
            QString(), QPageSize::ExactMatch));
        writer.setPageMargins({});
        QPainter painter(&writer);
        if (!painter.isActive()) return {};
        const auto count = qMax(1, document()->pageCount());
        auto* layout = document()->documentLayout();
        for (int page = 0; page < count; ++page) {
            if (page > 0 && !writer.newPage()) return {};
            const QRectF paper(0, page * pageStride() + HalfGap, paperWidth_, paperHeight_);
            QAbstractTextDocumentLayout::PaintContext context;
            context.clip = paper;
            painter.save();
            painter.translate(-paper.topLeft());
            painter.setClipRect(paper);
            layout->draw(&painter, context);
            PageHeaderFooter::paintHeader(painter, *document(), page, paper, margin_, PixelsPerPoint);
            PageHeaderFooter::paintFooter(painter, *document(), page, paper, margin_, PixelsPerPoint);
            painter.restore();
        }
        if (!painter.end()) return {};
    }
    return output.data();
}

void PagedEditor::extendPageScrollRange()
{
    // The text layout can end at the last paragraph. Keep the blank paper below it scrollable.
    const int count = qMax(1, document()->pageCount());
    page_ = qMin(page_, count - 1);
    const bool single = pageMode_ == PageMode::SinglePage;
    const int start = single ? page_ * pageStride() : 0;
    const int end = (single ? page_ + 1 : count) * pageStride();
    auto* scroll = verticalScrollBar();
    const int maximum = qMax(start, end - viewport()->height());
    scroll->setRange(start, maximum);
    scroll->setEnabled(maximum > start);
}

QTextBlock PagedEditor::firstBlockNear(int documentY) const
{
    const int position = document()->documentLayout()->hitTest(QPointF(margin_, documentY), Qt::FuzzyHit);
    const auto block = document()->findBlock(position);
    if (!block.isValid()) {
        return document()->begin();
    }
    return block.previous().isValid() ? block.previous() : block;
}

QPointF PagedEditor::mousePositionOnPage(const QPointF& position) const
{
    if (!QRectF(viewport()->rect()).contains(position)) {
        return position;
    }
    const int offset = verticalScrollBar()->value();
    const qreal documentY = offset + position.y();
    const int stride = pageStride();
    const int pageTop = int(documentY) / stride * stride;
    const int paperTop = pageTop + HalfGap;
    const int paperBottom = paperTop + paperHeight_;
    if (documentY < paperTop || documentY >= paperBottom) {
        return position;
    }

    auto* layout = document()->documentLayout();
    for (auto block = firstBlockNear(paperTop); block.isValid(); block = block.next()) {
        if (layout->blockBoundingRect(block).top() >= paperBottom) {
            break;
        }
        const auto next = block.next();
        if (!std::ranges::any_of(DocumentBreak::available(), [&next](const DocumentBreak* type) {
            return type->isBefore(next);
        })) {
            continue;
        }

        QTextCursor end(block);
        end.movePosition(QTextCursor::EndOfBlock);
        const QRect caret = cursorRect(end);
        const int caretY = offset + caret.center().y();
        const bool pastEnd = block.textDirection() == Qt::RightToLeft
            ? position.x() <= caret.left() : position.x() >= caret.right();
        if (caretY >= paperTop && caretY < paperBottom
            && (position.y() > caret.bottom() || (position.y() >= caret.top() && pastEnd))) {
            return caret.center();
        }
    }
    return position;
}

QTextCursor PagedEditor::fixLayoutSpacerCursor(const QTextCursor& cursor, const QTextCursor& previous,
    const QPoint* mousePos) const
{
    if (!cursor.document() || cursor.document() != document() || cursor.hasSelection()) return cursor;
    const auto info = spacerTableInfo(cursor.block());
    if (!info.table) return cursor;
    const auto cellCursor = [](QTextTable* table, int row, int column, bool end) {
        row = qBound(0, row, table->rows() - 1);
        column = qBound(0, column, table->columns() - 1);
        auto cell = table->cellAt(row, column);
        if (!cell.isValid()) {
            cell = table->cellAt(row, 0);
        }
        if (!cell.isValid()) return QTextCursor();
        return end ? cell.lastCursorPosition() : cell.firstCursorPosition();
    };
    const auto columnForX = [&](int viewportX) {
        const QRectF frame = document()->documentLayout()->frameBoundingRect(info.table);
        const qreal fraction = qBound(0.0, (qreal(viewportX) - frame.left()) / qMax(1.0, frame.width()), 0.9999);
        const auto constraints = info.table->format().columnWidthConstraints();
        QList<qreal> weights;
        qreal total = 0.0;
        for (int column = 0; column < info.table->columns(); ++column) {
            qreal weight = 1.0;
            if (constraints.size() == info.table->columns()) {
                const auto& constraint = constraints.at(column);
                weight = constraint.type() == QTextLength::VariableLength ? 1.0 : qMax(0.01, constraint.rawValue());
            }
            weights.append(weight);
            total += weight;
        }
        qreal cumulative = 0.0;
        for (int column = 0; column < weights.size(); ++column) {
            cumulative += weights.at(column) / qMax(0.01, total);
            if (fraction < cumulative) return column;
        }
        return info.table->columns() - 1;
    };
    if (mousePos) {
        const int row = info.beforeTable ? 0 : info.table->rows() - 1;
        return cellCursor(info.table, row, columnForX(mousePos->x()), false);
    }
    const bool previousValid = previous.document() && previous.document() == document()
        && previous.block().isValid() && !TableEdit::isLayoutSpacer(previous.block());
    if (previousValid) {
        auto* previousTable = previous.currentTable();
        if (info.beforeTable) {
            if (previousTable == info.table) {
                for (auto block = info.block.previous(); block.isValid(); block = block.previous()) {
                    if (TableEdit::isLayoutSpacer(block)) continue;
                    QTextCursor target(block);
                    target.movePosition(QTextCursor::EndOfBlock);
                    return target;
                }
                return previous;
            }
            return cellCursor(info.table, 0, 0, false);
        }
        if (previousTable == info.table) {
            for (auto block = info.block.next(); block.isValid(); block = block.next()) {
                if (TableEdit::isLayoutSpacer(block)) continue;
                return QTextCursor(block);
            }
            return previous;
        }
        return cellCursor(info.table, info.table->rows() - 1, info.table->columns() - 1, true);
    }
    if (info.beforeTable) {
        return cellCursor(info.table, 0, 0, false);
    }
    return cellCursor(info.table, info.table->rows() - 1, info.table->columns() - 1, true);
}

void PagedEditor::redirectLayoutSpacerCursor(const QTextCursor& previous, const QPoint* mousePos)
{
    if (normalizingSpacer_) return;
    const auto current = textCursor();
    if (!TableEdit::isLayoutSpacer(current.block())) return;
    const auto target = fixLayoutSpacerCursor(current, previous, mousePos);
    if (!target.document() || target.document() != document()) return;
    if (target.position() == current.position() && target.anchor() == current.anchor()) return;
    normalizingSpacer_ = true;
    setTextCursor(target);
    normalizingSpacer_ = false;
}

bool PagedEditor::viewportEvent(QEvent* event)
{
    const auto type = event->type();
    QTextCursor rightPressTarget;
    bool restoreRightPress = false;
    QPoint mousePos;
    bool normalizeMouseCursor = false;
    if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonRelease
        || type == QEvent::MouseButtonDblClick || type == QEvent::MouseMove) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        mousePos = mouse->position().toPoint();
        normalizeMouseCursor = !isReadOnly() && mouse->button() == Qt::LeftButton
            && (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonRelease
                || type == QEvent::MouseButtonDblClick);
        if (type == QEvent::MouseMove) {
            updateParagraphHover(mouse->buttons() == Qt::NoButton ? mousePos : QPoint(-1, -1));
        } else if (type == QEvent::MouseButtonRelease && mouse->buttons() == Qt::NoButton) {
            updateParagraphHover(mousePos);
        }
        if (!isReadOnly() && imageSelection_.mouseEvent(*mouse)) {
            return true;
        }
        if (type == QEvent::MouseButtonPress && mouse->button() == Qt::RightButton) {
            auto clicked = cursorForPosition(mousePos);
            clicked = fixLayoutSpacerCursor(clicked, QTextCursor(), &mousePos);
            const auto current = textCursor();
            const bool insideSelection = current.hasSelection()
                && clicked.position() >= current.selectionStart()
                && clicked.position() <= current.selectionEnd();
            if (insideSelection) {
                rightPressTarget = current;
            } else {
                const auto image = imageSelection_.imageAt(mouse->position());
                rightPressTarget = !image.isNull() ? image : clicked;
            }
            restoreRightPress = true;
        }
        if (mouse->button() == Qt::LeftButton || mouse->buttons().testFlag(Qt::LeftButton)) {
            const auto position = mousePositionOnPage(mouse->position());
            if (position != mouse->position()) {
                // Keep Qt's normal click and drag selection with the corrected text position.
                QMouseEvent adjusted(type, position, mouse->scenePosition(), mouse->globalPosition(),
                    mouse->button(), mouse->buttons(), mouse->modifiers(), mouse->source(), mouse->pointingDevice());
                adjusted.setTimestamp(mouse->timestamp());
                adjusted.setAccepted(mouse->isAccepted());
                const bool handled = QTextEdit::viewportEvent(&adjusted);
                mouse->setAccepted(adjusted.isAccepted());
                if (normalizeMouseCursor) {
                    redirectLayoutSpacerCursor(QTextCursor(), &mousePos);
                }
                return handled;
            }
        }
    }
    if (type == QEvent::Leave) updateParagraphHover(QPoint(-1, -1));
    const bool handled = QTextEdit::viewportEvent(event);
    if (restoreRightPress && rightPressTarget.document()) {
        setTextCursor(rightPressTarget);
    }
    if (normalizeMouseCursor) {
        redirectLayoutSpacerCursor(QTextCursor(), &mousePos);
    }
    return handled;
}

void PagedEditor::resizeEvent(QResizeEvent* event)
{
    QTextEdit::resizeEvent(event);
    applyPageSize();
    extendPageScrollRange();
    updateTableToolBar();
}

void PagedEditor::showEvent(QShowEvent* event)
{
    QTextEdit::showEvent(event);
    updateTableToolBar();
}

void PagedEditor::updateTableToolBar()
{
    if (!tableToolBar_) return;
    const auto cursor = textCursor();
    auto* table = cursor.currentTable();
    if (!table || isReadOnly() || !DocumentImage::currentSelection(cursor).isNull()) {
        tableToolBar_->hide();
        return;
    }
    const QRectF frame = document()->documentLayout()->frameBoundingRect(table);
    const qreal scroll = verticalScrollBar()->value();
    const QRectF tableRect(frame.left(), frame.top() - scroll, frame.width(), frame.height());
    const QRect visible = viewport()->rect();
    if (!visible.intersects(tableRect.toAlignedRect())) {
        tableToolBar_->hide();
        return;
    }
    tableToolBar_->setTableState(table->rows(), table->columns(), TableEdit::alignmentOf(cursor));
    tableToolBar_->adjustSize();
    const int width = tableToolBar_->width();
    const int height = tableToolBar_->height();
    const int x = qBound(0, qRound(tableRect.left()) - 10, qMax(0, visible.width() - width));
    int y = qRound(tableRect.top()) - height - 3;
    if (y < 0) {
        const int below = qRound(tableRect.bottom()) + 3;
        y = below + height <= visible.height() ? below : 0;
    }
    if (y + height > visible.height()) y = qMax(0, visible.height() - height);
    tableToolBar_->move(x, y);
    tableToolBar_->show();
    tableToolBar_->raise();
}

void PagedEditor::setBreakMarkersVisible(bool visible)
{
    showBreakMarkers_ = visible;
    viewport()->update();
}

void PagedEditor::setTableGuidesVisible(bool visible)
{
    if (showTableGuides_ == visible) {
        return;
    }
    showTableGuides_ = visible;
    viewport()->update();
}

bool PagedEditor::tableGuidesVisible() const
{
    return showTableGuides_;
}

void PagedEditor::setParagraphHoverEnabled(bool enabled)
{
    const int previousStyle = paragraphHover_.styleId();
    const QColor previousColor = paragraphHover_.color();
    paragraphHover_.setEnabled(enabled);
    if (previousStyle != paragraphHover_.styleId() || previousColor != paragraphHover_.color()) {
        emit paragraphHoverChanged(paragraphHover_.styleId(), paragraphHover_.color());
    }
}

void PagedEditor::setParagraphHoverColors(QMap<int, QColor> colors)
{
    const int previousStyle = paragraphHover_.styleId();
    const QColor previousColor = paragraphHover_.color();
    paragraphHover_.setColors(std::move(colors));
    if (previousStyle != paragraphHover_.styleId() || previousColor != paragraphHover_.color()) {
        emit paragraphHoverChanged(paragraphHover_.styleId(), paragraphHover_.color());
    }
}

int PagedEditor::paragraphHoverStyleId() const
{
    return paragraphHover_.styleId();
}

void PagedEditor::updateParagraphHover(const QPoint& position)
{
    const int previousStyle = paragraphHover_.styleId();
    const QColor previousColor = paragraphHover_.color();
    paragraphHover_.updatePosition(position);
    if (previousStyle != paragraphHover_.styleId() || previousColor != paragraphHover_.color()) {
        emit paragraphHoverChanged(paragraphHover_.styleId(), paragraphHover_.color());
    }
}

QString PagedEditor::breakMarkerLabelAt(const QPointF& position, QRect& bounds) const
{
    if (showBreakMarkers_ && QRectF(viewport()->rect()).contains(position)) {
        for (const auto& marker : visibleBreakMarkers(verticalScrollBar()->value())) {
            if (marker.bounds.contains(position)) {
                bounds = marker.bounds.toAlignedRect();
                return marker.type->label();
            }
        }
    }
    return {};
}

void PagedEditor::paintEvent(QPaintEvent* event)
{
    QTextEdit::paintEvent(event);
    QPainter painter(viewport());
    paragraphHover_.paint(painter);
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
    for (int page = first; page <= last; ++page) {
        const QRectF paper(0, page * stride - offset + HalfGap, paperWidth_, paperHeight_);
        PageHeaderFooter::paintHeader(painter, *document(), page, paper, margin_, PixelsPerPoint);
        PageHeaderFooter::paintFooter(painter, *document(), page, paper, margin_, PixelsPerPoint);
    }
    paintTableGuides(painter);
    if (showBreakMarkers_) {
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#397666"), 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        for (const auto& marker : visibleBreakMarkers(offset)) {
            painter.save();
            painter.translate(marker.bounds.topLeft());
            painter.drawPath(marker.type->markerShape());
            painter.restore();
        }
    }
    imageSelection_.paint(painter);
}

void PagedEditor::paintTableGuides(QPainter& painter) const
{
    if (!showTableGuides_ || !document()) {
        return;
    }
    painter.save();
    painter.setClipRect(viewport()->rect());
    painter.setPen(QPen(QColor(QStringLiteral("#9fb3a8")), 1.0, Qt::DashLine));
    const int scroll = verticalScrollBar()->value();
    const auto* document = this->document();
    auto* layout = document->documentLayout();
    for (auto* frame : document->rootFrame()->childFrames()) {
        auto* table = qobject_cast<QTextTable*>(frame);
        if (!table) continue;
        const auto style = TableStyles::style(*document, TableStyles::styleIdOf(*table));
        const int rows = table->rows();
        const int columns = table->columns();
        const int headerRows = qBound(0, table->format().headerRowCount(), rows);
        const qreal padding = style.padding * 4.0 / 3.0;
        for (int row = 0; row < rows; ++row) {
            for (int column = 0; column < columns; ++column) {
                const auto cell = table->cellAt(row, column);
                if (!cell.isValid() || cell.row() != row || cell.column() != column) continue;
                QRectF textRect;
                QTextBlock first = document->findBlock(cell.firstPosition());
                for (auto block = first; block.isValid() && block.position() <= cell.lastPosition(); block = block.next()) {
                    const auto blockRect = layout->blockBoundingRect(block);
                    textRect = textRect.isNull() ? blockRect : textRect.united(blockRect);
                }
                if (textRect.isNull()) continue;
                const QRectF rect = textRect.adjusted(-padding, -padding, padding, padding)
                    .translated(0, -scroll);
                if (!viewport()->rect().intersects(rect.toAlignedRect())) continue;
                const bool topDrawn = row == 0 && style.outerBorder > 0;
                const bool bottomDrawn = (row + cell.rowSpan() >= rows && style.outerBorder > 0)
                    || (headerRows > 0 && row < headerRows && row + cell.rowSpan() >= headerRows && style.headerBorder > 0)
                    || style.innerHorizontal > 0;
                const bool hasVerticalOuter = style.innerVertical > 0 && style.outerBorder > 0;
                const bool leftDrawn = column == 0 && hasVerticalOuter;
                const bool rightDrawn = (column + cell.columnSpan() >= columns && hasVerticalOuter)
                    || style.innerVertical > 0;
                if (row == 0 && !topDrawn) painter.drawLine(rect.topLeft(), rect.topRight());
                if (!bottomDrawn) painter.drawLine(rect.bottomLeft(), rect.bottomRight());
                if (column == 0 && !leftDrawn) painter.drawLine(rect.topLeft(), rect.bottomLeft());
                if (!rightDrawn) painter.drawLine(rect.topRight(), rect.bottomRight());
            }
        }
    }
    painter.restore();
}

QList<PagedEditor::BreakMarker> PagedEditor::visibleBreakMarkers(int scrollOffset) const
{
    QList<BreakMarker> markers;
    const int rightEdge = qMin(viewport()->width(), paperWidth_);
    auto* layout = document()->documentLayout();
    auto block = firstBlockNear(scrollOffset);

    const auto collectMarkers = [&](const QTextBlock& following, const QTextBlock& anchor, bool atStart) {
        const auto breaks = DocumentBreak::available();
        const auto isPresent = [&following](const DocumentBreak* type) { return type->isBefore(following); };
        if (std::ranges::none_of(breaks, isPresent)) {
            return;
        }
        QTextCursor cursor(anchor);
        if (!atStart) {
            cursor.movePosition(QTextCursor::EndOfBlock);
        }
        const auto caret = cursorRect(cursor);
        const bool placeLeft = (anchor.textDirection() == Qt::RightToLeft) != atStart;
        int left = placeLeft ? caret.left() - BreakMarkerGap - BreakMarkerSize : caret.right() + BreakMarkerGap;
        const int direction = placeLeft ? -1 : 1;
        const int top = caret.center().y() - BreakMarkerSize / 2;
        for (const auto* type : breaks) {
            if (isPresent(type) && left >= 0 && left + BreakMarkerSize <= rightEdge) {
                const QRect bounds(left, top, BreakMarkerSize, BreakMarkerSize);
                if (viewport()->rect().intersects(bounds)) {
                    markers.append({bounds, type});
                }
                left += direction * (BreakMarkerSize + BreakMarkerGap);
            }
        }
    };
    if (block == document()->begin()) {
        collectMarkers(block, block, true);
    }
    for (; block.isValid(); block = block.next()) {
        if (layout->blockBoundingRect(block).top() - scrollOffset >= viewport()->height()) {
            break;
        }
        collectMarkers(block.next(), block, false);
    }
    return markers;
}

void PagedEditor::contextMenuEvent(QContextMenuEvent* event)
{
    emit editorContextMenuRequested(event->globalPos());
    event->accept();
}

void PagedEditor::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape && imageSelection_.cancel()) {
        return;
    }
    auto cursor = textCursor();
    const QTextCursor beforeKey = cursor;
    if (event->key() == Qt::Key_Tab && cursor.currentTable()) {
        auto* table = cursor.currentTable();
        const bool backwards = event->modifiers().testFlag(Qt::ShiftModifier);
        QTextCursor target = cursor;
        target.clearSelection();
        const auto operation = backwards ? QTextCursor::PreviousCell : QTextCursor::NextCell;
        if (!target.movePosition(operation)) {
            if (backwards) {
                return;
            }
            const int styleId = TableStyles::styleIdOf(*table);
            const int row = table->rows();
            table->appendRows(1);
            TableStyles::applyStyle(*table, styleId);
            target = table->cellAt(row, 0).firstCursorPosition();
        }
        setTextCursor(target);
        ensureCursorVisible();
        return;
    }
    const auto& pageBreak = PageBreak::instance();
    const auto& sectionBreak = SectionBreak::instance();
    const bool beginsPage = pageBreak.isBefore(cursor.block());
    const bool beginsSection = sectionBreak.isBefore(cursor.block());
    if (event->modifiers() == Qt::NoModifier && !cursor.hasSelection()) {
        if (event->key() == Qt::Key_Backspace && cursor.atBlockStart() && beginsSection) {
            sectionBreak.setBefore(cursor, false);
            return;
        }
        if (event->key() == Qt::Key_Delete && cursor.atBlockEnd()
            && sectionBreak.isBefore(cursor.block().next())) {
            sectionBreak.setBefore(QTextCursor(cursor.block().next()), false);
            return;
        }
        if (event->key() == Qt::Key_Backspace && cursor.atBlockStart() && beginsPage) {
            pageBreak.setBefore(cursor, false);
            return;
        }
        if (event->key() == Qt::Key_Delete && cursor.atBlockEnd()
            && pageBreak.isBefore(cursor.block().next())) {
            pageBreak.setBefore(QTextCursor(cursor.block().next()), false);
            return;
        }
    }

    const auto block = cursor.block();
    const bool enter = event->matches(QKeySequence::InsertParagraphSeparator);
    int nextStyleId = -1;
    bool continueAfterPicture = false;
    if (enter) {
        const auto picture = DocumentImage::standalone(block);
        const bool independent = picture && (picture->independent || block.blockFormat().boolProperty(DocumentImage::LegacyLayout));
        continueAfterPicture = independent && (cursor.hasSelection()
            ? !DocumentImage::selectedFormat(cursor).name().isEmpty() : cursor.atBlockEnd());
        if (continueAfterPicture) {
            nextStyleId = NoteStyles::styleAfterPicture(block);
            if (cursor.hasSelection()) {
                cursor.movePosition(QTextCursor::EndOfBlock);
                setTextCursor(cursor);
            }
        } else {
            const int currentStyleId = NoteStyles::styleIdOf(block);
            const auto styles = NoteStyles::documentStyles(*document());
            const auto settings = styles.contains(currentStyleId) ? styles.value(currentStyleId)
                : NoteStyles::styleSettings(*document(), currentStyleId);
            nextStyleId = NoteStyles::followingStyleId(currentStyleId, settings, styles,
                NoteStyles::defaultStyleId(*document()));
        }
    }
    if (enter && !cursor.hasSelection() && block.text().isEmpty() && nextStyleId >= 0) {
        cursor.beginEditBlock();
        QTextCursor inserted = cursor;
        inserted.insertBlock(QTextBlockFormat{}, QTextCharFormat{});
        PageBreak::instance().setBefore(inserted, false);
        const auto nextSettings = NoteStyles::styleSettings(*document(), nextStyleId);
        NoteStyles::applyStyle(inserted, nextSettings.base, {}, nextStyleId);
        cursor.endEditBlock();
        setTextCursor(inserted);
        ensureCursorVisible();
        return;
    }
    const bool changesText = enter || !event->text().isEmpty() || event->matches(QKeySequence::Cut)
        || event->key() == Qt::Key_Backspace || event->key() == Qt::Key_Delete;
    auto first = document()->findBlock(cursor.selectionStart());
    auto last = document()->findBlock(cursor.selectionEnd());
    if (!cursor.hasSelection() && cursor.atBlockStart() && event->key() == Qt::Key_Backspace && block.previous().isValid()) {
        first = block.previous();
    }
    if (!cursor.hasSelection() && cursor.atBlockEnd() && event->key() == Qt::Key_Delete && block.next().isValid()) {
        last = block.next();
    }
    const bool updateAlignment = changesText
        && (DocumentImage::paragraphAlignment(first) || (first != last && DocumentImage::paragraphAlignment(last)));
    if (!updateAlignment && (!enter || (!beginsPage && nextStyleId < 0))) {
        QTextEdit::keyPressEvent(event);
        if (changesText) TableEdit::hideLayoutSpacers(*document());
        redirectLayoutSpacerCursor(beforeKey);
        return;
    }

    const int insertion = cursor.selectionStart();
    const int scrollPosition = verticalScrollBar()->value();
    cursor.beginEditBlock();
    QTextEdit::keyPressEvent(event);
    auto next = textCursor();
    const bool newParagraph = enter && next.position() == insertion + 1 && next.atBlockStart();
    if (newParagraph) {
        sectionBreak.setBefore(next, false);
        pageBreak.setBefore(next, false);
        if (continueAfterPicture) {
            WordNote::clearParagraphLink(next);
            ImageStyles::clearLayoutTransition(next);
        }
        if (nextStyleId >= 0) {
            const auto nextSettings = NoteStyles::styleSettings(*document(), nextStyleId);
            NoteStyles::applyStyle(next, nextSettings.base, {}, nextStyleId);
        }
    }
    if (updateAlignment) {
        NoteStyles::updatePictureParagraph(first);
        if (next.block() != first) NoteStyles::updatePictureParagraph(next.block());
    }
    cursor.endEditBlock();
    if (newParagraph) {
        // Qt can scroll to the unlaid-out paragraph during key handling. Reveal it from the previous viewport.
        revealCursorPage();
        verticalScrollBar()->setValue(scrollPosition);
        setTextCursor(next);
    }
    if (changesText) TableEdit::hideLayoutSpacers(*document());
    redirectLayoutSpacerCursor(beforeKey);
}

namespace {

bool containsImage(const QMimeData* source)
{
    return source->hasImage() || source->hasFormat(QStringLiteral("image/png"))
        || source->hasFormat(QStringLiteral("image/jpeg"));
}

}

bool PagedEditor::canInsertFromMimeData(const QMimeData* source) const
{
    return containsImage(source) || QTextEdit::canInsertFromMimeData(source);
}

void PagedEditor::insertFromMimeData(const QMimeData* source)
{
    if (const auto table = TableClipboard::read(*source)) {
        auto cursor = TableStyles::insertData(*document(), textCursor(), *table, TableStyles::defaultStyleId(*document()));
        TableEdit::hideLayoutSpacers(*document());
        setTextCursor(cursor);
        return;
    }
    if (containsImage(source)) {
        emit imagePasted(source);
        return;
    }
    if (!source->hasText()) {
        QTextEdit::insertFromMimeData(source);
        return;
    }

    auto text = source->text();
    text.remove(QChar::ObjectReplacementCharacter);
    if (text.isEmpty()) return;
    auto cursor = textCursor();
    const auto first = document()->findBlock(cursor.selectionStart());
    cursor.beginEditBlock();
    cursor.insertText(text);
    const auto last = cursor.block();
    if (first != last) {
        const int defaultId = NoteStyles::defaultStyleId(*document());
        const auto style = NoteStyles::styleSettings(*document(), defaultId);
        for (auto block = first.next(); block.isValid() && block.position() <= last.position(); block = block.next()) {
            auto paragraph = QTextCursor(block);
            PageBreak::instance().setBefore(paragraph, false);
            WordNote::clearParagraphLink(paragraph);
            ImageStyles::clearLayoutTransition(paragraph);
            NoteStyles::applyStyle(paragraph, style.base, {}, defaultId);
        }
    }
    NoteStyles::updatePictureParagraph(first);
    cursor.endEditBlock();
    setTextCursor(cursor);
}

QMimeData* PagedEditor::createMimeDataFromSelection() const
{
    const auto image = DocumentImage::fromFormat(DocumentImage::selectedFormat(textCursor()));
    if (image) {
        const auto bytes = imageResources_.value(image->path);
        QByteArray extension;
        const auto bitmap = DocumentImage::decode(bytes, &extension, false);
        if (!bitmap.isNull()) {
            auto* mime = new QMimeData;
            mime->setImageData(bitmap);
            mime->setData(extension == "jpg" ? QStringLiteral("image/jpeg") : QStringLiteral("image/png"), bytes);
            ImageClipboard::write(*mime, textCursor());
            return mime;
        }
    }
    return QTextEdit::createMimeDataFromSelection();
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
    if (watched == viewport() && event->type() == QEvent::ToolTip) {
        const auto* help = static_cast<QHelpEvent*>(event);
        const auto viewportOrigin = editor_->viewport()->geometry().topLeft();
        const auto position = proxy_->mapFromScene(mapToScene(help->pos())) - viewportOrigin;
        QRect bounds;
        const auto label = editor_->breakMarkerLabelAt(position, bounds);
        if (!label.isEmpty()) {
            const auto area = mapFromScene(proxy_->mapToScene(QRectF(bounds.translated(viewportOrigin))));
            QToolTip::showText(help->globalPos(), label, viewport(), area.boundingRect());
            return true;
        }
    }
    if (event->type() == QEvent::Wheel) {
        auto& wheel = *static_cast<QWheelEvent*>(event);
        if (wheelInput_.accelerate(watched, wheel)) {
            return true;
        }
        const auto motion = wheelInput_.motion(wheel);
        if (motion.kind == ViewZoom::WheelMotion::Kind::Zoom) {
            changeZoom(motion.amount);
            return true;
        }
        if (motion.kind == ViewZoom::WheelMotion::Kind::Pan) {
            panHorizontally(motion.amount);
            return true;
        }
        if (pageMode_ == PageMode::SinglePage) {
            const auto turn = wheelPageTurn(wheel, *editor_->verticalScrollBar(), wheelTurnDelta_);
            if (turn) {
                if (*turn != 0) {
                    showPage(editor_->visiblePage() - 1 + *turn, *turn < 0);
                }
                return true;
            }
        }
    }
    return QGraphicsView::eventFilter(watched, event);
}

void PaperView::setPageMode(PageMode mode)
{
    if (mode != pageMode_) {
        pageMode_ = mode;
        wheelTurnDelta_ = 0;
        editor_->setPageMode(mode);
        fitPaper();
    }
}

void PaperView::showPage(int page, bool startAtBottom)
{
    wheelTurnDelta_ = 0;
    editor_->showPage(page, startAtBottom);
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
    int visibleHeight = zoomSteps_ == 0 ? height : qMax(1, qFloor(viewport()->height() / scale));
    if (pageMode_ == PageMode::SinglePage) {
        visibleHeight = qMin(visibleHeight, height);
    }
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
