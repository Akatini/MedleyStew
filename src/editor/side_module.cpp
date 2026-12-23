#include "side_module.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QIcon modulePlacementIcon(bool docked)
{
    QPixmap pixmap(20, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor("#60736a"), 1.3));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(2.5, 3.0, 15, 14), 2, 2);
    painter.drawLine(11.5, 3.5, 11.5, 16.5);
    painter.setBrush(QColor("#dce9e1"));
    painter.drawRect(QRectF(12.2, 4.0, 4.5, 12));
    if (docked) {
        painter.drawLine(16, 10, 6, 10);
        painter.drawLine(6, 10, 9, 7);
        painter.drawLine(6, 10, 9, 13);
    } else {
        painter.drawLine(4, 10, 15, 10);
        painter.drawLine(15, 10, 12, 7);
        painter.drawLine(15, 10, 12, 13);
    }
    return QIcon(pixmap);
}

}

SideModule::SideModule(const QString& title, QWidget* parent) : QFrame(parent)
{
    setFrameShape(QFrame::StyledPanel);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout;
    header->setSpacing(6);
    auto* heading = new QLabel(title, this);
    heading->setObjectName("sideModuleTitle");
    placement_ = new QToolButton(this);
    placement_->setObjectName("sideModulePlacement");
    placement_->setFixedSize(28, 28);
    placementMenu_ = new QToolButton(this);
    placementMenu_->setObjectName("sideModulePlacementMenu");
    placementMenu_->setFixedSize(18, 28);
    placementMenu_->setArrowType(Qt::DownArrow);
    auto* placementMenu = new QMenu(placementMenu_);
    auto* left = placementMenu->addAction(tr("放到左侧模块区"));
    auto* right = placementMenu->addAction(tr("放到右侧模块区"));
    left->setCheckable(true);
    right->setCheckable(true);
    placementMenu_->setMenu(placementMenu);
    placementMenu_->setPopupMode(QToolButton::InstantPopup);
    auto* close = new QToolButton(this);
    close->setObjectName("sideModuleClose");
    close->setText(QStringLiteral("×"));
    close->setFixedSize(28, 28);
    close->setToolTip(tr("关闭模块"));
    close->setAccessibleName(tr("关闭模块"));
    header->addWidget(heading);
    header->addStretch();
    header->addWidget(placement_);
    header->addWidget(placementMenu_);
    header->addWidget(close);
    layout->addLayout(header);
    connect(placement_, &QToolButton::clicked, this, &SideModule::placementToggleRequested);
    connect(left, &QAction::triggered, this, [this] { emit placementSideRequested(1); });
    connect(right, &QAction::triggered, this, [this] { emit placementSideRequested(2); });
    connect(close, &QToolButton::clicked, this, &SideModule::closeRequested);

    content_ = new QVBoxLayout;
    content_->setContentsMargins(0, 0, 0, 0);
    content_->setSpacing(8);
    layout->addLayout(content_, 1);
}

void SideModule::setDockedSide(int side)
{
    dockedSide_ = side >= 1 && side <= 2 ? side : 0;
    placement_->setIcon(modulePlacementIcon(dockedSide_ != 0));
    placement_->setToolTip(dockedSide_ == 0
        ? placementAvailable_ ? tr("放到右侧模块区，或点箭头选择侧栏") : tr("仅编辑单页模式下可放入侧栏")
        : tr("移回下拉面板"));
    placement_->setAccessibleName(dockedSide_ == 0 ? tr("放入侧边模块区") : tr("移回浮层"));
    placementMenu_->setArrowType(dockedSide_ == 0 ? Qt::DownArrow : Qt::LeftArrow);
    const auto actions = placementMenu_->menu()->actions();
    for (auto* action : actions) action->setEnabled(dockedSide_ != 0 || placementAvailable_);
    actions.at(0)->setChecked(dockedSide_ == 1);
    actions.at(1)->setChecked(dockedSide_ == 2);
}

void SideModule::setPlacementAvailable(bool available)
{
    placementAvailable_ = available;
    placement_->setEnabled(dockedSide_ != 0 || available);
    placementMenu_->setEnabled(available);
    setDockedSide(dockedSide_);
}

QVBoxLayout* SideModule::contentLayout() const
{
    return content_;
}
