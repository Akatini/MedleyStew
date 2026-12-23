#include "image_context_menu.h"
#include "image_size_controls.h"

#include <QEvent>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

ImageContextMenu::ImageContextMenu(const ImageSizeState& size, bool canUndo, bool canRedo, bool canSelectAll,
                                   QWidget* parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setObjectName(QStringLiteral("imageContextMenu"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_DeleteOnClose, true);
    setStyleSheet(QStringLiteral(R"css(
        QWidget#imageMenuPanel {
            background: #fffefa; border: 1px solid #b8c9c0; border-radius: 10px;
        }
        QLabel#imageMenuHead { font-size: 11px; color: #6e7d74; background: transparent; }
        QPushButton#moreImageSettings {
            border: 0; background: transparent; color: #285c4e; font-size: 11px;
            padding: 2px 6px; border-radius: 4px;
        }
        QPushButton#moreImageSettings:hover { background: #eaf1ec; }
        QFrame#menuSeparator { background: #e6ece8; border: 0; }
        QPushButton#menuAction { border: 0; background: transparent; }
        QPushButton:focus { outline: none; }
    )css"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    auto* panel = new QWidget(this);
    panel->setObjectName(QStringLiteral("imageMenuPanel"));
    panel->setAttribute(Qt::WA_StyledBackground, true);
    panel->setFixedWidth(278);
    root->addWidget(panel);

    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(0);

    auto* header = new QHBoxLayout;
    header->setContentsMargins(2, 1, 4, 4);
    header->setSpacing(4);
    auto* headLabel = new QLabel(tr("图片"), panel);
    headLabel->setObjectName(QStringLiteral("imageMenuHead"));
    moreButton_ = new QPushButton(tr("更多图片设置…"), panel);
    moreButton_->setObjectName(QStringLiteral("moreImageSettings"));
    moreButton_->setCursor(Qt::PointingHandCursor);
    moreButton_->setFocusPolicy(Qt::NoFocus);
    connect(moreButton_, &QPushButton::clicked, this, [this] {
        close();
        emit moreSettingsRequested();
    });
    header->addWidget(headLabel);
    header->addStretch();
    header->addWidget(moreButton_);
    layout->addLayout(header);

    sizeControls_ = new ImageSizeControls(panel);
    layout->addWidget(sizeControls_);
    connect(sizeControls_, &ImageSizeControls::widthCommitted, this, &ImageContextMenu::widthCommitted);
    connect(sizeControls_, &ImageSizeControls::heightCommitted, this, &ImageContextMenu::heightCommitted);

    const auto addSeparator = [&] {
        layout->addSpacing(5);
        auto* line = new QFrame(panel);
        line->setObjectName(QStringLiteral("menuSeparator"));
        line->setFixedHeight(1);
        layout->addWidget(line);
        layout->addSpacing(5);
    };
    addSeparator();
    undoButton_ = addActionRow(EditorMenuAction::Undo, panel);
    redoButton_ = addActionRow(EditorMenuAction::Redo, panel);
    addSeparator();
    addActionRow(EditorMenuAction::Cut, panel);
    addActionRow(EditorMenuAction::Copy, panel);
    addActionRow(EditorMenuAction::Paste, panel);
    addActionRow(EditorMenuAction::Delete, panel);
    addSeparator();
    auto* selectAll = addActionRow(EditorMenuAction::SelectAll, panel);

    undoButton_->setEnabled(canUndo);
    redoButton_->setEnabled(canRedo);
    selectAll->setEnabled(canSelectAll);
    setSizeState(size);
}

QPushButton* ImageContextMenu::addActionRow(EditorMenuAction action, QWidget* parent)
{
    auto* row = new EditorMenuActionRow(action, parent);
    connect(row, &QPushButton::clicked, this, [this, action] {
        emit editActionRequested(action);
        close();
    });
    if (auto* layout = qobject_cast<QVBoxLayout*>(parent->layout())) {
        layout->addWidget(row);
    }
    return row;
}

void ImageContextMenu::setSizeState(const ImageSizeState& state)
{
    sizeControls_->setState(state);
}

void ImageContextMenu::setHistoryState(bool canUndo, bool canRedo)
{
    undoButton_->setEnabled(canUndo);
    redoButton_->setEnabled(canRedo);
}

void ImageContextMenu::showAt(const QPoint& globalPos)
{
    layout()->activate();
    const QSize size = layout()->totalSizeHint();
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

void ImageContextMenu::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

bool ImageContextMenu::event(QEvent* event)
{
    if (event->type() == QEvent::WindowDeactivate) {
        close();
    }
    return QWidget::event(event);
}
