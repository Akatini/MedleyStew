#include "tool_pane_dock.h"
#include "tool_pane.h"

#include <QHBoxLayout>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

ToolPaneDock::ToolPaneDock(Side side, QWidget* parent) : QFrame(parent), side_(side)
{
    setObjectName(side == Side::Left ? "leftModuleDock" : "rightModuleDock");
    setFixedWidth(294);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(7, 5, 7, 7);
    outer->setSpacing(4);
    auto* header = new QHBoxLayout;
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(0);
    auto* collapse = new QToolButton(this);
    collapse->setObjectName(QStringLiteral("moduleDockCollapse"));
    collapse->setText(side == Side::Left ? QStringLiteral("‹") : QStringLiteral("›"));
    collapse->setToolTip(side == Side::Left ? tr("收起左侧模块栏") : tr("收起右侧模块栏"));
    collapse->setAccessibleName(collapse->toolTip());
    collapse->setCursor(Qt::PointingHandCursor);
    collapse->setFocusPolicy(Qt::NoFocus);
    collapse->setFixedSize(22, 18);
    if (side == Side::Left) {
        header->addStretch();
        header->addWidget(collapse);
    } else {
        header->addWidget(collapse);
        header->addStretch();
    }
    outer->addLayout(header);
    connect(collapse, &QToolButton::clicked, this, [this] { setExpanded(false); });
    scroll_ = new QScrollArea(this);
    scroll_->setObjectName(side == Side::Left ? "leftModuleScroll" : "rightModuleScroll");
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    content_ = new QWidget(scroll_);
    panesLayout_ = new QVBoxLayout(content_);
    panesLayout_->setContentsMargins(0, 0, 0, 0);
    panesLayout_->setSpacing(8);
    panesLayout_->addStretch();
    scroll_->setWidget(content_);
    outer->addWidget(scroll_);
    dropIndicator_ = new QFrame(content_);
    dropIndicator_->setObjectName(QStringLiteral("toolPaneDropIndicator"));
    dropIndicator_->setAttribute(Qt::WA_TransparentForMouseEvents);
    dropIndicator_->hide();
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

bool ToolPaneDock::isExpanded() const
{
    return expanded_;
}

bool ToolPaneDock::isAvailable() const
{
    return available_;
}

QList<ToolPane*> ToolPaneDock::panes() const
{
    return panes_;
}

int ToolPaneDock::paneCount() const
{
    return int(panes_.size());
}

int ToolPaneDock::indexOf(const ToolPane* pane) const
{
    return int(panes_.indexOf(const_cast<ToolPane*>(pane)));
}

void ToolPaneDock::reorderLayout()
{
    for (auto* pane : panes_) panesLayout_->removeWidget(pane);
    int position = 0;
    for (auto* pane : panes_) {
        panesLayout_->insertWidget(position++, pane);
    }
}

void ToolPaneDock::updateVisibility()
{
    const bool visible = available_ && expanded_;
    setVisible(visible);
    for (auto* pane : panes_) pane->setVisible(visible);
    if (!visible) hideDropIndicator();
}

void ToolPaneDock::addPane(ToolPane* pane)
{
    insertPane(pane, int(panes_.size()));
}

void ToolPaneDock::insertPane(ToolPane* pane, int index)
{
    if (!pane) return;
    if (contains(pane)) panes_.removeOne(pane);
    pane->hide();
    if (pane->parentWidget() != content_) pane->setParent(content_);
    index = qBound(0, index, int(panes_.size()));
    panes_.insert(index, pane);
    reorderLayout();
    if (available_ && !expanded_) setExpanded(true);
    updateVisibility();
}

void ToolPaneDock::removePane(ToolPane* pane)
{
    if (!pane || !contains(pane)) return;
    panesLayout_->removeWidget(pane);
    panes_.removeOne(pane);
    pane->hide();
    pane->setParent(nullptr);
    hideDropIndicator();
    updateVisibility();
}

bool ToolPaneDock::movePane(ToolPane* pane, int delta)
{
    const int current = indexOf(pane);
    const int target = current + delta;
    if (current < 0 || target < 0 || target >= panes_.size()) return false;
    panes_.move(current, target);
    reorderLayout();
    if (expanded_ && available_) {
        pane->show();
        scroll_->ensureWidgetVisible(pane);
    }
    return true;
}

void ToolPaneDock::setAvailable(bool available)
{
    available_ = available;
    updateVisibility();
}

void ToolPaneDock::setExpanded(bool expanded)
{
    if (expanded_ == expanded) {
        updateVisibility();
        return;
    }
    expanded_ = expanded;
    updateVisibility();
    emit expandedChanged(expanded_);
}

void ToolPaneDock::showPane(ToolPane* pane)
{
    if (!contains(pane) || !available_ || !expanded_) return;
    scroll_->ensureWidgetVisible(pane);
}

int ToolPaneDock::insertionIndexAt(const QPoint& globalPos) const
{
    panesLayout_->activate();
    const int y = content_->mapFromGlobal(globalPos).y();
    for (int index = 0; index < panes_.size(); ++index) {
        const QRect rect = panes_.at(index)->geometry();
        if (y < rect.center().y()) return index;
    }
    return int(panes_.size());
}

void ToolPaneDock::showDropIndicator(int index)
{
    if (!dropIndicator_) return;
    if (index < 0 || index > panes_.size()) {
        hideDropIndicator();
        return;
    }
    panesLayout_->activate();
    int y = 4;
    if (!panes_.isEmpty()) {
        if (index < panes_.size()) {
            y = panes_.at(index)->y() - 4;
        } else {
            y = panes_.last()->y() + panes_.last()->height() + 4;
        }
    }
    y = qBound(0, y, qMax(0, content_->height() - 3));
    dropIndicator_->setGeometry(2, y, qMax(0, content_->width() - 4), 3);
    dropIndicator_->show();
    dropIndicator_->raise();
}

void ToolPaneDock::hideDropIndicator()
{
    if (dropIndicator_) dropIndicator_->hide();
}
