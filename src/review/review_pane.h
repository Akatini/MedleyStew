#pragma once

#include "editor/page_navigation.h"
#include "editor/view_zoom.h"
#include "latex/latex_compiler.h"

#include <QList>
#include <QWidget>

#include <memory>

class QLabel;
class QPdfView;
class QPlainTextEdit;
class QPushButton;
class QStackedLayout;
class QSpinBox;
class QTextDocument;
class QTimer;

class ReviewPane final : public QWidget
{
    Q_OBJECT

public:
    enum class View { Source, Pdf };

    explicit ReviewPane(const QTextDocument& document, QWidget* parent = nullptr);
    ~ReviewPane() override;
    QWidget* pdfControls() const;

    void setActive(bool active);
    void setView(View view);
    void setPageMode(PageMode mode);
    void setComparing(bool comparing);
    void setEditorPageInfo(int page, int count);
    void setEditorViewport(qreal fitScale, qreal scale, const QPoint& offset, int visibleHeight, int zoomSteps);
    void setScrollSync(bool enabled);
    void changeZoom(int steps);
    void noteChanged();
    void noteSaved();
    void reset();

signals:
    void editorZoomRequested(int steps);
    void editorPanRequested(int pixels);
    void editorPageRequested(int page, bool startAtBottom);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct PdfSnapshot;

    void updateSource();
    void refresh(bool immediate);
    void schedulePdf(int delay = 250);
    void startPdf();
    bool acceptResult();
    void finishPdf(const QByteArray& pdf);
    void syncPreviewPosition();
    QSize pdfPageSize(int page) const;
    int pdfPageTop(int page) const;
    int currentPage() const;
    bool controlsEditorPage() const;
    int navigationPage() const;
    void showPage(int page, bool startAtBottom = false);
    void updateZoomMode();
    void updateSourceZoom();
    void updatePageControls();

    const QTextDocument& document_;
    QPlainTextEdit* sourceView_;
    QPdfView* pdfView_;
    QWidget* pdfControls_;
    QLabel* pdfStatus_;
    QPushButton* retry_;
    QPushButton* previousPage_;
    QSpinBox* pageNumber_;
    QPushButton* nextPage_;
    QLabel* pageIndicator_;
    QStackedLayout* pages_;
    LatexCompiler* compiler_;
    QTimer* debounce_;
    std::unique_ptr<PdfSnapshot> shownPdf_;
    QList<int> paragraphLines_;
    QByteArray desiredSource_;
    QByteArray compilingSource_;
    QByteArray displayedSource_;
    View view_ = View::Pdf;
    PageMode pageMode_ = PageMode::Continuous;
    bool active_ = false;
    bool comparing_ = false;
    bool scrollSync_ = true;
    qreal editorFitScale_ = 1.0;
    qreal editorPaperScale_ = 1.0;
    int editorVisibleHeight_ = 0;
    int editorZoomSteps_ = 0;
    int pdfZoomSteps_ = 0;
    int sourceZoomSteps_ = 0;
    int appliedSourceZoom_ = 0;
    int wheelTurnDelta_ = 0;
    int editorPage_ = 0;
    int editorPageCount_ = 1;
    QPoint editorOffset_;
    ViewZoom::WheelInput wheelInput_;
};
