#pragma once

#include "document/inline_format.h"
#include "editor_menu_actions.h"

#include <QColor>
#include <QFont>
#include <QIcon>
#include <QPoint>
#include <QWidget>

class InlineColorPalette;
class QPushButton;
class QLabel;
class QTimer;
enum class TableOperation;

class InlineContextMenu final : public QWidget
{
    Q_OBJECT

public:
    InlineContextMenu(const InlineFormatState& state, bool canUndo, bool canRedo, bool canSelectAll,
                      bool inTable = false, QWidget* parent = nullptr);

    void setFormatState(const InlineFormatState& state);
    void setHistoryState(bool canUndo, bool canRedo);
    void showAt(const QPoint& globalPos);

signals:
    void inlinePropertyRequested(InlineProperty property);
    void textColorRequested(const QColor& color);
    void backgroundColorRequested(const QColor& color);
    void clearFormattingRequested();
    void editActionRequested(EditorMenuAction action);
    void tableOperationRequested(TableOperation operation);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    bool event(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void buildUi(bool canUndo, bool canRedo, bool canSelectAll, bool inTable);
    QPushButton* addToggleButton(const QString& text, InlineProperty property, const QFont& font);
    void openPalette(bool textColor, bool pin = false);
    void closePalette();
    void openTablePanel(bool pin = false);
    void closeTablePanel();
    void closeActiveSide();
    void closeHoverPanelsIfOutside();
    void updatePopupLayout(const QPoint& menuTopLeft);
    enum class SidePreference { Auto, Left, Right };
    QIcon chipIcon(bool background, const QColor& color) const;
    void updateButtonStyle(QWidget* widget);

    InlineFormatState state_;
    QWidget* menuPanel_ = nullptr;
    QWidget* activeSide_ = nullptr;
    SidePreference sidePreference_ = SidePreference::Auto;
    bool sidePinned_ = false;
    InlineColorPalette* palette_ = nullptr;
    QWidget* paletteColumn_ = nullptr;
    QWidget* tableColumn_ = nullptr;
    QPushButton* tableButton_ = nullptr;
    QWidget* tablePanel_ = nullptr;
    QTimer* hoverTimer_ = nullptr;
    QTimer* paletteSwitchTimer_ = nullptr;
    bool pendingPaletteTextColor_ = true;
    QPushButton* textColorButton_ = nullptr;
    QPushButton* backgroundButton_ = nullptr;
    QPushButton* clearButton_ = nullptr;
    QPushButton* boldButton_ = nullptr;
    QPushButton* italicButton_ = nullptr;
    QPushButton* underlineButton_ = nullptr;
    QPushButton* strikeButton_ = nullptr;
    QPushButton* superscriptButton_ = nullptr;
    QPushButton* subscriptButton_ = nullptr;
    QPushButton* undoButton_ = nullptr;
    QPushButton* redoButton_ = nullptr;
    QPushButton* cutButton_ = nullptr;
    QPushButton* copyButton_ = nullptr;
    QPushButton* pasteButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;
    QPushButton* selectAllButton_ = nullptr;
    bool paletteTextColor_ = true;
    QPoint anchor_;
};
