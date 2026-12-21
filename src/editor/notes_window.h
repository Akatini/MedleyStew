#pragma once

#include <QMainWindow>
#include <QString>
#include <memory>

class QButtonGroup;
class QCloseEvent;
class QLabel;
class PagedEditor;
class PaperView;
class ReviewPane;
class WordNote;

class NotesWindow final : public QMainWindow
{
public:
    explicit NotesWindow(QWidget* parent = nullptr);
    ~NotesWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void createNote();
    void openNote();
    bool saveNote(bool choosePath = false);
    void exportWord();
    void exportPdf();
    bool confirmClose();
    void finishLoad(const QString& path, const QString& name);
    void editHeadingStyle();
    void editLatex();
    void updateTitle();
    void updateCount();
    void updateStyleGallery();
    void updatePagePosition();

    PagedEditor* editor_;
    PaperView* paperView_ = nullptr;
    ReviewPane* reviewPane_ = nullptr;
    QButtonGroup* styleCards_ = nullptr;
    QLabel* editStatus_ = nullptr;
    QLabel* characterCount_ = nullptr;
    QLabel* pagePosition_ = nullptr;
    QString path_;
    QString name_;
    std::unique_ptr<WordNote> wordNote_;
};
