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

    auto* title = new QLabel(tr("页眉页脚"), this);
    title->setObjectName(QStringLiteral("pagePanelTitle"));
    auto* headerHint = new QLabel(tr("页眉：暂未启用（本版预留）"), this);
    headerHint->setObjectName(QStringLiteral("pagePanelHint"));
    auto* settingsButton = new QPushButton(tr("页脚设置…"), this);
    settingsButton->setObjectName(QStringLiteral("footerSettingsButton"));
    settingsButton->setCursor(Qt::PointingHandCursor);
    settingsButton->setToolTip(tr("打开页脚设置窗口"));

    layout->addWidget(title);
    layout->addStretch();
    layout->addWidget(headerHint);
    layout->addWidget(settingsButton);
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
