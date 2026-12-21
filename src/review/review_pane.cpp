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
#include <QPdfView>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedLayout>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <utility>

namespace {

constexpr qreal ScrollAnchorFraction = 0.4;
constexpr int SourceFontPixels = 14;

}

struct ReviewPane::PdfSnapshot
{
    QBuffer buffer;
    QPdfDocument document;
};

ReviewPane::ReviewPane(const QTextDocument& document, QWidget* parent)
    : QWidget(parent), document_(document), sourceView_(new QPlainTextEdit(this)),
      pdfView_(new QPdfView(this)), pdfControls_(new QWidget(this)),
      pdfStatus_(new QLabel(this)), retry_(new QPushButton(tr("重试"), this)),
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
    sourceFont.setPixelSize(SourceFontPixels);
    sourceView_->setFont(sourceFont);
    sourceView_->setLineWrapMode(QPlainTextEdit::NoWrap);
    sourceView_->viewport()->installEventFilter(this);
    sourceView_->horizontalScrollBar()->installEventFilter(this);
    sourceView_->verticalScrollBar()->installEventFilter(this);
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
    pdfView_->setPageMode(QPdfView::PageMode::MultiPage);
    updateZoomMode();
    pdfView_->viewport()->installEventFilter(this);
    pdfView_->horizontalScrollBar()->installEventFilter(this);
    pdfView_->verticalScrollBar()->installEventFilter(this);
    connect(pdfView_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        if (pageMode_ == PageMode::Continuous) {
            updatePageControls();
        }
    });
    layout->addWidget(pdfView_, 1);
    auto* footer = new QHBoxLayout(pdfControls_);
    footer->setContentsMargins(0, 0, 0, 0);
    pdfStatus_->setObjectName("reviewPdfStatus");
    pdfStatus_->setTextFormat(Qt::PlainText);
    footer->addWidget(pdfStatus_, 1);
    retry_->setObjectName("reviewRetry");
    retry_->hide();
    footer->addWidget(retry_);
    previousPage_->setObjectName("reviewPreviousPage");
    nextPage_->setObjectName("reviewNextPage");
    pageNumber_->setObjectName("reviewPageNumber");
    pageNumber_->setAccessibleName(tr("页码"));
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
            [this] { showPage(navigationPage() - 1); });
    connect(nextPage_, &QPushButton::clicked, this,
            [this] { showPage(navigationPage() + 1); });
    connect(pageNumber_, &QSpinBox::valueChanged, this, [this](int page) { showPage(page - 1); });
    connect(pdfView_->pageNavigator(), &QPdfPageNavigator::currentPageChanged, this, &ReviewPane::updatePageControls);
    pages_->addWidget(pdfPanel);
    pages_->setCurrentWidget(pdfPanel);
    updatePageControls();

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
    pdfView_->pageNavigator()->disconnect(this);
    pdfView_->verticalScrollBar()->disconnect(this);
    pdfView_->setDocument(nullptr);
}

QWidget* ReviewPane::pdfControls() const
{
    return pdfControls_;
}

void ReviewPane::setActive(bool active)
{
    if (active_ == active) {
        return;
    }
    active_ = active;
    setVisible(active);
    updatePageControls();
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
    updatePageControls();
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
    updateSourceZoom();
    updateZoomMode();
    syncPreviewPosition();
    updatePageControls();
}

void ReviewPane::setEditorPageInfo(int page, int count)
{
    editorPage_ = page;
    editorPageCount_ = count;
    if (controlsEditorPage()) {
        updatePageControls();
    }
}

void ReviewPane::setEditorViewport(qreal fitScale, qreal scale, const QPoint& offset, int visibleHeight, int zoomSteps)
{
    const bool changedScale = !qFuzzyCompare(editorPaperScale_, scale) || !qFuzzyCompare(editorFitScale_, fitScale);
    editorFitScale_ = fitScale;
    editorPaperScale_ = scale;
    editorOffset_ = offset;
    editorVisibleHeight_ = visibleHeight;
    editorZoomSteps_ = zoomSteps;
    if (changedScale && comparing_) {
        updateZoomMode();
        updateSourceZoom();
    }
    syncPreviewPosition();
}

void ReviewPane::setScrollSync(bool enabled)
{
    scrollSync_ = enabled;
    updateZoomMode();
    updateSourceZoom();
    syncPreviewPosition();
    updatePageControls();
}

void ReviewPane::updateSourceZoom()
{
    const int target = comparing_ && scrollSync_ ? editorZoomSteps_ : sourceZoomSteps_;
    if (target != appliedSourceZoom_) {
        const auto cursor = sourceView_->cursorForPosition(QPoint(0, sourceView_->viewport()->height() * ScrollAnchorFraction));
        auto font = sourceView_->font();
        font.setPixelSize(qRound(SourceFontPixels * ViewZoom::factor(target)));
        sourceView_->setFont(font);
        appliedSourceZoom_ = target;
        if (active_ && view_ == View::Source) {
            sourceView_->setTextCursor(cursor);
            sourceView_->centerCursor();
        }
    }
}

void ReviewPane::changeZoom(int steps)
{
    if (view_ == View::Source) {
        sourceZoomSteps_ = ViewZoom::boundedSteps(sourceZoomSteps_ + steps);
        updateSourceZoom();
        return;
    }
    const int next = ViewZoom::boundedSteps(pdfZoomSteps_ + steps);
    if (next == pdfZoomSteps_) {
        return;
    }
    const int page = currentPage();
    auto* vertical = pdfView_->verticalScrollBar();
    auto* horizontal = pdfView_->horizontalScrollBar();
    const auto oldSize = shownPdf_ ? pdfPageSize(qMax(0, page)) : QSize{};
    const auto viewSize = pdfView_->viewport()->size();
    const qreal y = vertical->value() + viewSize.height() * ScrollAnchorFraction - (shownPdf_ ? pdfPageTop(page) : 0);
    const qreal x = horizontal->value() + qMin(viewSize.width(), oldSize.width()) / 2.0;
    pdfZoomSteps_ = next;
    updateZoomMode();
    if (oldSize.isEmpty()) {
        return;
    }
    const auto newSize = pdfPageSize(qMax(0, page));
    if (pageMode_ == PageMode::SinglePage) {
        pdfView_->pageNavigator()->jump(page, {});
    }
    const auto viewport = pdfView_->viewport()->size();
    vertical->setValue(qRound(pdfPageTop(page) + y * newSize.height() / oldSize.height()
                              - viewport.height() * ScrollAnchorFraction));
    horizontal->setValue(qRound(x * newSize.width() / oldSize.width() - qMin(viewport.width(), newSize.width()) / 2.0));
}

void ReviewPane::updateZoomMode()
{
    const bool continuous = pageMode_ == PageMode::Continuous;
    const qreal screenScale = QGuiApplication::primaryScreen()->logicalDotsPerInch() / 72.0;
    if (comparing_ && document_.pageSize().width() > 0) {
        const auto paper = NoteStyles::pageLayout();
        const auto size = document_.pageSize();
        const qreal pointsToPixels = size.width() / paper.width;
        const int paperHeight = qRound(paper.height * pointsToPixels);
        const qreal scale = scrollSync_ ? editorPaperScale_ : editorFitScale_ * ViewZoom::factor(pdfZoomSteps_);
        const int verticalMargin = qRound((size.height() - paperHeight) * scale / 2);
        const int stride = qRound(size.height() * scale);
        const int height = qRound(paper.height * pointsToPixels * scale);
        const int bottom = continuous ? 0 : qMax(0, stride - height - verticalMargin);
        pdfView_->setDocumentMargins(QMargins(0, verticalMargin, 0, bottom));
        pdfView_->setPageSpacing(continuous ? qMax(0, stride - height) : 0);
        pdfView_->setZoomFactor(scale * pointsToPixels / screenScale);
        pdfView_->setZoomMode(QPdfView::ZoomMode::Custom);
        return;
    }
    // Qt includes the vertical margins beyond the available height in FitInView.
    const int verticalMargin = continuous ? 18 : 0;
    pdfView_->setDocumentMargins(QMargins(18, verticalMargin, 18, verticalMargin));
    pdfView_->setPageSpacing(continuous ? 27 : 12);
    if (pdfZoomSteps_ == 0) {
        pdfView_->setZoomMode(continuous ? QPdfView::ZoomMode::FitToWidth : QPdfView::ZoomMode::FitInView);
        return;
    }
    const auto paper = NoteStyles::pageLayout();
    const auto available = pdfView_->maximumViewportSize();
    qreal fit = qMax(1, available.width() - 36) / paper.width;
    if (!continuous) {
        fit = qMin(fit, qMax(1, available.height() - 12) / paper.height);
    }
    pdfView_->setZoomFactor(fit * ViewZoom::factor(pdfZoomSteps_) / screenScale);
    pdfView_->setZoomMode(QPdfView::ZoomMode::Custom);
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
    compiler_->compile(compilingSource_, LatexCompiler::Job::Preview);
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

void ReviewPane::finishPdf(const QByteArray& pdf)
{
    if (!acceptResult()) {
        return;
    }

    auto* navigator = pdfView_->pageNavigator();
    const auto stride = qMax(1.0, document_.pageSize().height());
    const int current = shownPdf_ ? qMax(0, currentPage())
        : int((editorOffset_.y() + editorVisibleHeight_ * ScrollAnchorFraction) / stride);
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

void ReviewPane::syncPreviewPosition()
{
    if (!active_ || !comparing_ || !scrollSync_) {
        return;
    }
    const auto size = document_.pageSize();
    if (size.height() <= 0) {
        return;
    }
    const qreal editorY = editorOffset_.y() + ScrollAnchorFraction * editorVisibleHeight_;
    if (view_ == View::Source) {
        const qreal top = document_.rootFrame()->frameFormat().topMargin();
        const qreal anchor = pageMode_ == PageMode::SinglePage
            ? qMax(editorOffset_.y() + 2.0, int(editorOffset_.y() / size.height()) * size.height() + top + 2.0)
            : editorY;
        const int position = document_.documentLayout()->hitTest(QPointF(size.width() / 2, anchor), Qt::FuzzyHit);
        const int sourceLine = paragraphLines_.value(document_.findBlock(position).blockNumber());
        const auto block = sourceView_->document()->findBlockByNumber(sourceLine - 1);
        if (block.isValid() && sourceView_->textCursor().block() != block) {
            sourceView_->setTextCursor(QTextCursor(block));
            sourceView_->centerCursor();
        }
        return;
    }
    if (!shownPdf_) {
        return;
    }

    const int page = qMin(int(editorY / size.height()), shownPdf_->document.pageCount() - 1);
    const qreal offset = editorOffset_.y() - page * size.height();
    auto* scroll = pdfView_->verticalScrollBar();
    if (pageMode_ == PageMode::SinglePage) {
        pdfView_->pageNavigator()->jump(page, {});
        scroll->setValue(qRound(offset * editorPaperScale_));
    } else {
        // Align the same paper and scroll offset, including the gap before its top edge.
        const int pageTop = pdfPageTop(page) - pdfView_->documentMargins().top();
        scroll->setValue(pageTop + qRound(offset * editorPaperScale_));
    }
    pdfView_->horizontalScrollBar()->setValue(qRound(editorOffset_.x() * editorPaperScale_));
}

QSize ReviewPane::pdfPageSize(int page) const
{
    const auto* pdf = pdfView_->document();
    const qreal pixelsPerPoint = QGuiApplication::primaryScreen()->logicalDotsPerInch() / 72.0;
    if (pdfView_->zoomMode() == QPdfView::ZoomMode::Custom) {
        return (pdf->pagePointSize(page) * (pixelsPerPoint * pdfView_->zoomFactor())).toSize();
    }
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
    if (controlsEditorPage()) {
        if (page >= 0 && page < editorPageCount_) {
            emit editorPageRequested(page, startAtBottom);
        }
        return;
    }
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
    if (event->type() != QEvent::Wheel) {
        return QWidget::eventFilter(watched, event);
    }

    const auto* wheel = static_cast<QWheelEvent*>(event);
    const auto motion = wheelInput_.motion(*wheel);
    const bool linked = comparing_ && scrollSync_;
    if (motion.kind == ViewZoom::WheelMotion::Kind::Zoom) {
        if (linked) {
            emit editorZoomRequested(motion.amount);
        } else {
            changeZoom(motion.amount);
        }
        return true;
    }
    if (motion.kind == ViewZoom::WheelMotion::Kind::Pan) {
        if (linked && view_ == View::Pdf) {
            emit editorPanRequested(motion.amount);
        } else {
            auto* scroll = view_ == View::Source ? sourceView_->horizontalScrollBar() : pdfView_->horizontalScrollBar();
            scroll->setValue(scroll->value() + motion.amount);
        }
        return true;
    }
    if (!shownPdf_ || (watched != pdfView_->viewport() && watched != pdfView_->verticalScrollBar())) {
        return QWidget::eventFilter(watched, event);
    }

    if (pageMode_ == PageMode::SinglePage) {
        const auto turn = wheelPageTurn(*wheel, *pdfView_->verticalScrollBar(), wheelTurnDelta_);
        if (turn) {
            if (*turn != 0) {
                showPage(navigationPage() + *turn, *turn < 0);
            }
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

bool ReviewPane::controlsEditorPage() const
{
    return pageMode_ == PageMode::SinglePage
        && (!active_ || (comparing_ && (view_ == View::Source || scrollSync_)));
}

int ReviewPane::navigationPage() const
{
    return controlsEditorPage() ? editorPage_ : currentPage();
}

void ReviewPane::updatePageControls()
{
    const bool pdf = active_ && view_ == View::Pdf;
    const bool editor = controlsEditorPage();
    pdfControls_->setVisible(pdf || editor);
    pdfStatus_->setVisible(pdf);
    if (!pdf) {
        retry_->hide();
    }
    const int count = editor ? editorPageCount_ : (shownPdf_ ? shownPdf_->document.pageCount() : 0);
    const int current = qBound(0, navigationPage(), qMax(0, count - 1));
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
