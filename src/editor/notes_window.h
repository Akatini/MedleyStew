#pragma once

#include <QList>
#include <QMainWindow>
#include <QString>
#include <memory>

class QButtonGroup;
class QCloseEvent;
class QGridLayout;
class QLabel;
class LatexSourceEditor;
class QMenu;
class PagedEditor;
class PaperView;
class QPushButton;
class ReviewPane;
class WordNote;

class NotesWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit NotesWindow(QWidget* parent = nullptr);
    ~NotesWindow() override;

signals:
    void editorModeChanged();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void createNote();
    void openNote();
    bool saveNote(bool choosePath = false);
    void exportWord();
    void exportPdf();
    bool confirmClose();
    void finishLoad(const QString& path, const QString& name, const QString* rawSource = nullptr);
    void editStyle(int id);
    QPushButton* createStyleCard(QWidget* parent, const QString& label, bool numbered = false);
    void switchEditor(bool source);
    void setEditorMode(bool source);
    bool applySourceToPage();
    bool isNoteModified() const;
    QString sourceText() const;
    QString latexForOutput() const;
    void focusEditor();
    void applySelectedStyle(int id);
    void updateTitle();
    void updateCount();
    void updateStyleGallery();
    void updatePagePosition();

    PagedEditor* editor_;
    LatexSourceEditor* sourceEditor_ = nullptr;
    PaperView* paperView_ = nullptr;
    ReviewPane* reviewPane_ = nullptr;
    QButtonGroup* styleCards_ = nullptr;
    QMenu* styleMenu_ = nullptr;
    QGridLayout* styleGrid_ = nullptr;
    QList<QPushButton*> compactStyleCards_;
    QList<int> visibleStyleIds_;
    QPushButton* pageModeButton_ = nullptr;
    QPushButton* sourceModeButton_ = nullptr;
    QLabel* characterCount_ = nullptr;
    QLabel* pagePosition_ = nullptr;
    QString path_;
    QString name_;
    // Source text already represented by the page document.
    QString sourceBase_;
    bool sourceMode_ = false;
    bool previewOpen_ = false;
    std::unique_ptr<WordNote> wordNote_;
};
