#include "tool_pane.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QIcon dragGripIcon()
{
    QPixmap pixmap(36, 36);
    pixmap.setDevicePixelRatio(2.0);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#60736a"));
    for (int y : {4, 9, 14}) {
        for (int x : {6, 12}) {
            painter.drawEllipse(QPointF(x, y), 1.45, 1.45);
        }
    }
    return QIcon(pixmap);
}

}

ToolPane::ToolPane(const QString& moduleId, const QString& title, QWidget* parent)
    : QFrame(parent), moduleId_(moduleId)
{
    setFrameShape(QFrame::StyledPanel);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout;
    header->setSpacing(10);
    auto* heading = new QLabel(title, this);
    heading->setObjectName("toolPaneTitle");
    dragHandle_ = new QToolButton(this);
    dragHandle_->setObjectName("toolPaneDragHandle");
    dragHandle_->setIcon(dragGripIcon());
    dragHandle_->setIconSize(QSize(18, 18));
    dragHandle_->setFixedSize(30, 30);
    dragHandle_->setCursor(Qt::OpenHandCursor);
    dragHandle_->setToolTip(tr("按住拖动可停靠或调整顺序；点击打开模块菜单"));
    dragHandle_->setAccessibleName(tr("拖动工具窗格"));
    dragHandle_->installEventFilter(this);
    header->addWidget(heading);
    header->addStretch();
    header->addWidget(dragHandle_);
    layout->addLayout(header);

    content_ = new QVBoxLayout;
    content_->setContentsMargins(0, 0, 0, 0);
    content_->setSpacing(8);
    layout->addLayout(content_, 1);
}

QString ToolPane::moduleId() const
{
    return moduleId_;
}

bool ToolPane::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == dragHandle_) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton) {
                pressed_ = true;
                dragging_ = false;
                pressGlobal_ = mouse->globalPosition().toPoint();
                dragHandle_->setCursor(Qt::ClosedHandCursor);
                dragHandle_->grabMouse();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && pressed_) {
            auto* mouse = static_cast<QMouseEvent*>(event);
            const QPoint current = mouse->globalPosition().toPoint();
            if (!dragging_
                && (current - pressGlobal_).manhattanLength() >= QApplication::startDragDistance()) {
                dragging_ = true;
                emit dragStarted(pressGlobal_);
            }
            if (dragging_) emit dragMoved(current);
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease && pressed_) {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton) {
                const bool wasDragging = dragging_;
                pressed_ = false;
                dragging_ = false;
                dragHandle_->releaseMouse();
                dragHandle_->setCursor(Qt::OpenHandCursor);
                if (wasDragging) {
                    emit dragFinished(mouse->globalPosition().toPoint());
                } else {
                    emit menuRequested(pressGlobal_);
                }
                return true;
            }
        }
    }
    return QFrame::eventFilter(watched, event);
}

QVBoxLayout* ToolPane::contentLayout() const
{
    return content_;
}
