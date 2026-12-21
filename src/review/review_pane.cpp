#include "review_pane.h"

#include "document/note_styles.h"
#include "latex/latex_compiler.h"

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
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <utility>

struct ReviewPane::PdfSnapshot
{
    QBuffer buffer;
    QPdfDocument document;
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
    connect(pdfView_->verticalScrollBar(), &QScrollBar::actionTriggered, this, [this] {
        editedParagraph_ = -1;
    });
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
    } else {
        debounce_->stop();
        compiler_->cancel();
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
}

void ReviewPane::setComparing(bool comparing)
{
    comparing_ = comparing;
    updateZoomMode();
}

void ReviewPane::updateZoomMode()
{
    const bool continuous = pageMode_ == PageMode::Continuous;
    const bool fitWidth = comparing_ || continuous;
    // Qt includes the vertical margins beyond the available height in FitInView.
    const int verticalMargin = fitWidth ? 18 : 0;
    pdfView_->setDocumentMargins(QMargins(18, verticalMargin, 18, verticalMargin));
    pdfView_->setPageSpacing(continuous ? 27 : (fitWidth ? 0 : 12));
    pdfView_->setZoomMode(fitWidth ? QPdfView::ZoomMode::FitToWidth : QPdfView::ZoomMode::FitInView);
}

void ReviewPane::followEditorPage(int page)
{
    const bool changed = editorPage_ != page;
    editorPage_ = page;
    if (changed && active_ && view_ == View::Pdf && shownPdf_ && displayedSource_ == desiredSource_) {
        showPage(page - 1);
    }
}

void ReviewPane::noteChanged(int paragraph)
{
    editedParagraph_ = paragraph;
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
    const QString source = NoteStyles::toLatex(document_);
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
    compilingParagraph_ = editedParagraph_;
    const int sourceLine = paragraphLines_.value(compilingParagraph_, 0);
    compiler_->compile(compilingSource_, LatexCompiler::Job::Preview, sourceLine);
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

void ReviewPane::finishPdf(const QByteArray& pdf, const QList<int>& sourcePages)
{
    if (!acceptResult()) {
        return;
    }

    auto* navigator = pdfView_->pageNavigator();
    const int current = shownPdf_ ? qMax(0, currentPage()) : editorPage_ - 1;
    const QPointF location = navigator->currentLocation();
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

    int page = qMin(current, pageCount - 1);
    if (editedParagraph_ >= 0 && editedParagraph_ == compilingParagraph_) {
        const int fallback = page;
        int distance = pageCount;
        for (const auto mappedPage : sourcePages) {
            if (mappedPage >= 0 && mappedPage < pageCount && qAbs(mappedPage - fallback) < distance) {
                page = mappedPage;
                distance = qAbs(mappedPage - fallback);
            }
        }
    }

    // Switch documents and select the target before Qt paints the first page.
    pdfView_->setUpdatesEnabled(false);
    auto previous = std::exchange(shownPdf_, std::move(snapshot));
    pdfView_->setDocument(&shownPdf_->document);
    pdfView_->pageNavigator()->jump(page, page == current ? location : QPointF{});
    pdfView_->setUpdatesEnabled(true);
    displayedSource_ = compilingSource_;
    editedParagraph_ = -1;
    updatePageControls();
    schedulePdf();
}

int ReviewPane::currentPage() const
{
    const int page = pdfView_->pageNavigator()->currentPage();
    const auto* pdf = pdfView_->document();
    if (!pdf || pageMode_ == PageMode::SinglePage || page != 0) {
        return page;
    }

    // Qt can report the first page when its position marker falls in a gap.
    const auto margins = pdfView_->documentMargins();
    const auto size = pdfView_->viewport()->size();
    const int width = size.width() - margins.left() - margins.right();
    const int marker = pdfView_->verticalScrollBar()->value() + int(size.height() * 0.4);
    const auto pixelsPerPoint = QGuiApplication::primaryScreen()->logicalDotsPerInch() / 72.0;
    int nextPageTop = margins.top();
    for (int index = 0; index < pdf->pageCount() - 1; ++index) {
        const auto paper = (pdf->pagePointSize(index) * pixelsPerPoint).toSize();
        nextPageTop += qRound(paper.height() * qreal(width) / qMax(1, paper.width())) + pdfView_->pageSpacing();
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
    editedParagraph_ = -1;
    wheelTurnDelta_ = 0;
    pdfView_->pageNavigator()->jump(page, {});
    if (pageMode_ == PageMode::SinglePage) {
        auto* scroll = pdfView_->verticalScrollBar();
        scroll->setValue(startAtBottom ? scroll->maximum() : scroll->minimum());
    }
}

bool ReviewPane::eventFilter(QObject* watched, QEvent* event)
{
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
    editedParagraph_ = -1;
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
    editedParagraph_ = -1;
    editorPage_ = 1;
    wheelTurnDelta_ = 0;
    pdfView_->setDocument(nullptr);
    shownPdf_.reset();
    updatePageControls();
    refresh(true);
}
