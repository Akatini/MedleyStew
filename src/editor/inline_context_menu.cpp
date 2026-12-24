#include "inline_context_menu.h"
#include "inline_color_palette.h"
#include "document/table_edit.h"

#include <QCursor>
#include <QEvent>
#include <QFont>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QScreen>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>


InlineContextMenu::InlineContextMenu(const InlineFormatState& state, bool canUndo, bool canRedo, bool canSelectAll,
                                     bool inTable, QWidget* parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint), state_(state)
{
    setObjectName(QStringLiteral("inlineContextMenu"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_DeleteOnClose, true);
    setStyleSheet(QStringLiteral(R"css(
        QWidget#inlineMenuPanel {
            background: #fffefa; border: 1px solid #b8c9c0; border-radius: 10px;
        }
        QWidget#inlineContextMenu { background: transparent; }
        QWidget#tablePanel {
            background: #fffefa; border: 1px solid #b8c9c0; border-radius: 10px;
        }
        QLabel#tablePanelTitle { font-size: 11px; color: #6e7d74; padding: 0 4px 4px; background: transparent; }
        QPushButton#tableOperationsEntry {
            border: 0; border-radius: 5px; background: transparent; color: #253431;
            font-size: 13px; text-align: left; padding: 0 8px;
        }
        QPushButton#tableOperationsEntry:hover { background: #eaf1ec; }
        QPushButton#tableOperationsEntry[open="true"] { background: #e2eee7; color: #285c4e; }
        QPushButton#tableOperationRow {
            border: 0; border-radius: 5px; background: transparent; color: #253431;
            font-size: 13px; text-align: left; padding: 0 8px;
        }
        QPushButton#tableOperationRow:hover { background: #eaf1ec; }
        QPushButton#tableOperationRow:disabled { color: #a8b4ad; background: transparent; }
        QLabel#formatHeadLabel { font-size: 11px; color: #6e7d74; background: transparent; }
        QPushButton#clearOverride {
            border: 0; background: transparent; color: #285c4e; font-size: 11px;
            padding: 2px 6px; border-radius: 4px;
        }
        QPushButton#clearOverride:hover { background: #eaf1ec; }
        QPushButton#clearOverride:disabled { color: #a8b4ad; }
        QPushButton#formatToggle {
            border: 1px solid transparent; border-radius: 6px;
            background: transparent; color: #34443d; padding: 0;
        }
        QPushButton#formatToggle:hover { background: #eaf1ec; }
        QPushButton#formatToggle:checked {
            background: #e2eee7; border-color: #c9dcd2; color: #285c4e;
        }
        QPushButton#formatToggle[mixed="true"] {
            background: #edf4ef; border-color: #c9dcd2; color: #4d7b6b;
            border-bottom: 2px solid #4d7b6b;
        }
        QPushButton#formatToggle:disabled {
            color: #a8b4ad; background: transparent; border-color: transparent;
        }
        QPushButton#colorChip {
            border: 1px solid transparent; border-radius: 6px; background: transparent;
            color: #34443d; font-size: 12px; padding: 0 6px; text-align: left;
        }
        QPushButton#colorChip:hover { background: #eaf1ec; }
        QPushButton#colorChip[open="true"] {
            background: #e2eee7; border-color: #c9dcd2; color: #285c4e;
        }
        QPushButton#colorChip:disabled {
            color: #a8b4ad; background: transparent; border-color: transparent;
        }
        QFrame#menuSeparator { background: #e6ece8; border: 0; }
        QPushButton#menuAction { border: 0; background: transparent; }
        QPushButton:focus { outline: none; }
    )css"));
    buildUi(canUndo, canRedo, canSelectAll, inTable);
    hoverTimer_ = new QTimer(this);
    hoverTimer_->setSingleShot(true);
    hoverTimer_->setInterval(140);
    connect(hoverTimer_, &QTimer::timeout, this, &InlineContextMenu::closeHoverPanelsIfOutside);
    paletteSwitchTimer_ = new QTimer(this);
    paletteSwitchTimer_->setSingleShot(true);
    paletteSwitchTimer_->setInterval(300);
    connect(paletteSwitchTimer_, &QTimer::timeout, this, [this] {
        QWidget* trigger = pendingPaletteTextColor_ ? textColorButton_ : backgroundButton_;
        const QPoint cursor = QCursor::pos();
        const bool onTrigger = trigger && trigger->isVisible()
            && trigger->rect().contains(trigger->mapFromGlobal(cursor));
        if (onTrigger && state_.hasSelection) {
            openPalette(pendingPaletteTextColor_);
        }
    });
    for (QWidget* widget : {static_cast<QWidget*>(palette_), tablePanel_}) {
        if (widget) widget->installEventFilter(this);
    }
    menuPanel_->installEventFilter(this);
    for (auto* widget : menuPanel_->findChildren<QWidget*>()) {
        widget->installEventFilter(this);
    }
    setFormatState(state_);
}

void InlineContextMenu::buildUi(bool canUndo, bool canRedo, bool canSelectAll, bool inTable)
{
    paletteColumn_ = new QWidget(this);
    auto* paletteLayout = new QVBoxLayout(paletteColumn_);
    paletteLayout->setContentsMargins(0, 0, 0, 0);
    paletteLayout->setSpacing(0);
    paletteLayout->addSpacing(64);
    palette_ = new InlineColorPalette(paletteColumn_);
    paletteLayout->addWidget(palette_);
    paletteLayout->addStretch();
    paletteColumn_->hide();
    if (inTable) {
        tableColumn_ = new QWidget(this);
        auto* tableColumnLayout = new QVBoxLayout(tableColumn_);
        tableColumnLayout->setContentsMargins(0, 0, 0, 0);
        tableColumnLayout->setSpacing(0);
        tableColumnLayout->addSpacing(64);
        auto* tablePanel = new QWidget(tableColumn_);
        tablePanel->setObjectName(QStringLiteral("tablePanel"));
        tablePanel_ = tablePanel;
        tablePanel->setAttribute(Qt::WA_StyledBackground, true);
        tablePanel->setFixedWidth(190);
        auto* tablePanelLayout = new QVBoxLayout(tablePanel);
        tablePanelLayout->setContentsMargins(4, 4, 4, 4);
        tablePanelLayout->setSpacing(1);
        const auto addTableOperation = [&](const QString& label, TableOperation operation, bool separator = false) {
            if (separator) {
                auto* line = new QFrame(tablePanel);
                line->setObjectName(QStringLiteral("menuSeparator"));
                line->setFixedHeight(1);
                tablePanelLayout->addSpacing(3);
                tablePanelLayout->addWidget(line);
                tablePanelLayout->addSpacing(3);
            }
            auto* row = new QPushButton(label, tablePanel);
            row->setObjectName(QStringLiteral("tableOperationRow"));
            row->setFixedHeight(30);
            row->setCursor(Qt::PointingHandCursor);
            row->setFocusPolicy(Qt::NoFocus);
            connect(row, &QPushButton::clicked, this, [this, operation] {
                emit tableOperationRequested(operation);
                close();
            });
            tablePanelLayout->addWidget(row);
        };
        addTableOperation(tr("在上方插入行"), TableOperation::InsertRowAbove);
        addTableOperation(tr("在下方插入行"), TableOperation::InsertRowBelow);
        addTableOperation(tr("在左侧插入列"), TableOperation::InsertColumnLeft);
        addTableOperation(tr("在右侧插入列"), TableOperation::InsertColumnRight);
        addTableOperation(tr("删除当前行"), TableOperation::DeleteRow, true);
        addTableOperation(tr("删除当前列"), TableOperation::DeleteColumn);
        addTableOperation(tr("合并单元格"), TableOperation::MergeCells, true);
        addTableOperation(tr("拆分单元格"), TableOperation::SplitCell);
        addTableOperation(tr("段落（上方）"), TableOperation::InsertParagraphAbove, true);
        addTableOperation(tr("段落（下方）"), TableOperation::InsertParagraphBelow);
        tableColumnLayout->addWidget(tablePanel);
        tableColumnLayout->addStretch();
        tableColumn_->hide();
    }
    connect(palette_, &InlineColorPalette::colorSelected, this, [this](const QColor& color) {
        if (paletteTextColor_) emit textColorRequested(color);
        else emit backgroundColorRequested(color);
        close();
    });
    connect(palette_, &InlineColorPalette::inheritRequested, this, [this] {
        if (paletteTextColor_) emit textColorRequested(QColor());
        else emit backgroundColorRequested(QColor());
        close();
    });
    connect(palette_, &InlineColorPalette::dismissRequested, this, &InlineContextMenu::closePalette);

    auto* menuPanel = new QWidget(this);
    menuPanel_ = menuPanel;
    menuPanel->setObjectName(QStringLiteral("inlineMenuPanel"));
    menuPanel->setAttribute(Qt::WA_StyledBackground, true);
    menuPanel->setFixedWidth(278);

    auto* layout = new QVBoxLayout(menuPanel);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(0);

    auto* header = new QHBoxLayout;
    header->setContentsMargins(2, 1, 4, 4);
    header->setSpacing(4);
    auto* headLabel = new QLabel(tr("行内格式"), menuPanel);
    headLabel->setObjectName(QStringLiteral("formatHeadLabel"));
    clearButton_ = new QPushButton(tr("清除局部格式"), menuPanel);
    clearButton_->setObjectName(QStringLiteral("clearOverride"));
    clearButton_->setCursor(Qt::PointingHandCursor);
    clearButton_->setFocusPolicy(Qt::NoFocus);
    connect(clearButton_, &QPushButton::clicked, this, &InlineContextMenu::clearFormattingRequested);
    header->addWidget(headLabel);
    header->addStretch();
    header->addWidget(clearButton_);
    layout->addLayout(header);
    layout->addSpacing(3);

    auto* toggles = new QHBoxLayout;
    toggles->setContentsMargins(2, 0, 2, 4);
    toggles->setSpacing(3);
    QFont boldFont = font();
    boldFont.setPixelSize(15);
    boldFont.setBold(true);
    QFont italicFont = font();
    italicFont.setPixelSize(16);
    italicFont.setItalic(true);
    QFont underlineFont = font();
    underlineFont.setPixelSize(15);
    underlineFont.setUnderline(true);
    QFont strikeFont = font();
    strikeFont.setPixelSize(15);
    strikeFont.setStrikeOut(true);
    QFont verticalFont = font();
    verticalFont.setPixelSize(14);
    boldButton_ = addToggleButton(QStringLiteral("B"), InlineProperty::Bold, boldFont);
    italicButton_ = addToggleButton(QStringLiteral("I"), InlineProperty::Italic, italicFont);
    underlineButton_ = addToggleButton(QStringLiteral("U"), InlineProperty::Underline, underlineFont);
    strikeButton_ = addToggleButton(QStringLiteral("S"), InlineProperty::Strike, strikeFont);
    superscriptButton_ = addToggleButton(QStringLiteral("x²"), InlineProperty::Superscript, verticalFont);
    subscriptButton_ = addToggleButton(QStringLiteral("x₂"), InlineProperty::Subscript, verticalFont);
    boldButton_->setToolTip(tr("加粗"));
    italicButton_->setToolTip(tr("斜体"));
    underlineButton_->setToolTip(tr("下划线"));
    strikeButton_->setToolTip(tr("删除线"));
    superscriptButton_->setToolTip(tr("上标"));
    subscriptButton_->setToolTip(tr("下标"));
    for (auto* button : {boldButton_, italicButton_, underlineButton_, strikeButton_, superscriptButton_, subscriptButton_}) {
        toggles->addWidget(button);
    }
    layout->addLayout(toggles);

    auto* colorRow = new QHBoxLayout;
    colorRow->setContentsMargins(2, 2, 2, 1);
    colorRow->setSpacing(4);
    textColorButton_ = new QPushButton(tr("文字颜色 ▾"), menuPanel);
    textColorButton_->setObjectName(QStringLiteral("colorChip"));
    textColorButton_->setFixedHeight(32);
    textColorButton_->setIconSize(QSize(42, 20));
    textColorButton_->setCursor(Qt::PointingHandCursor);
    textColorButton_->setFocusPolicy(Qt::NoFocus);
    textColorButton_->setToolTip(tr("文字颜色"));
    backgroundButton_ = new QPushButton(tr("背景高亮 ▾"), menuPanel);
    backgroundButton_->setObjectName(QStringLiteral("colorChip"));
    backgroundButton_->setFixedHeight(32);
    backgroundButton_->setIconSize(QSize(42, 20));
    backgroundButton_->setCursor(Qt::PointingHandCursor);
    backgroundButton_->setFocusPolicy(Qt::NoFocus);
    backgroundButton_->setToolTip(tr("背景高亮"));
    connect(textColorButton_, &QPushButton::clicked, this, [this] {
        if (paletteColumn_->isVisible() && paletteTextColor_ && sidePinned_) {
            closePalette();
            return;
        }
        openPalette(true, true);
    });
    connect(backgroundButton_, &QPushButton::clicked, this, [this] {
        if (paletteColumn_->isVisible() && !paletteTextColor_ && sidePinned_) {
            closePalette();
            return;
        }
        openPalette(false, true);
    });
    colorRow->addWidget(textColorButton_, 1);
    colorRow->addWidget(backgroundButton_, 1);
    layout->addLayout(colorRow);

    if (inTable) {
        layout->addSpacing(2);
        tableButton_ = new QPushButton(tr("表格操作  ▸"), menuPanel);
        tableButton_->setObjectName(QStringLiteral("tableOperationsEntry"));
        tableButton_->setFixedHeight(30);
        tableButton_->setCursor(Qt::PointingHandCursor);
        tableButton_->setFocusPolicy(Qt::NoFocus);
        connect(tableButton_, &QPushButton::clicked, this, [this] {
            if (tableColumn_ && tableColumn_->isVisible() && sidePinned_) {
                closeTablePanel();
                return;
            }
            openTablePanel(true);
        });
        layout->addWidget(tableButton_);
    }

    const auto addSeparator = [&] {
        layout->addSpacing(5);
        auto* line = new QFrame(menuPanel);
        line->setObjectName(QStringLiteral("menuSeparator"));
        line->setFixedHeight(1);
        layout->addWidget(line);
        layout->addSpacing(5);
    };
    addSeparator();
    const auto addAction = [&](EditorMenuAction action) {
        auto* row = new EditorMenuActionRow(action, menuPanel);
        connect(row, &QPushButton::clicked, this, [this, action] {
            emit editActionRequested(action);
            close();
        });
        layout->addWidget(row);
        return row;
    };
    undoButton_ = addAction(EditorMenuAction::Undo);
    redoButton_ = addAction(EditorMenuAction::Redo);
    addSeparator();
    cutButton_ = addAction(EditorMenuAction::Cut);
    copyButton_ = addAction(EditorMenuAction::Copy);
    pasteButton_ = addAction(EditorMenuAction::Paste);
    deleteButton_ = addAction(EditorMenuAction::Delete);
    addSeparator();
    selectAllButton_ = addAction(EditorMenuAction::SelectAll);

    undoButton_->setEnabled(canUndo);
    redoButton_->setEnabled(canRedo);
    selectAllButton_->setEnabled(canSelectAll);
}

QPushButton* InlineContextMenu::addToggleButton(const QString& text, InlineProperty property, const QFont& font)
{
    auto* button = new QPushButton(text, this);
    button->setObjectName(QStringLiteral("formatToggle"));
    button->setFixedSize(34, 30);
    button->setCheckable(true);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::PointingHandCursor);
    button->setFont(font);
    connect(button, &QPushButton::clicked, this, [this, property] {
        emit inlinePropertyRequested(property);
    });
    return button;
}

QIcon InlineContextMenu::chipIcon(bool background, const QColor& color) const
{
    QPixmap pixmap(42, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QColor(QStringLiteral("#34443d")));
    if (!background) {
        QFont glyphFont = font();
        glyphFont.setPixelSize(15);
        glyphFont.setBold(true);
        painter.setFont(glyphFont);
        painter.drawText(QRect(1, 0, 17, 16), Qt::AlignCenter, QStringLiteral("A"));
        const QRectF bar(3, 16, 13, 3);
        if (color.isValid()) {
            painter.setPen(QPen(QColor(QStringLiteral("#c7d5cc")), 1));
            painter.setBrush(color);
            painter.drawRoundedRect(bar, 1, 1);
        } else {
            painter.setPen(QPen(QColor(QStringLiteral("#c7d5cc")), 1));
            painter.setBrush(QColor(QStringLiteral("#ffffff")));
            painter.drawRoundedRect(bar, 1, 1);
            painter.setPen(QPen(QColor(QStringLiteral("#b8564d")), 1.2));
            painter.drawLine(QPointF(3.5, 18.5), QPointF(15.5, 16.5));
        }
    } else {
        painter.setPen(QPen(QColor(QStringLiteral("#4b5d55")), 1.5, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(4, 3.5), QPointF(15, 3.5));
        const QRectF marker(3, 5, 14, 11);
        if (color.isValid()) {
            painter.setPen(QPen(QColor(QStringLiteral("#c7d5cc")), 1));
            painter.setBrush(color);
            painter.drawRoundedRect(marker, 2, 2);
        } else {
            painter.setPen(QPen(QColor(QStringLiteral("#c7d5cc")), 1));
            painter.setBrush(QColor(QStringLiteral("#ffffff")));
            painter.drawRoundedRect(marker, 2, 2);
            painter.setPen(QPen(QColor(QStringLiteral("#b8564d")), 1.2));
            painter.drawLine(QPointF(4.5, 15.0), QPointF(15.5, 6.0));
        }
    }
    const QRectF swatch(24, 4, 13, 13);
    painter.setPen(QPen(QColor(QStringLiteral("#c7d5cc")), 1));
    if (color.isValid()) {
        painter.setBrush(color);
        painter.drawRoundedRect(swatch, 3, 3);
    } else {
        painter.setBrush(QColor(QStringLiteral("#ffffff")));
        painter.drawRoundedRect(swatch, 3, 3);
        painter.setPen(QPen(QColor(QStringLiteral("#b8564d")), 1.3));
        painter.drawLine(QPointF(25.5, 15.5), QPointF(35.5, 5.5));
    }
    return QIcon(pixmap);
}

void InlineContextMenu::setFormatState(const InlineFormatState& state)
{
    state_ = state;
    const auto setToggle = [&](QPushButton* button, InlineFormatState::Toggle toggle) {
        if (!button) return;
        button->setChecked(toggle == InlineFormatState::Toggle::On);
        button->setProperty("mixed", toggle == InlineFormatState::Toggle::Mixed);
        button->setEnabled(state.hasSelection);
        updateButtonStyle(button);
    };
    setToggle(boldButton_, state.bold);
    setToggle(italicButton_, state.italic);
    setToggle(underlineButton_, state.underline);
    setToggle(strikeButton_, state.strike);
    const auto setVertical = [&](QPushButton* button, bool checked, bool mixed) {
        button->setChecked(checked);
        button->setProperty("mixed", mixed);
        button->setEnabled(state.hasSelection);
        updateButtonStyle(button);
    };
    setVertical(superscriptButton_, state.vertical == InlineFormatState::Vertical::Superscript,
                state.vertical == InlineFormatState::Vertical::Mixed);
    setVertical(subscriptButton_, state.vertical == InlineFormatState::Vertical::Subscript,
                state.vertical == InlineFormatState::Vertical::Mixed);

    clearButton_->setEnabled(state.hasSelection && state.hasOverride);
    textColorButton_->setEnabled(state.hasSelection);
    backgroundButton_->setEnabled(state.hasSelection);
    textColorButton_->setIcon(chipIcon(false, state.color));
    backgroundButton_->setIcon(chipIcon(true, state.background));
    cutButton_->setEnabled(state.hasSelection);
    copyButton_->setEnabled(state.hasSelection);
    deleteButton_->setEnabled(state.hasSelection);
    if (paletteColumn_->isVisible()) {
        palette_->setCurrentColor(paletteTextColor_ ? state.color : state.background);
    }
}

void InlineContextMenu::setHistoryState(bool canUndo, bool canRedo)
{
    undoButton_->setEnabled(canUndo);
    redoButton_->setEnabled(canRedo);
}

void InlineContextMenu::showAt(const QPoint& globalPos)
{
    anchor_ = globalPos;
    activeSide_ = nullptr;
    if (paletteSwitchTimer_) paletteSwitchTimer_->stop();
    if (paletteColumn_) paletteColumn_->hide();
    if (tableColumn_) tableColumn_->hide();
    menuPanel_->layout()->activate();
    menuPanel_->resize(menuPanel_->sizeHint());
    const QSize size = menuPanel_->size();
    menuPanel_->move(0, 0);
    resize(size);
    QRect target(globalPos, size);
    const QScreen* screen = QGuiApplication::screenAt(globalPos);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (screen) {
        const QRect available = screen->availableGeometry();
        target.moveLeft(qBound(available.left(), target.left(),
            qMax(available.left(), available.right() + 1 - target.width())));
        target.moveTop(qBound(available.top(), target.top(),
            qMax(available.top(), available.bottom() + 1 - target.height())));
    }
    move(target.topLeft());
    show();
    raise();
    activateWindow();
    setFocus();
}

void InlineContextMenu::openPalette(bool textColor, bool pin)
{
    if (!state_.hasSelection) {
        return;
    }
    if (paletteColumn_->isVisible() && paletteTextColor_ == textColor) {
        if (pin) {
            sidePinned_ = true;
            if (paletteSwitchTimer_) paletteSwitchTimer_->stop();
            if (hoverTimer_) hoverTimer_->stop();
        }
        return;
    }
    const QPoint menuTopLeft = menuPanel_->mapToGlobal(QPoint(0, 0));
    if (paletteSwitchTimer_) paletteSwitchTimer_->stop();
    if (hoverTimer_) hoverTimer_->stop();
    sidePinned_ = pin;
    if (tableColumn_ && tableColumn_->isVisible()) {
        tableColumn_->hide();
        tableButton_->setProperty("open", false);
        updateButtonStyle(tableButton_);
    }
    const bool paletteWasVisible = paletteColumn_->isVisible();
    paletteTextColor_ = textColor;
    if (!paletteWasVisible) {
        sidePreference_ = textColor ? SidePreference::Left : SidePreference::Right;
    }
    palette_->setTarget(textColor ? InlineColorPalette::Target::TextColor : InlineColorPalette::Target::Background);
    palette_->setCurrentColor(textColor ? state_.color : state_.background);
    activeSide_ = paletteColumn_;
    textColorButton_->setProperty("open", textColor);
    backgroundButton_->setProperty("open", !textColor);
    updateButtonStyle(textColorButton_);
    updateButtonStyle(backgroundButton_);
    updatePopupLayout(menuTopLeft);
}

void InlineContextMenu::closePalette()
{
    if (!paletteColumn_->isVisible()) {
        return;
    }
    const QPoint menuTopLeft = menuPanel_->mapToGlobal(QPoint(0, 0));
    if (paletteSwitchTimer_) paletteSwitchTimer_->stop();
    paletteColumn_->hide();
    if (activeSide_ == paletteColumn_) activeSide_ = nullptr;
    sidePinned_ = false;
    sidePreference_ = SidePreference::Auto;
    textColorButton_->setProperty("open", false);
    backgroundButton_->setProperty("open", false);
    updateButtonStyle(textColorButton_);
    updateButtonStyle(backgroundButton_);
    updatePopupLayout(menuTopLeft);
}

void InlineContextMenu::openTablePanel(bool pin)
{
    if (!tableColumn_) return;
    if (tableColumn_->isVisible()) {
        if (pin) {
            sidePinned_ = true;
            if (hoverTimer_) hoverTimer_->stop();
        }
        return;
    }
    const QPoint menuTopLeft = menuPanel_->mapToGlobal(QPoint(0, 0));
    if (paletteSwitchTimer_) paletteSwitchTimer_->stop();
    if (hoverTimer_) hoverTimer_->stop();
    sidePinned_ = pin;
    if (paletteColumn_->isVisible()) {
        paletteColumn_->hide();
        textColorButton_->setProperty("open", false);
        backgroundButton_->setProperty("open", false);
        updateButtonStyle(textColorButton_);
        updateButtonStyle(backgroundButton_);
    }
    activeSide_ = tableColumn_;
    sidePreference_ = SidePreference::Auto;
    tableButton_->setProperty("open", true);
    updateButtonStyle(tableButton_);
    updatePopupLayout(menuTopLeft);
}

void InlineContextMenu::closeTablePanel()
{
    if (!tableColumn_ || !tableColumn_->isVisible()) return;
    const QPoint menuTopLeft = menuPanel_->mapToGlobal(QPoint(0, 0));
    tableColumn_->hide();
    if (activeSide_ == tableColumn_) activeSide_ = nullptr;
    sidePinned_ = false;
    tableButton_->setProperty("open", false);
    updateButtonStyle(tableButton_);
    updatePopupLayout(menuTopLeft);
}

void InlineContextMenu::closeActiveSide()
{
    if (paletteColumn_ && paletteColumn_->isVisible()) closePalette();
    if (tableColumn_ && tableColumn_->isVisible()) closeTablePanel();
}

void InlineContextMenu::closeHoverPanelsIfOutside()
{
    if (sidePinned_) return;
    const QPoint cursor = QCursor::pos();
    const auto inside = [&](QWidget* widget) {
        return widget && widget->isVisible() && widget->rect().contains(widget->mapFromGlobal(cursor));
    };
    if (paletteColumn_ && paletteColumn_->isVisible()) {
        if (!inside(palette_) && !inside(textColorButton_) && !inside(backgroundButton_)) {
            if (paletteSwitchTimer_) paletteSwitchTimer_->stop();
            closePalette();
        }
    }
    if (tableColumn_ && tableColumn_->isVisible()) {
        if (!inside(tablePanel_) && !inside(tableButton_)) {
            closeTablePanel();
        }
    }
}

void InlineContextMenu::updatePopupLayout(const QPoint& menuTopLeft)
{
    if (!menuPanel_) return;
    setUpdatesEnabled(false);
    if (paletteColumn_ && paletteColumn_->isVisible() && activeSide_ != paletteColumn_) {
        paletteColumn_->hide();
    }
    if (tableColumn_ && tableColumn_->isVisible() && activeSide_ != tableColumn_) {
        tableColumn_->hide();
    }
    menuPanel_->layout()->activate();
    menuPanel_->resize(menuPanel_->sizeHint());
    const QSize menuSize = menuPanel_->size();
    QWidget* side = activeSide_;
    QSize sideSize;
    if (side) {
        if (side->layout()) side->layout()->activate();
        side->resize(side->sizeHint());
        sideSize = side->size();
    }
    const QScreen* screen = QGuiApplication::screenAt(menuTopLeft);
    if (!screen) screen = QGuiApplication::primaryScreen();
    const QRect available = screen ? screen->availableGeometry()
                                   : QRect(menuTopLeft - QPoint(2000, 2000), QSize(4000, 4000));
    constexpr int gap = 8;
    bool placeLeft = true;
    if (side) {
        const int leftSpace = menuTopLeft.x() - available.left();
        const int rightSpace = available.right() + 1 - (menuTopLeft.x() + menuSize.width());
        const int needed = sideSize.width() + gap;
        const bool leftFits = leftSpace >= needed;
        const bool rightFits = rightSpace >= needed;
        if (sidePreference_ == SidePreference::Left && leftFits) {
            placeLeft = true;
        } else if (sidePreference_ == SidePreference::Right && rightFits) {
            placeLeft = false;
        } else {
            placeLeft = leftFits || (!rightFits && leftSpace >= rightSpace);
        }
    }
    QSize total = menuSize;
    int menuX = 0;
    if (side) {
        menuX = placeLeft ? sideSize.width() + gap : 0;
        const int sideX = placeLeft ? 0 : menuSize.width() + gap;
        menuPanel_->move(menuX, 0);
        side->move(sideX, 0);
        total.setWidth(menuSize.width() + gap + sideSize.width());
        total.setHeight(qMax(menuSize.height(), sideSize.height()));
    } else {
        menuPanel_->move(0, 0);
    }
    QRect target(menuTopLeft - QPoint(menuX, 0), total);
    if (screen) {
        const QRect bounds = available;
        target.moveLeft(qBound(bounds.left(), target.left(),
            qMax(bounds.left(), bounds.right() + 1 - target.width())));
        target.moveTop(qBound(bounds.top(), target.top(),
            qMax(bounds.top(), bounds.bottom() + 1 - target.height())));
    }
    setGeometry(target);
    if (side) {
        side->show();
        side->raise();
    }
    menuPanel_->raise();
    setUpdatesEnabled(true);
    repaint();
}

void InlineContextMenu::updateButtonStyle(QWidget* widget)
{
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

bool InlineContextMenu::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        auto* widget = qobject_cast<QWidget*>(watched);
        if (widget && menuPanel_ && (widget == menuPanel_ || menuPanel_->isAncestorOf(widget))) {
            if (widget != textColorButton_ && widget != backgroundButton_ && widget != tableButton_) {
                closeActiveSide();
            }
        }
        return QWidget::eventFilter(watched, event);
    }
    if (event->type() == QEvent::Enter) {
        if (sidePinned_) {
            if (hoverTimer_) hoverTimer_->stop();
            return QWidget::eventFilter(watched, event);
        }
        if (watched == textColorButton_) {
            if (state_.hasSelection) {
                if (paletteColumn_->isVisible() && !paletteTextColor_) {
                    pendingPaletteTextColor_ = true;
                    if (paletteSwitchTimer_) paletteSwitchTimer_->start();
                } else {
                    if (paletteSwitchTimer_) paletteSwitchTimer_->stop();
                    openPalette(true);
                }
            }
        } else if (watched == backgroundButton_) {
            if (state_.hasSelection) {
                if (paletteColumn_->isVisible() && paletteTextColor_) {
                    pendingPaletteTextColor_ = false;
                    if (paletteSwitchTimer_) paletteSwitchTimer_->start();
                } else {
                    if (paletteSwitchTimer_) paletteSwitchTimer_->stop();
                    openPalette(false);
                }
            }
        } else if (watched == tableButton_) {
            if (paletteSwitchTimer_) paletteSwitchTimer_->stop();
            openTablePanel();
        }
        if (hoverTimer_) hoverTimer_->stop();
    } else if (event->type() == QEvent::Leave) {
        if (sidePinned_) {
            return QWidget::eventFilter(watched, event);
        }
        if ((watched == textColorButton_ || watched == backgroundButton_) && paletteSwitchTimer_) {
            paletteSwitchTimer_->stop();
        }
        if (hoverTimer_) hoverTimer_->start();
    }
    return QWidget::eventFilter(watched, event);
}

void InlineContextMenu::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

bool InlineContextMenu::event(QEvent* event)
{
    if (event->type() == QEvent::WindowDeactivate) {
        close();
    }
    return QWidget::event(event);
}
