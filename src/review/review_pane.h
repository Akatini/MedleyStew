#pragma once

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
    enum class PageMode { SinglePage, Continuous };

    explicit ReviewPane(const QTextDocument& document, QWidget* parent = nullptr);
    ~ReviewPane() override;
    QWidget* pdfControls() const;

    void setActive(bool active);
    void setView(View view);
    void setPageMode(PageMode mode);
    void setComparing(bool comparing);
    void setEditorPaperScale(qreal scale);
    void setScrollSync(bool enabled);
    void followEditorScroll(int offset);
    void noteChanged();
    void noteSaved();
    void reset();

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
    void showPage(int page, bool startAtBottom = false);
    void updateZoomMode();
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
    View view_ = View::Source;
    PageMode pageMode_ = PageMode::SinglePage;
    bool active_ = false;
    bool comparing_ = false;
    bool scrollSync_ = false;
    qreal editorPaperScale_ = 1.0;
    int wheelTurnDelta_ = 0;
    int editorScroll_ = 0;
};
