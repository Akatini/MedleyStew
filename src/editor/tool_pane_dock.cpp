#include "tool_pane_dock.h"
#include "tool_pane.h"

#include <QScrollArea>
#include <QVBoxLayout>

ToolPaneDock::ToolPaneDock(Side side, QWidget* parent) : QFrame(parent), side_(side)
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
    panesLayout_ = new QVBoxLayout(content_);
    panesLayout_->setContentsMargins(0, 0, 0, 0);
    panesLayout_->setSpacing(8);
    panesLayout_->addStretch();
    scroll_->setWidget(content_);
    outer->addWidget(scroll_);
    hide();
}

ToolPaneDock::Side ToolPaneDock::side() const
{
    return side_;
}

bool ToolPaneDock::contains(const ToolPane* pane) const
{
    return panes_.contains(const_cast<ToolPane*>(pane));
}

void ToolPaneDock::addPane(ToolPane* pane)
{
    if (!pane || contains(pane)) return;
    pane->hide();
    pane->setParent(content_);
    panesLayout_->insertWidget(qMax(0, panesLayout_->count() - 1), pane);
    panes_.append(pane);
    pane->setVisible(available_);
    setVisible(available_ && !panes_.isEmpty());
}

void ToolPaneDock::removePane(ToolPane* pane)
{
    if (!pane || !contains(pane)) return;
    panesLayout_->removeWidget(pane);
    panes_.removeOne(pane);
    pane->hide();
    pane->setParent(nullptr);
    setVisible(available_ && !panes_.isEmpty());
}

void ToolPaneDock::setAvailable(bool available)
{
    available_ = available;
    setVisible(available_ && !panes_.isEmpty());
    for (auto* pane : panes_) pane->setVisible(available_);
}

void ToolPaneDock::showPane(ToolPane* pane)
{
    if (!contains(pane) || !available_) return;
    scroll_->ensureWidgetVisible(pane);
}
