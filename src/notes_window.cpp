#include "notes_window.h"

#include <QAction>
#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeySequence>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QStringDecoder>
#include <QTextCursor>
#include <QTextDocument>
#include <QToolBar>

NotesWindow::NotesWindow(QWidget* parent)
    : QMainWindow(parent), editor_(new QPlainTextEdit(this))
{
    resize(1120, 770);
    setMinimumSize(560, 420);

    editor_->setObjectName("noteEditor");
    editor_->setAccessibleName(tr("笔记正文"));
    editor_->setPlaceholderText(tr("开始写作…"));
    editor_->setTabChangesFocus(false);
    setCentralWidget(editor_);

    auto* toolbar = addToolBar(tr("笔记"));
    toolbar->setMovable(false);
    auto addCommand = [this, toolbar](const QString& label, const QKeySequence& shortcut, auto handler) {
        auto* action = toolbar->addAction(label, this, handler);
        action->setShortcut(shortcut);
        return action;
    };
    addCommand(tr("新建"), QKeySequence::New, &NotesWindow::createNote);
    addCommand(tr("打开"), QKeySequence::Open, &NotesWindow::openNote);
    addCommand(tr("保存"), QKeySequence::Save, [this] { saveNote(); });
    addCommand(tr("另存为"), QKeySequence::SaveAs, [this] { saveNote(true); });

    toolbar->addSeparator();
    auto* undo = addCommand(tr("撤销"), QKeySequence::Undo, [this] { editor_->undo(); });
    auto* redo = addCommand(tr("重做"), QKeySequence::Redo, [this] { editor_->redo(); });
    undo->setEnabled(false);
    redo->setEnabled(false);
    connect(editor_, &QPlainTextEdit::undoAvailable, undo, &QAction::setEnabled);
    connect(editor_, &QPlainTextEdit::redoAvailable, redo, &QAction::setEnabled);
    connect(editor_->document(), &QTextDocument::modificationChanged, this, &NotesWindow::updateTitle);

    QFile example(":/example.txt");
    if (example.open(QIODevice::ReadOnly)) {
        loadNote(QString::fromUtf8(example.readAll()), {}, tr("文档归档记录"));
    } else {
        loadNote({}, {}, tr("未命名笔记"));
    }
}

void NotesWindow::createNote()
{
    if (confirmClose()) {
        loadNote({}, {}, tr("未命名笔记"));
    }
}

void NotesWindow::openNote()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("打开笔记"), path_, tr("文本笔记 (*.txt)"));
    if (path.isEmpty() || !confirmClose()) {
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("无法打开笔记"), file.errorString());
        return;
    }
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        QMessageBox::warning(this, tr("无法打开笔记"), file.errorString());
        return;
    }
    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
    const QString text = decoder.decode(bytes);
    if (decoder.hasError()) {
        QMessageBox::warning(this, tr("无法打开笔记"), tr("请选择 UTF-8 编码的文本文件。"));
        return;
    }

    loadNote(text, path, QFileInfo(path).completeBaseName());
}

bool NotesWindow::saveNote(bool choosePath)
{
    QString path = path_;
    if (choosePath || path.isEmpty()) {
        path = QFileDialog::getSaveFileName(this, tr("保存笔记"),
                                           path_.isEmpty() ? name_ + ".txt" : path_,
                                           tr("文本笔记 (*.txt)"));
        if (path.isEmpty()) {
            return false;
        }
        if (QFileInfo(path).suffix().isEmpty()) {
            path += ".txt";
        }
    }

    QSaveFile file(path);
    const QByteArray bytes = editor_->toPlainText().toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        QMessageBox::warning(this, tr("无法保存笔记"), file.errorString());
        return false;
    }

    path_ = path;
    name_ = QFileInfo(path).completeBaseName();
    editor_->document()->setModified(false);
    updateTitle();
    return true;
}

bool NotesWindow::confirmClose()
{
    if (!editor_->document()->isModified()) {
        return true;
    }
    const auto choice = QMessageBox::question(this, tr("保存更改"),
                                               tr("要保存「%1」中的更改吗？").arg(name_),
                                               QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                               QMessageBox::Save);
    return choice == QMessageBox::Discard || (choice == QMessageBox::Save && saveNote());
}

void NotesWindow::loadNote(const QString& text, const QString& path, const QString& name)
{
    path_ = path;
    name_ = name;
    editor_->setPlainText(text);
    editor_->moveCursor(QTextCursor::Start);
    editor_->document()->setModified(false);
    updateTitle();
    editor_->setFocus();
}

void NotesWindow::updateTitle()
{
    setWindowTitle(tr("%1[*] · MedleyStew").arg(name_));
    setWindowModified(editor_->document()->isModified());
}

void NotesWindow::closeEvent(QCloseEvent* event)
{
    event->setAccepted(confirmClose());
}
