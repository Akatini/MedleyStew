#pragma once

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
class LatexCompiler;

class ReviewPane final : public QWidget
{
public:
    enum class View { Source, Pdf };
    enum class PageMode { SinglePage, Continuous };

    explicit ReviewPane(const QTextDocument& document, QWidget* parent = nullptr);
    ~ReviewPane() override;

    void setActive(bool active);
    void setView(View view);
    void setPageMode(PageMode mode);
    void setComparing(bool comparing);
    void followEditorPage(int page);
    void noteChanged(int paragraph);
    void noteSaved();
    void reset();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void updateSource();
    void refresh(bool immediate);
    void schedulePdf(int delay = 250);
    void startPdf();
    bool acceptResult();
    void finishPdf(const QByteArray& pdf, const QList<int>& sourcePages);
    int currentPage() const;
    void showPage(int page, bool startAtBottom = false);
    void updateZoomMode();
    void updatePageControls();

    struct PdfSnapshot;

    const QTextDocument& document_;
    QPlainTextEdit* sourceView_;
    QPdfView* pdfView_;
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
    int wheelTurnDelta_ = 0;
    int editorPage_ = 1;
    int editedParagraph_ = -1;
    int compilingParagraph_ = -1;
};
