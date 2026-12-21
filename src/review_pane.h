#pragma once

#include <QBuffer>
#include <QWidget>

class QLabel;
class QPdfDocument;
class QPdfView;
class QPlainTextEdit;
class QPushButton;
class QStackedLayout;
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
    void noteChanged();
    void reset();

private:
    void updateSource();
    void refresh(bool immediate);
    void schedulePdf(int delay = 250);
    void startPdf();
    void prepareResources();
    bool acceptResult();
    void finishPdf(const QByteArray& pdf);

    const QTextDocument& document_;
    QPlainTextEdit* sourceView_;
    QPdfDocument* pdfDocument_;
    QPdfView* pdfView_;
    QLabel* pdfStatus_;
    QPushButton* retry_;
    QPushButton* prepare_;
    QStackedLayout* pages_;
    LatexCompiler* compiler_;
    QTimer* debounce_;
    QBuffer pdfBuffer_;
    QByteArray desiredSource_;
    QByteArray compilingSource_;
    QByteArray displayedSource_;
    View view_ = View::Source;
    bool active_ = false;
    bool preparing_ = false;
    bool preparationCancelled_ = false;
};
