#include "side_module.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>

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
    auto* close = new QToolButton(this);
    close->setObjectName("sideModuleClose");
    close->setText(QStringLiteral("×"));
    close->setFixedSize(28, 28);
    close->setToolTip(tr("关闭模块"));
    close->setAccessibleName(tr("关闭模块"));
    header->addWidget(heading);
    header->addStretch();
    header->addWidget(close);
    layout->addLayout(header);
    connect(close, &QToolButton::clicked, this, &SideModule::closeRequested);

    content_ = new QVBoxLayout;
    content_->setContentsMargins(0, 0, 0, 0);
    content_->setSpacing(8);
    layout->addLayout(content_, 1);
}

QVBoxLayout* SideModule::contentLayout() const
{
    return content_;
}
