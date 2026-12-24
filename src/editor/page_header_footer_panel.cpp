#include "page_header_footer_panel.h"
#include "footer_settings_dialog.h"

#include "document/page_header_footer.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTextCursor>
#include <QTextDocument>

PageHeaderFooterPanel::PageHeaderFooterPanel(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("pageHeaderFooterPanel"));
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(18, 7, 18, 8);
    layout->setSpacing(8);

    layout->setSpacing(9);

    auto addGroup = [this, layout](const QString& title) {
        auto* group = new QWidget(this);
        auto* groupLayout = new QVBoxLayout(group);
        groupLayout->setContentsMargins(0, 0, 0, 0);
        groupLayout->setSpacing(3);
        auto* label = new QLabel(title, group);
        label->setObjectName(QStringLiteral("pageToolbarGroupLabel"));
        groupLayout->addWidget(label);
        auto* row = new QHBoxLayout;
        row->setSpacing(4);
        groupLayout->addLayout(row);
        layout->addWidget(group);
        return row;
    };

    auto* headerRow = addGroup(tr("页眉"));
    auto* headerState = new QLabel(tr("暂未启用（本版预留）"), this);
    headerState->setObjectName(QStringLiteral("pageHeaderPlaceholder"));
    headerRow->addWidget(headerState);

    auto* divider = new QFrame(this);
    divider->setObjectName(QStringLiteral("pageToolbarDivider"));
    divider->setFixedWidth(1);
    layout->addWidget(divider);

    auto* footerRow = addGroup(tr("页脚"));
    auto* settingsButton = new QPushButton(tr("页脚设置…"), this);
    settingsButton->setObjectName(QStringLiteral("footerSettingsButton"));
    settingsButton->setCursor(Qt::PointingHandCursor);
    settingsButton->setToolTip(tr("打开页脚设置窗口"));
    footerRow->addWidget(settingsButton);
    layout->addStretch();
    connect(settingsButton, &QPushButton::clicked, this, &PageHeaderFooterPanel::openSettings);
}

void PageHeaderFooterPanel::setDocument(QTextDocument* document)
{
    document_ = document;
    cursorPosition_ = 0;
}

void PageHeaderFooterPanel::setCursorPosition(int position)
{
    cursorPosition_ = position;
}

void PageHeaderFooterPanel::refresh()
{
}

void PageHeaderFooterPanel::openSettings()
{
    if (!document_ || dialogOpen_) return;
    const int sectionIndex = PageHeaderFooter::sectionIndexAt(*document_, cursorPosition_);
    const auto currentSection = PageHeaderFooter::section(*document_, sectionIndex);
    const auto currentScript = PageHeaderFooter::footerScript(*document_);
    dialogOpen_ = true;
    const auto result = editFooterSettings(this, currentScript, currentSection.numbering,
        sectionIndex, PageHeaderFooter::sectionCount(*document_));
    dialogOpen_ = false;
    if (!result) return;

    const auto latestScript = PageHeaderFooter::footerScript(*document_);
    auto latestSection = PageHeaderFooter::section(*document_, sectionIndex);
    if (result->script == latestScript && result->numbering == latestSection.numbering) return;

    QTextCursor transaction(document_);
    transaction.beginEditBlock();
    if (result->script != latestScript) {
        PageHeaderFooter::setFooterScript(*document_, result->script);
    }
    latestSection = PageHeaderFooter::section(*document_, sectionIndex);
    if (result->numbering != latestSection.numbering) {
        latestSection.numbering = result->numbering;
        PageHeaderFooter::setSection(*document_, sectionIndex, latestSection);
    }
    transaction.endEditBlock();
    document_->setModified(true);
    emit documentModified();
}
