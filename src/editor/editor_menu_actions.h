#pragma once

#include <QPushButton>
#include <QString>

enum class EditorMenuAction {
    Undo,
    Redo,
    Cut,
    Copy,
    Paste,
    Delete,
    SelectAll,
};

QString editorMenuActionLabel(EditorMenuAction action);
QString editorMenuActionShortcut(EditorMenuAction action);

class EditorMenuActionRow final : public QPushButton
{
public:
    explicit EditorMenuActionRow(EditorMenuAction action, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QPixmap icon_;
    QString label_;
    QString shortcut_;
};
