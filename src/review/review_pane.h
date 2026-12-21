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

    explicit ReviewPane(const QTextDocument& document, QWidget* parent = nullptr);
    ~ReviewPane() override;

    void setActive(bool active);
    void setView(View view);
    void setComparing(bool comparing);
    void followEditorPage(int page);
    void noteChanged(int paragraph);
    void noteSaved();
    void reset();

private:
    void updateSource();
    void refresh(bool immediate);
    void schedulePdf(int delay = 250);
    void startPdf();
    bool acceptResult();
    void finishPdf(const QByteArray& pdf, const QList<int>& sourcePages);
    void showPage(int page);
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
    QStackedLayout* pages_;
    LatexCompiler* compiler_;
    QTimer* debounce_;
    std::unique_ptr<PdfSnapshot> shownPdf_;
    QList<int> paragraphLines_;
    QByteArray desiredSource_;
    QByteArray compilingSource_;
    QByteArray displayedSource_;
    View view_ = View::Source;
    bool active_ = false;
    int editorPage_ = 1;
    int editedParagraph_ = -1;
    int compilingParagraph_ = -1;
};
