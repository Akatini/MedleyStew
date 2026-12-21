#pragma once

#include <QMainWindow>
#include <QString>

class QCloseEvent;
class QComboBox;
class QLabel;
class QTextEdit;

class NotesWindow final : public QMainWindow
{
public:
    explicit NotesWindow(QWidget* parent = nullptr);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void createNote();
    void openNote();
    bool saveNote(bool choosePath = false);
    void exportPdf();
    bool confirmClose();
    void finishLoad(const QString& path, const QString& name);
    void editHeadingStyle();
    void editLatex();
    void updateTitle();
    void updateCount();
    void updateStyleSelector();

    QTextEdit* editor_;
    QComboBox* styleSelector_ = nullptr;
    QLabel* editStatus_ = nullptr;
    QLabel* characterCount_ = nullptr;
    QString path_;
    QString name_;
};
