#include "review_pane.h"

#include "document/note_styles.h"
#include <QAbstractTextDocumentLayout>
#include <QBuffer>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QPdfDocument>
#include <QPdfPageNavigator>
#include <QPdfSelection>
#include <QPdfView>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedLayout>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <utility>

namespace {

constexpr qreal ScrollAnchorFraction = 0.4;

struct ScrollAnchor {
    qreal editorY;
    qreal pdfY;
};

QString comparableText(QString text)
{
    static const QRegularExpression separators(QStringLiteral(R"([\s\p{Pd}\x{FFFE}\x{00AD}])"));
    return text.normalized(QString::NormalizationForm_KC).remove(separators);
}

class PdfTextPositions {
public:
    struct Match {
        int firstPage = 0;
        int lastPage = 0;
        qsizetype offset = -1;
    };

    explicit PdfTextPositions(QPdfDocument& pdf) : pdf_(pdf), pages_(pdf.pageCount()) {}

    Match match(const QList<LatexLinePosition>& positions, const QString& paragraph)
    {
        const int first = positions.first().page;
        const int last = positions.last().page;
        const QString target = comparableText(paragraph);
        if (first < 0 || last < first || last >= pages_.size() || target.isEmpty()) {
            return {};
        }
        auto& firstPage = pageText(first);
        QString content = firstPage.text;
        for (int page = first + 1; page <= last; ++page) {
            content += pageText(page).text;
        }
        for (qsizetype index = content.indexOf(target, firstPage.searchStart);
             index >= 0 && index < firstPage.text.size(); index = content.indexOf(target, index + 1)) {
            const auto y = characterPosition(first, firstPage.indices.at(index));
            if (qAbs(y - positions.first().baseline) <= 3.0) {
                firstPage.searchStart = qMin(index + target.size(), firstPage.text.size());
                return {first, last, index};
            }
        }
        return {};
    }

    LatexLinePosition position(const Match& match, qsizetype offset, const QList<LatexLinePosition>& lines,
                               LatexLinePosition fallback) const
    {
        offset += match.offset;
        for (int page = match.firstPage; page <= match.lastPage; ++page) {
            const auto& indices = pages_.at(page).indices;
            if (offset >= indices.size()) {
                offset -= indices.size();
                continue;
            }
            const qreal y = characterPosition(page, indices.at(offset));
            for (const auto& line : lines) {
                if (line.page == page && qAbs(line.baseline - y) <= 3.0) {
                    return line;
                }
            }
            break;
        }
        return fallback;
    }

private:
    struct PageText {
        QString text;
        QList<int> indices;
        qsizetype searchStart = 0;
        bool loaded = false;
    };

    PageText& pageText(int pageIndex)
    {
        auto& page = pages_[pageIndex];
        if (!page.loaded) {
            const QString raw = pdf_.getAllText(pageIndex).text();
            for (int index = 0; index < raw.size(); ++index) {
                const auto symbol = comparableText(QString(raw.at(index)));
                page.text += symbol;
                for (qsizetype j = 0; j < symbol.size(); ++j) {
                    page.indices.append(index);
                }
            }
            page.loaded = true;
        }
        return page;
    }

    qreal characterPosition(int page, int index) const
    {
        return pdf_.getSelectionAtIndex(page, index, 0).boundingRectangle().top();
    }

    QPdfDocument& pdf_;
    QList<PageText> pages_;
};

}

struct ReviewPane::PdfSnapshot
{
    QBuffer buffer;
    QPdfDocument document;
    QList<qreal> pageTops;
    QList<ScrollAnchor> anchors;
};

ReviewPane::ReviewPane(const QTextDocument& document, QWidget* parent)
    : QWidget(parent), document_(document), sourceView_(new QPlainTextEdit(this)),
      pdfView_(new QPdfView(this)), pdfStatus_(new QLabel(this)), retry_(new QPushButton(tr("重试"), this)),
      previousPage_(new QPushButton(tr("上一页"), this)), pageNumber_(new QSpinBox(this)),
      nextPage_(new QPushButton(tr("下一页"), this)), pageIndicator_(new QLabel(this)),
      pages_(new QStackedLayout(this)), compiler_(new LatexCompiler(this)), debounce_(new QTimer(this))
{
    setObjectName("reviewPane");
    pages_->setContentsMargins(0, 0, 0, 0);
    sourceView_->setObjectName("reviewSource");
    sourceView_->setAccessibleName(tr("LaTeX 源码预览"));
    sourceView_->setReadOnly(true);
    sourceView_->setFrameShape(QFrame::NoFrame);
    auto sourceFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    sourceFont.setFamilies({QStringLiteral("Consolas"), QStringLiteral("Monospace")});
    sourceView_->setFont(sourceFont);
    sourceView_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    sourceView_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sourceView_->document()->setDocumentMargin(20);
    pages_->addWidget(sourceView_);

    auto* pdfPanel = new QWidget(this);
    pdfPanel->setObjectName("reviewPdfPanel");
    auto* layout = new QVBoxLayout(pdfPanel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    pdfView_->setObjectName("reviewPdf");
    pdfView_->setAccessibleName(tr("LaTeX PDF 预览"));
    pdfView_->setFrameShape(QFrame::NoFrame);
    auto pdfPalette = pdfView_->palette();
    pdfPalette.setColor(QPalette::Dark, QColor("#eaf0ec"));
    pdfView_->setPalette(pdfPalette);
    pdfView_->setPageMode(QPdfView::PageMode::SinglePage);
    updateZoomMode();
    pdfView_->viewport()->installEventFilter(this);
    pdfView_->verticalScrollBar()->installEventFilter(this);
    connect(pdfView_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        if (pageMode_ == PageMode::Continuous) {
            updatePageControls();
        }
    });
    layout->addWidget(pdfView_, 1);
    auto* footer = new QHBoxLayout();
    footer->setContentsMargins(14, 4, 14, 4);
    pdfStatus_->setObjectName("reviewPdfStatus");
    pdfStatus_->setTextFormat(Qt::PlainText);
    footer->addWidget(pdfStatus_, 1);
    retry_->setObjectName("reviewRetry");
    retry_->hide();
    footer->addWidget(retry_);
    previousPage_->setObjectName("reviewPreviousPage");
    nextPage_->setObjectName("reviewNextPage");
    pageNumber_->setObjectName("reviewPageNumber");
    pageNumber_->setAccessibleName(tr("PDF 页码"));
    pageNumber_->setToolTip(tr("输入页码，按回车跳转"));
    pageNumber_->setAlignment(Qt::AlignCenter);
    pageNumber_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    pageNumber_->setKeyboardTracking(false);
    footer->addWidget(previousPage_);
    footer->addWidget(pageNumber_);
    footer->addWidget(nextPage_);
    pageIndicator_->setObjectName("reviewPageIndicator");
    footer->addWidget(pageIndicator_);
    connect(previousPage_, &QPushButton::clicked, this,
            [this] { showPage(pdfView_->pageNavigator()->currentPage() - 1); });
    connect(nextPage_, &QPushButton::clicked, this,
            [this] { showPage(pdfView_->pageNavigator()->currentPage() + 1); });
    connect(pageNumber_, &QSpinBox::valueChanged, this, [this](int page) { showPage(page - 1); });
    connect(pdfView_->pageNavigator(), &QPdfPageNavigator::currentPageChanged, this, &ReviewPane::updatePageControls);
    updatePageControls();
    layout->addLayout(footer);
    pages_->addWidget(pdfPanel);

    debounce_->setSingleShot(true);
    connect(debounce_, &QTimer::timeout, this, &ReviewPane::startPdf);
    connect(retry_, &QPushButton::clicked, this, [this] { schedulePdf(0); });
    connect(compiler_, &LatexCompiler::ready, this, &ReviewPane::finishPdf);
    connect(compiler_, &LatexCompiler::failed, this, [this](LatexCompiler::Error error, const QString& details) {
        if (!acceptResult()) {
            return;
        }
        const bool missing = error == LatexCompiler::Error::MissingResources;
        const bool timedOut = error == LatexCompiler::Error::TimedOut;
        if (missing) {
            pdfStatus_->setText(tr("缺少离线 TeX 资源，请重新部署程序"));
        } else {
            pdfStatus_->setText(timedOut ? tr("PDF 排版超时") : tr("PDF 编译失败"));
        }
        pdfStatus_->setToolTip(details);
        retry_->show();
    });
    connect(compiler_, &LatexCompiler::cancelled, this, [this] {
        if (active_ && view_ == View::Pdf) {
            schedulePdf(0);
        }
    });
}

ReviewPane::~ReviewPane()
{
    pdfView_->setDocument(nullptr);
}

void ReviewPane::setActive(bool active)
{
    if (active_ == active) {
        return;
    }
    active_ = active;
    setVisible(active);
    if (active) {
        refresh(true);
        syncPreviewPosition();
    } else {
        debounce_->stop();
        compiler_->cancel();
        syncPreviewPosition();
    }
}

void ReviewPane::setView(View view)
{
    if (view_ == view) {
        return;
    }
    view_ = view;
    pages_->setCurrentIndex(view == View::Source ? 0 : 1);
    if (view == View::Source) {
        debounce_->stop();
        compiler_->cancel();
    } else {
        desiredSource_.clear();
    }
    refresh(true);
    syncPreviewPosition();
}

void ReviewPane::setPageMode(PageMode mode)
{
    if (pageMode_ == mode) {
        return;
    }
    const int page = currentPage();
    pageMode_ = mode;
    wheelTurnDelta_ = 0;
    pdfView_->setUpdatesEnabled(false);
    pdfView_->setPageMode(mode == PageMode::Continuous ? QPdfView::PageMode::MultiPage
                                                       : QPdfView::PageMode::SinglePage);
    updateZoomMode();
    if (shownPdf_ && page >= 0) {
        if (page > 0 && mode == PageMode::Continuous) {
            // Switching layout can leave the navigator on the same page at the old scroll offset.
            pdfView_->pageNavigator()->jump(0, {});
        }
        pdfView_->pageNavigator()->jump(page, {});
        if (mode == PageMode::SinglePage) {
            auto* scroll = pdfView_->verticalScrollBar();
            scroll->setValue(scroll->minimum());
        }
    }
    pdfView_->setUpdatesEnabled(true);
    updatePageControls();
    syncPreviewPosition();
}

void ReviewPane::setComparing(bool comparing)
{
    comparing_ = comparing;
    updateZoomMode();
    syncPreviewPosition();
}

void ReviewPane::setScrollSync(bool enabled)
{
    scrollSync_ = enabled;
    updateZoomMode();
    syncPreviewPosition();
}

void ReviewPane::updateZoomMode()
{
    const bool continuous = pageMode_ == PageMode::Continuous;
    const bool fitWidth = !(comparing_ && scrollSync_) && (comparing_ || continuous);
    // Qt includes the vertical margins beyond the available height in FitInView.
    const int verticalMargin = fitWidth ? 18 : 0;
    pdfView_->setDocumentMargins(QMargins(18, verticalMargin, 18, verticalMargin));
    pdfView_->setPageSpacing(continuous ? 27 : (fitWidth ? 0 : 12));
    pdfView_->setZoomMode(fitWidth ? QPdfView::ZoomMode::FitToWidth : QPdfView::ZoomMode::FitInView);
}

void ReviewPane::followEditorScroll(int offset)
{
    editorScroll_ = offset;
    syncPreviewPosition();
}

void ReviewPane::noteChanged()
{
    refresh(false);
}

void ReviewPane::noteSaved()
{
    refresh(true);
}

void ReviewPane::refresh(bool immediate)
{
    if (!active_) {
        return;
    }
    if (view_ == View::Source) {
        updateSource();
    } else {
        const auto source = NoteStyles::toLatex(document_, &paragraphLines_).toUtf8();
        if (source != desiredSource_ || immediate) {
            desiredSource_ = source;
            schedulePdf(immediate ? 0 : 250);
        }
    }
}

void ReviewPane::updateSource()
{
    const QString source = NoteStyles::toLatex(document_, &paragraphLines_);
    const QString previous = sourceView_->toPlainText();
    if (source == previous) {
        return;
    }
    const int scroll = sourceView_->verticalScrollBar()->value();
    sourceView_->setPlainText(source);
    if (previous.isEmpty()) {
        auto body = sourceView_->document()->find(QStringLiteral("\\begin{document}"));
        body.clearSelection();
        sourceView_->setTextCursor(body);
        sourceView_->centerCursor();
    } else {
        sourceView_->verticalScrollBar()->setValue(scroll);
    }
    syncPreviewPosition();
}

void ReviewPane::schedulePdf(int delay)
{
    retry_->hide();
    pdfStatus_->setToolTip({});
    if (desiredSource_ == displayedSource_) {
        debounce_->stop();
        pdfStatus_->clear();
        return;
    }
    pdfStatus_->setText(shownPdf_ ? tr("正在更新 PDF…") : tr("正在编译 LaTeX…"));
    debounce_->start(delay);
}

void ReviewPane::startPdf()
{
    if (desiredSource_ == displayedSource_) {
        return;
    }
    if (compiler_->isRunning()) {
        if (compilingSource_ != desiredSource_) {
            compiler_->cancel();
        }
        return;
    }
    compilingSource_ = desiredSource_;
    compiler_->compile(compilingSource_, LatexCompiler::Job::Preview, paragraphLines_);
}

bool ReviewPane::acceptResult()
{
    if (!active_ || view_ != View::Pdf) {
        return false;
    }
    // An older compilation may finish while a newer edit is waiting.
    if (compilingSource_ != desiredSource_) {
        if (!debounce_->isActive()) {
            schedulePdf(0);
        }
        return false;
    }
    return true;
}

void ReviewPane::finishPdf(const QByteArray& pdf, const LatexLinePositions& positions)
{
    if (!acceptResult()) {
        return;
    }

    auto* navigator = pdfView_->pageNavigator();
    const auto stride = qMax(1.0, document_.pageSize().height());
    const int current = shownPdf_ ? qMax(0, currentPage()) : int(editorScroll_ / stride + ScrollAnchorFraction);
    auto* scroll = pdfView_->verticalScrollBar();
    const int pageOffset = shownPdf_ ? scroll->value() - pdfPageTop(current) : 0;
    auto snapshot = std::make_unique<PdfSnapshot>();
    snapshot->buffer.setData(pdf);
    snapshot->buffer.open(QIODevice::ReadOnly);
    snapshot->document.load(&snapshot->buffer);
    const int pageCount = snapshot->document.pageCount();
    if (snapshot->document.status() != QPdfDocument::Status::Ready || pageCount < 1) {
        pdfStatus_->setText(tr("无法读取 PDF"));
        retry_->show();
        return;
    }

    const int page = qMin(current, pageCount - 1);
    mapPdfLines(*snapshot, positions);

    // Switch documents and select the target before Qt paints the first page.
    pdfView_->setUpdatesEnabled(false);
    auto previous = std::exchange(shownPdf_, std::move(snapshot));
    pdfView_->setDocument(&shownPdf_->document);
    navigator->jump(page, {});
    if (page == current && previous) {
        scroll->setValue(pdfPageTop(page) + pageOffset);
    }
    displayedSource_ = compilingSource_;
    syncPreviewPosition();
    pdfView_->setUpdatesEnabled(true);
    updatePageControls();
    schedulePdf();
}

void ReviewPane::mapPdfLines(PdfSnapshot& snapshot, const LatexLinePositions& positions) const
{
    const int count = snapshot.document.pageCount();
    snapshot.pageTops.append(0.0);
    for (int page = 0; page < count; ++page) {
        snapshot.pageTops.append(snapshot.pageTops.last() + snapshot.document.pagePointSize(page).height());
    }

    const qreal stride = qMax(1.0, document_.pageSize().height());
    const qreal editorEnd = qMax(1, document_.pageCount()) * stride;
    auto& anchors = snapshot.anchors;
    anchors.append({0.0, 0.0});
    int lastEditorPage = 0;
    int lastPdfPage = 0;
    const auto* layout = document_.documentLayout();
    PdfTextPositions pdfText(snapshot.document);
    for (auto block = document_.begin(); block.isValid(); block = block.next()) {
        const auto rendered = positions.constFind(paragraphLines_.value(block.blockNumber()));
        if (rendered == positions.cend() || rendered->isEmpty()) {
            continue;
        }
        const qreal top = layout->blockBoundingRect(block).top();
        const auto* lines = block.layout();
        const auto text = block.text();
        // Look up the same text when wrapping puts a line at a different height or on a different page.
        const auto match = lines->lineCount() > 1 && rendered->size() > 1
            ? pdfText.match(*rendered, text) : PdfTextPositions::Match{};
        for (int index = 0; index < lines->lineCount(); ++index) {
            const auto line = lines->lineAt(index);
            const int renderedIndex = qRound(index * qreal(rendered->size() - 1) / qMax(1, lines->lineCount() - 1));
            auto position = rendered->at(renderedIndex);
            if (match.offset >= 0 && index > 0) {
                position = pdfText.position(match, comparableText(text.left(line.textStart())).size(), *rendered, position);
            }
            const qreal y = top + line.y() + line.ascent();
            const int editorPage = int(y / stride);
            if (position.page < 0 || position.page >= count || y >= editorEnd || y <= anchors.last().editorY) {
                continue;
            }
            const qreal pdfY = snapshot.pageTops.at(position.page) + position.baseline;
            if (pdfY < anchors.last().pdfY || pdfY >= snapshot.pageTops.at(position.page + 1)) {
                continue;
            }
            // Preserve the paper boundary when the surrounding lines advance by the same number of pages.
            const int pages = editorPage - lastEditorPage;
            if (pages > 0 && pages == position.page - lastPdfPage) {
                for (int step = 1; step <= pages; ++step) {
                    anchors.append({(lastEditorPage + step) * stride, snapshot.pageTops.at(lastPdfPage + step)});
                }
            }
            anchors.append({y, pdfY});
            lastEditorPage = editorPage;
            lastPdfPage = position.page;
        }
    }
    anchors.append({editorEnd, snapshot.pageTops.last()});
}

void ReviewPane::syncPreviewPosition()
{
    const bool syncedPdf = active_ && comparing_ && scrollSync_ && view_ == View::Pdf && shownPdf_;
    emit previewPaperSizeChanged(syncedPdf ? pdfPageSize(0) : QSize{});
    if (!active_ || !comparing_ || !scrollSync_) {
        return;
    }
    const auto size = document_.pageSize();
    const qreal editorY = editorScroll_ + ScrollAnchorFraction * size.height();
    if (view_ == View::Source) {
        const int position = document_.documentLayout()->hitTest(QPointF(size.width() / 2, editorY), Qt::FuzzyHit);
        const int sourceLine = paragraphLines_.value(document_.findBlock(position).blockNumber());
        const auto block = sourceView_->document()->findBlockByNumber(sourceLine - 1);
        if (block.isValid() && sourceView_->textCursor().block() != block) {
            sourceView_->setTextCursor(QTextCursor(block));
            sourceView_->centerCursor();
        }
        return;
    }
    if (!shownPdf_ || displayedSource_ != desiredSource_) {
        return;
    }

    const auto& anchors = shownPdf_->anchors;
    const auto next = std::upper_bound(anchors.begin() + 1, anchors.end(), editorY,
        [](qreal y, const ScrollAnchor& anchor) { return y < anchor.editorY; });
    const auto& after = next == anchors.end() ? anchors.last() : *next;
    const auto& before = next == anchors.end() ? after : *(next - 1);
    const qreal fraction = after.editorY == before.editorY ? 0.0
        : (editorY - before.editorY) / (after.editorY - before.editorY);
    const qreal pdfY = before.pdfY + fraction * (after.pdfY - before.pdfY);
    const auto& tops = shownPdf_->pageTops;
    const int page = qBound(0, int(std::upper_bound(tops.begin(), tops.end(), pdfY) - tops.begin()) - 1,
                            shownPdf_->document.pageCount() - 1);
    auto* scroll = pdfView_->verticalScrollBar();
    if (pageMode_ == PageMode::SinglePage) {
        pdfView_->pageNavigator()->jump(page, {});
    } else {
        const qreal positionInPage = (pdfY - tops.at(page)) / (tops.at(page + 1) - tops.at(page));
        const qreal target = pdfPageTop(page) + positionInPage * pdfPageSize(page).height()
                            - ScrollAnchorFraction * pdfView_->viewport()->height();
        scroll->setValue(editorScroll_ == 0 ? scroll->minimum() : qRound(target));
    }
}

QSize ReviewPane::pdfPageSize(int page) const
{
    const auto* pdf = pdfView_->document();
    const qreal pixelsPerPoint = QGuiApplication::primaryScreen()->logicalDotsPerInch() / 72.0;
    const auto natural = (pdf->pagePointSize(page) * pixelsPerPoint).toSize();
    const auto margins = pdfView_->documentMargins();
    const auto size = pdfView_->viewport()->size();
    const int width = qMax(1, size.width() - margins.left() - margins.right());
    if (pdfView_->zoomMode() == QPdfView::ZoomMode::FitInView) {
        return natural.scaled(width, qMax(1, size.height() - pdfView_->pageSpacing()), Qt::KeepAspectRatio);
    }
    return natural * (qreal(width) / qMax(1, natural.width()));
}

int ReviewPane::pdfPageTop(int page) const
{
    int top = pdfView_->documentMargins().top();
    if (pageMode_ == PageMode::Continuous) {
        for (int index = 0; index < page; ++index) {
            top += pdfPageSize(index).height() + pdfView_->pageSpacing();
        }
    }
    return top;
}

int ReviewPane::currentPage() const
{
    const int page = pdfView_->pageNavigator()->currentPage();
    const auto* pdf = pdfView_->document();
    if (!pdf || pageMode_ == PageMode::SinglePage || page != 0) {
        return page;
    }

    // Qt can report the first page when its position marker falls in a gap.
    const int marker = pdfView_->verticalScrollBar()->value() + int(pdfView_->viewport()->height() * ScrollAnchorFraction);
    int nextPageTop = pdfView_->documentMargins().top();
    for (int index = 0; index < pdf->pageCount() - 1; ++index) {
        nextPageTop += pdfPageSize(index).height() + pdfView_->pageSpacing();
        if (marker < nextPageTop) {
            return index;
        }
    }
    return qMax(0, pdf->pageCount() - 1);
}

void ReviewPane::showPage(int page, bool startAtBottom)
{
    if (!shownPdf_ || page < 0 || page >= shownPdf_->document.pageCount()) {
        return;
    }
    wheelTurnDelta_ = 0;
    pdfView_->pageNavigator()->jump(page, {});
    if (pageMode_ == PageMode::SinglePage) {
        auto* scroll = pdfView_->verticalScrollBar();
        scroll->setValue(startAtBottom ? scroll->maximum() : scroll->minimum());
    }
}

bool ReviewPane::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == pdfView_->viewport() && event->type() == QEvent::Resize && comparing_ && scrollSync_) {
        QTimer::singleShot(0, this, &ReviewPane::syncPreviewPosition);
    }
    if (!shownPdf_ || event->type() != QEvent::Wheel
        || (watched != pdfView_->viewport() && watched != pdfView_->verticalScrollBar())) {
        return QWidget::eventFilter(watched, event);
    }

    const auto* wheel = static_cast<QWheelEvent*>(event);
    const auto movement = wheel->pixelDelta().isNull() ? wheel->angleDelta() : wheel->pixelDelta();
    if (wheel->phase() == Qt::ScrollBegin || wheel->phase() == Qt::ScrollEnd) {
        wheelTurnDelta_ = 0;
    }
    if (wheel->modifiers() != Qt::NoModifier || movement.y() == 0 || qAbs(movement.x()) > qAbs(movement.y())) {
        return QWidget::eventFilter(watched, event);
    }
    if (pageMode_ == PageMode::Continuous) {
        return QWidget::eventFilter(watched, event);
    }

    auto* scroll = pdfView_->verticalScrollBar();
    const bool forward = movement.y() < 0;
    const bool atEdge = scroll->value() == (forward ? scroll->maximum() : scroll->minimum());
    if (!atEdge) {
        wheelTurnDelta_ = 0;
        return QWidget::eventFilter(watched, event);
    }
    if (wheel->phase() == Qt::ScrollMomentum) {
        return true;
    }

    if ((wheelTurnDelta_ > 0 && forward) || (wheelTurnDelta_ < 0 && !forward)) {
        wheelTurnDelta_ = 0;
    }
    wheelTurnDelta_ += movement.y();
    const int threshold = wheel->pixelDelta().isNull() ? 120 : 50;
    if (qAbs(wheelTurnDelta_) >= threshold) {
        wheelTurnDelta_ = 0;
        showPage(pdfView_->pageNavigator()->currentPage() + (forward ? 1 : -1), !forward);
    }
    return true;
}

void ReviewPane::updatePageControls()
{
    const int count = shownPdf_ ? shownPdf_->document.pageCount() : 0;
    const int current = qBound(0, currentPage(), qMax(0, count - 1));
    const bool single = pageMode_ == PageMode::SinglePage;
    previousPage_->setVisible(single);
    pageNumber_->setVisible(single);
    nextPage_->setVisible(single);
    pageIndicator_->setVisible(!single && count > 0);
    pageIndicator_->setText(tr("第 %1 / %2 页").arg(current + 1).arg(count));
    const QSignalBlocker blockSignals(pageNumber_);
    pageNumber_->setRange(count > 0 ? 1 : 0, count);
    pageNumber_->setValue(count > 0 ? current + 1 : 0);
    pageNumber_->setSuffix(tr(" / %1").arg(count));
    pageNumber_->setEnabled(count > 1);
    previousPage_->setEnabled(current > 0);
    nextPage_->setEnabled(current + 1 < count);
}

void ReviewPane::reset()
{
    sourceView_->clear();
    desiredSource_.clear();
    displayedSource_.clear();
    wheelTurnDelta_ = 0;
    pdfView_->setDocument(nullptr);
    shownPdf_.reset();
    updatePageControls();
    refresh(true);
}
