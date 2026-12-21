#include "review_pane.h"
#include "latex_compiler.h"
#include "note_styles.h"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QPdfDocument>
#include <QPdfPageNavigator>
#include <QPdfView>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStackedLayout>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>

ReviewPane::ReviewPane(const QTextDocument& document, QWidget* parent)
    : QWidget(parent), document_(document), sourceView_(new QPlainTextEdit(this)),
      pdfDocument_(new QPdfDocument(this)), pdfView_(new QPdfView(this)),
      pdfStatus_(new QLabel(this)), retry_(new QPushButton(tr("重试"), this)),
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
    pdfView_->setDocument(pdfDocument_);
    pdfView_->setPageMode(QPdfView::PageMode::MultiPage);
    pdfView_->setDocumentMargins(QMargins(18, 18, 18, 18));
    layout->addWidget(pdfView_, 1);
    auto* footer = new QHBoxLayout();
    footer->setContentsMargins(14, 4, 14, 4);
    pdfStatus_->setObjectName("reviewPdfStatus");
    pdfStatus_->setTextFormat(Qt::PlainText);
    footer->addWidget(pdfStatus_, 1);
    retry_->setObjectName("reviewRetry");
    retry_->hide();
    footer->addWidget(retry_);
    layout->addLayout(footer);
    pages_->addWidget(pdfPanel);

    debounce_->setSingleShot(true);
    debounce_->setInterval(400);
    connect(debounce_, &QTimer::timeout, this, &ReviewPane::startPdf);
    connect(retry_, &QPushButton::clicked, this, &ReviewPane::schedulePdf);
    connect(compiler_, &LatexCompiler::ready, this, [this](const QByteArray& pdf) { finishPdf(pdf, {}); });
    connect(compiler_, &LatexCompiler::failed, this, [this](const QString& error) { finishPdf({}, error); });
}

ReviewPane::~ReviewPane()
{
    pdfView_->setDocument(nullptr);
    pdfDocument_->close();
}

void ReviewPane::setActive(bool active)
{
    active_ = active;
    setVisible(active);
    if (active) {
        noteChanged();
    } else {
        debounce_->stop();
    }
}

void ReviewPane::setView(View view)
{
    view_ = view;
    pages_->setCurrentIndex(view == View::Source ? 0 : 1);
    if (view == View::Source) {
        debounce_->stop();
    } else {
        desiredSource_.clear();
    }
    noteChanged();
}

void ReviewPane::setComparing(bool comparing)
{
    pdfView_->setZoomMode(comparing ? QPdfView::ZoomMode::FitToWidth : QPdfView::ZoomMode::FitInView);
}

void ReviewPane::noteChanged()
{
    if (!active_) {
        return;
    }
    if (view_ == View::Source) {
        updateSource();
    } else {
        const auto source = NoteStyles::toLatex(document_).toUtf8();
        if (source != desiredSource_) {
            desiredSource_ = source;
            schedulePdf();
        } else if (source != displayedSource_ && !compiler_->isRunning() && !retry_->isVisible()) {
            schedulePdf();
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

void ReviewPane::schedulePdf()
{
    retry_->hide();
    pdfStatus_->setToolTip({});
    if (desiredSource_ == displayedSource_) {
        debounce_->stop();
        pdfStatus_->setText(tr("共 %1 页").arg(pdfDocument_->pageCount()));
        return;
    }
    pdfStatus_->setText(pdfDocument_->pageCount() == 0 ? tr("正在编译 LaTeX…") : tr("正在更新 PDF…"));
    debounce_->start();
}

void ReviewPane::startPdf()
{
    if (compiler_->isRunning() || desiredSource_ == displayedSource_) {
        return;
    }
    compilingSource_ = desiredSource_;
    compiler_->compile(compilingSource_);
}

void ReviewPane::finishPdf(const QByteArray& pdf, const QString& error)
{
    if (!active_ || view_ != View::Pdf) {
        return;
    }
    // An older compilation may finish while a newer edit is waiting.
    if (compilingSource_ != desiredSource_) {
        if (!debounce_->isActive()) {
            schedulePdf();
        }
        return;
    }
    if (pdf.isEmpty()) {
        pdfStatus_->setText(tr("PDF 编译失败"));
        pdfStatus_->setToolTip(error);
        retry_->show();
        return;
    }

    auto* navigator = pdfView_->pageNavigator();
    const int page = qMax(0, navigator->currentPage());
    const QPointF location = navigator->currentLocation();
    pdfDocument_->close();
    pdfBuffer_.close();
    pdfBuffer_.setData(pdf);
    pdfBuffer_.open(QIODevice::ReadOnly);
    pdfDocument_->load(&pdfBuffer_);
    if (pdfDocument_->status() != QPdfDocument::Status::Ready || pdfDocument_->pageCount() < 1) {
        displayedSource_.clear();
        pdfStatus_->setText(tr("无法读取 PDF"));
        retry_->show();
        return;
    }
    navigator->jump(qMin(page, pdfDocument_->pageCount() - 1), location);
    displayedSource_ = compilingSource_;
    schedulePdf();
}

void ReviewPane::reset()
{
    sourceView_->clear();
    desiredSource_.clear();
    displayedSource_.clear();
    pdfDocument_->close();
    pdfBuffer_.close();
    pdfBuffer_.setData({});
    noteChanged();
}
