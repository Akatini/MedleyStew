#include "side_module_dock.h"

#include <QScrollArea>
#include <QVBoxLayout>

SideModuleDock::SideModuleDock(Side side, QWidget* parent) : QFrame(parent), side_(side)
{
    setObjectName(side == Side::Left ? "leftModuleDock" : "rightModuleDock");
    setFixedWidth(294);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(7, 7, 7, 7);
    outer->setSpacing(0);
    scroll_ = new QScrollArea(this);
    scroll_->setObjectName(side == Side::Left ? "leftModuleScroll" : "rightModuleScroll");
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    content_ = new QWidget(scroll_);
    modules_ = new QVBoxLayout(content_);
    modules_->setContentsMargins(0, 0, 0, 0);
    modules_->setSpacing(8);
    modules_->addStretch();
    scroll_->setWidget(content_);
    outer->addWidget(scroll_);
    hide();
}

SideModuleDock::Side SideModuleDock::side() const
{
    return side_;
}

bool SideModuleDock::contains(const QWidget* module) const
{
    return items_.contains(const_cast<QWidget*>(module));
}

void SideModuleDock::addModule(QWidget* module)
{
    if (!module || contains(module)) return;
    module->hide();
    module->setParent(content_);
    modules_->insertWidget(qMax(0, modules_->count() - 1), module);
    items_.append(module);
    module->setVisible(available_);
    setVisible(available_ && !items_.isEmpty());
}

void SideModuleDock::removeModule(QWidget* module)
{
    if (!module || !contains(module)) return;
    modules_->removeWidget(module);
    items_.removeOne(module);
    module->hide();
    module->setParent(nullptr);
    setVisible(available_ && !items_.isEmpty());
}

void SideModuleDock::setAvailable(bool available)
{
    if (available_ == available) return;
    available_ = available;
    setVisible(available_ && !items_.isEmpty());
    for (auto* module : items_) module->setVisible(available_);
}

void SideModuleDock::showModule(QWidget* module)
{
    if (!contains(module) || !available_) return;
    scroll_->ensureWidgetVisible(module);
}
