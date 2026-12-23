#pragma once

#include "document/image_size.h"
#include "editor_menu_actions.h"

#include <QPoint>
#include <QWidget>

class ImageSizeControls;
class QPushButton;

class ImageContextMenu final : public QWidget
{
    Q_OBJECT

public:
    ImageContextMenu(const ImageSizeState& size, bool canUndo, bool canRedo, bool canSelectAll,
                     QWidget* parent = nullptr);

    void setSizeState(const ImageSizeState& state);
    void setHistoryState(bool canUndo, bool canRedo);
    void showAt(const QPoint& globalPos);

signals:
    void widthCommitted(double centimetres, bool lockRatio);
    void heightCommitted(double centimetres, bool lockRatio);
    void moreSettingsRequested();
    void editActionRequested(EditorMenuAction action);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    bool event(QEvent* event) override;

private:
    QPushButton* addActionRow(EditorMenuAction action, QWidget* parent);
    ImageSizeControls* sizeControls_ = nullptr;
    QPushButton* moreButton_ = nullptr;
    QPushButton* undoButton_ = nullptr;
    QPushButton* redoButton_ = nullptr;
};
