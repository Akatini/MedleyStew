#pragma once

#include <QMainWindow>
#include <QString>

class QCloseEvent;
class QLabel;
class QPlainTextEdit;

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
    bool confirmClose();
    void loadNote(const QString& text, const QString& path, const QString& name);
    void updateTitle();
    void updateCount();

    QPlainTextEdit* editor_;
    QLabel* documentName_ = nullptr;
    QLabel* editStatus_ = nullptr;
    QLabel* characterCount_ = nullptr;
    QString path_;
    QString name_;
};
