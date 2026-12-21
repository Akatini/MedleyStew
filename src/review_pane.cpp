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
      prepare_(new QPushButton(tr("准备排版资源"), this)),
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
    prepare_->setObjectName("reviewRetry");
    prepare_->setToolTip(tr("首次使用时下载 LaTeX 排版所需的资源"));
    prepare_->hide();
    footer->addWidget(prepare_);
    layout->addLayout(footer);
    pages_->addWidget(pdfPanel);

    debounce_->setSingleShot(true);
    connect(debounce_, &QTimer::timeout, this, &ReviewPane::startPdf);
    connect(retry_, &QPushButton::clicked, this, [this] { schedulePdf(0); });
    connect(prepare_, &QPushButton::clicked, this, &ReviewPane::prepareResources);
    connect(compiler_, &LatexCompiler::ready, this, &ReviewPane::finishPdf);
    connect(compiler_, &LatexCompiler::failed, this, [this](LatexCompiler::Error error, const QString& details) {
        const bool wasPreparing = preparing_;
        if (!acceptResult()) {
            return;
        }
        const bool missing = error == LatexCompiler::Error::MissingResources;
        const bool timedOut = error == LatexCompiler::Error::TimedOut;
        if (wasPreparing) {
            pdfStatus_->setText(timedOut ? tr("准备资源超时，请检查网络") : tr("无法准备排版资源"));
        } else if (missing) {
            pdfStatus_->setText(tr("本机缺少 LaTeX 排版资源"));
        } else {
            pdfStatus_->setText(timedOut ? tr("PDF 排版超时") : tr("PDF 编译失败"));
        }
        pdfStatus_->setToolTip(details);
        retry_->show();
        prepare_->setVisible(missing || timedOut || wasPreparing);
    });
    connect(compiler_, &LatexCompiler::cancelled, this, [this] {
        const bool cancelledPreparation = preparationCancelled_;
        preparationCancelled_ = false;
        preparing_ = false;
        prepare_->setText(tr("准备排版资源"));
        if (active_ && view_ == View::Pdf) {
            if (cancelledPreparation) {
                pdfStatus_->setText(tr("已取消准备资源"));
                retry_->show();
                prepare_->show();
            } else {
                schedulePdf(0);
            }
        }
    });
}

ReviewPane::~ReviewPane()
{
    pdfView_->setDocument(nullptr);
    pdfDocument_->close();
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

void ReviewPane::setComparing(bool comparing)
{
    pdfView_->setZoomMode(comparing ? QPdfView::ZoomMode::FitToWidth : QPdfView::ZoomMode::FitInView);
}

void ReviewPane::noteChanged()
{
    refresh(false);
}

void ReviewPane::refresh(bool immediate)
{
    if (!active_) {
        return;
    }
    if (view_ == View::Source) {
        updateSource();
    } else {
        const auto source = NoteStyles::toLatex(document_).toUtf8();
        if (source != desiredSource_ || immediate) {
            desiredSource_ = source;
            if (!preparing_) {
                schedulePdf(immediate ? 0 : 250);
            }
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
    prepare_->hide();
    pdfStatus_->setToolTip({});
    if (desiredSource_ == displayedSource_) {
        debounce_->stop();
        pdfStatus_->setText(tr("共 %1 页").arg(pdfDocument_->pageCount()));
        return;
    }
    pdfStatus_->setText(pdfDocument_->pageCount() == 0 ? tr("正在编译 LaTeX…") : tr("正在更新 PDF…"));
    debounce_->start(delay);
}

void ReviewPane::startPdf()
{
    if (desiredSource_ == displayedSource_) {
        return;
    }
    if (compiler_->isRunning()) {
        if (!preparing_ && compilingSource_ != desiredSource_) {
            compiler_->cancel();
        }
        return;
    }
    compilingSource_ = desiredSource_;
    compiler_->compile(compilingSource_, LatexCompiler::Job::Preview);
}

void ReviewPane::prepareResources()
{
    if (preparing_) {
        preparationCancelled_ = true;
        compiler_->cancel();
        return;
    }
    if (compiler_->isRunning()) {
        return;
    }
    debounce_->stop();
    preparing_ = true;
    retry_->hide();
    prepare_->setText(tr("取消准备"));
    pdfStatus_->setText(tr("正在下载 LaTeX 排版资源…"));
    pdfStatus_->setToolTip({});
    compilingSource_ = desiredSource_;
    compiler_->compile(compilingSource_, LatexCompiler::Job::PrepareResources);
}

bool ReviewPane::acceptResult()
{
    preparing_ = false;
    prepare_->setText(tr("准备排版资源"));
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
    refresh(true);
}
