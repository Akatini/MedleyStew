#include "notes_window.h"

#include <QAction>
#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QStringDecoder>
#include <QTextCursor>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>

NotesWindow::NotesWindow(QWidget* parent)
    : QMainWindow(parent), editor_(new QPlainTextEdit(this))
{
    resize(1120, 760);
    setMinimumSize(560, 420);

    auto* frame = new QWidget(this);
    auto* layout = new QVBoxLayout(frame);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    setCentralWidget(frame);

    auto* header = new QWidget(frame);
    header->setObjectName("header");
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(26, 0, 26, 0);
    header->setFixedHeight(57);
    auto* brand = new QLabel("MedleyStew", header);
    brand->setObjectName("brand");
    documentName_ = new QLabel(header);
    documentName_->setObjectName("documentName");
    documentName_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    documentName_->setAlignment(Qt::AlignCenter);
    editStatus_ = new QLabel(header);
    editStatus_->setObjectName("editStatus");
    editStatus_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto* right = new QWidget(header);
    auto* rightLayout = new QHBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addWidget(editStatus_);
    const int headerEdgeWidth = qMax(brand->sizeHint().width(), 112);
    brand->setFixedWidth(headerEdgeWidth);
    right->setFixedWidth(headerEdgeWidth);
    headerLayout->addWidget(brand);
    headerLayout->addWidget(documentName_, 1);
    headerLayout->addWidget(right);
    layout->addWidget(header);

    auto* toolbar = new QWidget(frame);
    toolbar->setObjectName("noteCommands");
    toolbar->setFixedHeight(49);
    auto* commands = new QHBoxLayout(toolbar);
    commands->setContentsMargins(24, 0, 24, 0);
    commands->setSpacing(5);
    layout->addWidget(toolbar);

    auto addCommand = [this, toolbar, commands](const QString& label, const QKeySequence& shortcut,
                                                auto handler, const char* name = "") {
        auto* action = new QAction(label, this);
        action->setShortcut(shortcut);
        action->setToolTip(tr("%1（%2）").arg(label, shortcut.toString(QKeySequence::NativeText)));
        connect(action, &QAction::triggered, this, handler);
        addAction(action);
        auto* button = new QToolButton(toolbar);
        button->setObjectName(name);
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        button->setDefaultAction(action);
        commands->addWidget(button);
        return action;
    };
    addCommand(tr("新建"), QKeySequence::New, &NotesWindow::createNote);
    addCommand(tr("打开"), QKeySequence::Open, &NotesWindow::openNote);
    addCommand(tr("保存"), QKeySequence::Save, [this] { saveNote(); }, "saveButton");
    addCommand(tr("另存为"), QKeySequence::SaveAs, [this] { saveNote(true); });

    auto* divider = new QFrame(toolbar);
    divider->setObjectName("commandDivider");
    divider->setFixedSize(1, 19);
    commands->addSpacing(5);
    commands->addWidget(divider);
    commands->addSpacing(5);
    auto* undo = addCommand(tr("撤销"), QKeySequence::Undo, [this] { editor_->undo(); });
    auto* redo = addCommand(tr("重做"), QKeySequence::Redo, [this] { editor_->redo(); });
    commands->addStretch();
    undo->setEnabled(false);
    redo->setEnabled(false);
    connect(editor_, &QPlainTextEdit::undoAvailable, undo, &QAction::setEnabled);
    connect(editor_, &QPlainTextEdit::redoAvailable, redo, &QAction::setEnabled);
    connect(editor_->document(), &QTextDocument::modificationChanged, this, &NotesWindow::updateTitle);

    editor_->setObjectName("noteEditor");
    editor_->setAccessibleName(tr("笔记正文"));
    editor_->setPlaceholderText(tr("开始写作…"));
    editor_->setTabChangesFocus(false);
    editor_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    editor_->setFrameShape(QFrame::NoFrame);
    editor_->setMaximumWidth(730);
    auto* writingArea = new QWidget(frame);
    writingArea->setObjectName("writingArea");
    auto* writingLayout = new QHBoxLayout(writingArea);
    writingLayout->setContentsMargins(24, 28, 24, 18);
    writingLayout->addStretch();
    writingLayout->addWidget(editor_, 10);
    writingLayout->addStretch();
    layout->addWidget(writingArea, 1);

    auto* footer = new QWidget(frame);
    footer->setObjectName("footer");
    footer->setFixedHeight(34);
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(26, 0, 26, 0);
    characterCount_ = new QLabel(footer);
    footerLayout->addStretch();
    footerLayout->addWidget(characterCount_);
    layout->addWidget(footer);
    connect(editor_, &QPlainTextEdit::textChanged, this, &NotesWindow::updateCount);

    setStyleSheet(QStringLiteral(R"css(
        QWidget { font-family: "Segoe UI", "Microsoft YaHei UI"; color: #253431; }
        QWidget#header { background: #f8faf8; }
        QLabel#brand { color: #244940; font-size: 18px; font-weight: 700; }
        QLabel#documentName { font-size: 14px; font-weight: 600; }
        QLabel#editStatus { color: #506962; font-size: 12px; }
        QWidget#noteCommands {
            background: #f8faf8; border-top: 1px solid #e7ece8; border-bottom: 1px solid #e3e9e4;
        }
        QFrame#commandDivider { background: #dbe4de; }
        QToolButton {
            border: 1px solid transparent; border-radius: 6px; padding: 5px 11px;
            font-size: 13px; min-height: 18px;
        }
        QToolButton:hover { background: #eaf1ec; }
        QToolButton:pressed { background: #dce9e0; }
        QToolButton:focus { border: 1px solid #528475; }
        QToolButton:disabled { color: #88958f; }
        QToolButton#saveButton { background: #285c4e; color: #ffffff; }
        QToolButton#saveButton:hover { background: #336c5d; }
        QToolButton#saveButton:pressed { background: #214d42; }
        QWidget#writingArea { background: #fffefa; }
        QPlainTextEdit#noteEditor {
            background: #fffefa; border: 0; color: #202a27;
            font-family: "Microsoft YaHei UI", "Segoe UI"; font-size: 17px;
            selection-background-color: #d8eae0; selection-color: #17352b;
        }
        QScrollBar:vertical { background: #fffefa; width: 11px; margin: 0 2px; }
        QScrollBar::handle:vertical { background: #cbd8d0; border-radius: 3px; min-height: 24px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
        QWidget#footer { background: #f8faf8; border-top: 1px solid #e3e9e4; }
        QWidget#footer QLabel { color: #506962; font-size: 12px; }
        QMessageBox { background: #f8faf8; }
        QMessageBox QLabel { background: transparent; color: #253431; font-size: 14px; }
        QMessageBox QPushButton {
            background: #ffffff; color: #253431; border: 1px solid #c9d7cf;
            border-radius: 6px; padding: 5px 12px; min-width: 60px; min-height: 22px;
            font-size: 13px;
        }
        QMessageBox QPushButton:hover { background: #eaf1ec; }
        QMessageBox QPushButton:focus { border-color: #528475; }
        QMessageBox QPushButton:default {
            background: #285c4e; color: #ffffff; border-color: #285c4e;
        }
        QMessageBox QPushButton:default:hover { background: #336c5d; }
        QMessageBox QPushButton:default:focus { border-color: #528475; }
    )css"));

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
    QMessageBox prompt(QMessageBox::Question, tr("保存更改"), {},
                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    prompt.setTextFormat(Qt::PlainText);
    prompt.setText(tr("要保存「%1」中的更改吗？").arg(name_));
    prompt.button(QMessageBox::Save)->setText(tr("保存"));
    prompt.button(QMessageBox::Discard)->setText(tr("不保存"));
    prompt.button(QMessageBox::Cancel)->setText(tr("取消"));
    prompt.setDefaultButton(QMessageBox::Save);
    prompt.setEscapeButton(QMessageBox::Cancel);
    const int choice = prompt.exec();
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
    updateCount();
    editor_->setFocus();
}

void NotesWindow::updateTitle()
{
    setWindowTitle(tr("%1[*] · MedleyStew").arg(name_));
    const bool modified = editor_->document()->isModified();
    setWindowModified(modified);
    documentName_->setText(name_);
    documentName_->setToolTip(path_.isEmpty() ? name_ : path_);
    editStatus_->setText(modified ? tr("有未保存更改") : path_.isEmpty() ? QString{} : tr("已保存"));
}

void NotesWindow::updateCount()
{
    const auto characters = editor_->toPlainText().toUcs4();
    qsizetype count = 0;
    for (const auto character : characters) {
        count += !QChar::isSpace(character);
    }
    characterCount_->setText(tr("%1 字符").arg(count));
}

void NotesWindow::closeEvent(QCloseEvent* event)
{
    event->setAccepted(confirmClose());
}
