#pragma once

#include "document/project_files.h"
#include "editor/page_navigation.h"
#include "editor/view_zoom.h"
#include "latex/latex_compiler.h"

#include <QWidget>

#include <memory>

class QLabel;
class PagedEditor;
class QPdfView;
class QPushButton;
class QSpinBox;
class QTextDocument;
class QTimer;

class ReviewPane final : public QWidget
{
    Q_OBJECT

public:
    ReviewPane(const PagedEditor& editor, const QTextDocument& sourceDocument, QWidget* parent = nullptr);
    ~ReviewPane() override;
    QWidget* pdfControls() const;

    void setActive(bool active);
    void setSourceEditing(bool enabled, bool scrollSync);
    void setSourceLine(int line);
    void setSourceZoom(int steps);
    void setPageMode(PageMode mode);
    void setComparing(bool comparing);
    void setEditorPageInfo(int page, int count);
    void setEditorViewport(qreal fitScale, qreal scale, const QPoint& offset, int visibleHeight, int zoomSteps);
    void setScrollSync(bool enabled);
    void changeZoom(int steps);
    void noteChanged();
    void noteSaved();
    void addResource(const QString& path, const QByteArray& data);
    void reset(const ProjectFiles& resources, const QString& entry);

signals:
    void editorZoomRequested(int steps);
    void editorPanRequested(int pixels);
    void editorPageRequested(int page, bool startAtBottom);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct PdfSnapshot;

    void refresh(bool immediate);
    void schedulePdf(int delay = 250);
    void startPdf();
    bool acceptResult();
    void finishPdf(const QByteArray& pdf, const QMap<int, int>& sourcePages);
    void syncPreviewPosition();
    QSize pdfPageSize(int page) const;
    int pdfPageTop(int page) const;
    int currentPage() const;
    bool controlsEditorPage() const;
    int navigationPage() const;
    void showPage(int page, bool startAtBottom = false);
    void updateZoomMode();
    void updatePageControls();

    const PagedEditor& editor_;
    const QTextDocument& document_;
    const QTextDocument& sourceDocument_;
    QPdfView* pdfView_;
    QWidget* pdfControls_;
    QLabel* pdfStatus_;
    QPushButton* retry_;
    QPushButton* previousPage_;
    QSpinBox* pageNumber_;
    QPushButton* nextPage_;
    QLabel* pageIndicator_;
    LatexCompiler* compiler_;
    QTimer* debounce_;
    std::unique_ptr<PdfSnapshot> shownPdf_;
    QByteArray desiredSource_;
    QByteArray compilingSource_;
    QByteArray displayedSource_;
    ProjectFiles resources_;
    QString entry_ = QStringLiteral("main.tex");
    PageMode pageMode_ = PageMode::Continuous;
    bool active_ = false;
    bool comparing_ = false;
    bool scrollSync_ = true;
    bool sourceEditing_ = false;
    int sourceLine_ = 1;
    qreal editorFitScale_ = 1.0;
    qreal editorPaperScale_ = 1.0;
    int editorVisibleHeight_ = 0;
    int pdfZoomSteps_ = 0;
    int sourceZoomSteps_ = 0;
    int wheelTurnDelta_ = 0;
    int editorPage_ = 0;
    int editorPageCount_ = 1;
    QPoint editorOffset_;
    ViewZoom::WheelInput wheelInput_;
};
