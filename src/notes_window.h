#pragma once

#include <QMainWindow>
#include <QString>

class QCloseEvent;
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

    QPlainTextEdit* editor_;
    QString path_;
    QString name_;
};
