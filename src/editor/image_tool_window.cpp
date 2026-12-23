#include "image_tool_window.h"
#include "image_size_controls.h"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {

QFrame* card(QWidget* parent)
{
    auto* frame = new QFrame(parent);
    frame->setObjectName(QStringLiteral("imageToolCard"));
    return frame;
}

}

ImageToolWindow::ImageToolWindow(const ImageSizeState& size, QWidget* parent)
    : QDialog(parent, Qt::Window)
{
    setObjectName(QStringLiteral("imageToolWindow"));
    setWindowTitle(tr("图片工具"));
    setAttribute(Qt::WA_DeleteOnClose, true);
    setWindowModality(Qt::WindowModal);
    setMinimumSize(440, 360);
    resize(460, 390);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 10, 12, 12);
    root->setSpacing(8);

    auto* header = new QHBoxLayout;
    header->setContentsMargins(2, 0, 2, 0);
    header->setSpacing(8);
    auto* title = new QLabel(tr("图片工具"), this);
    title->setObjectName(QStringLiteral("imageToolTitle"));
    auto* subtitle = new QLabel(tr("模块窗口 · 后续扩展"), this);
    subtitle->setObjectName(QStringLiteral("imageToolSubtitle"));
    header->addWidget(title);
    header->addWidget(subtitle);
    header->addStretch();
    root->addLayout(header);

    auto* tabs = new QHBoxLayout;
    tabs->setContentsMargins(0, 0, 0, 0);
    tabs->setSpacing(3);
    auto* tabGroup = new QButtonGroup(this);
    tabGroup->setExclusive(true);
    const auto addTab = [&](const QString& text, bool future, bool checked = false) {
        auto* button = new QPushButton(text, this);
        button->setObjectName(QStringLiteral("imageToolTab"));
        button->setProperty("future", future);
        button->setCheckable(true);
        button->setChecked(checked);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        tabGroup->addButton(button);
        tabs->addWidget(button);
        return button;
    };
    pages_ = new QStackedWidget(this);
    pages_->setFrameShape(QFrame::NoFrame);
    pages_->addWidget(createSizePage());
    pages_->addWidget(createFuturePage(tr("裁剪"), tr("后续版本将在这里提供裁剪区域、比例约束和画布预览。")));
    pages_->addWidget(createFuturePage(tr("旋转"), tr("后续版本将在这里提供旋转角度、水平翻转和垂直翻转。")));
    pages_->addWidget(createFuturePage(tr("调整"), tr("后续版本将在这里提供亮度、对比度、饱和度等连续调整。")));
    pages_->addWidget(createFuturePage(tr("效果"), tr("后续版本将在这里提供滤镜与效果预览。")));
    const QList<QPair<QString, bool>> tabInfo{
        {tr("尺寸"), false}, {tr("裁剪"), true}, {tr("旋转"), true},
        {tr("调整"), true}, {tr("效果"), true},
    };
    for (int index = 0; index < tabInfo.size(); ++index) {
        auto* button = addTab(tabInfo.at(index).first, tabInfo.at(index).second, index == 0);
        connect(button, &QPushButton::clicked, this, [this, index] {
            pages_->setCurrentIndex(index);
        });
    }
    tabs->addStretch();
    root->addLayout(tabs);
    root->addWidget(pages_, 1);

    auto* bottom = new QHBoxLayout;
    bottom->setContentsMargins(0, 0, 0, 0);
    bottom->addStretch();
    auto* closeButton = new QPushButton(tr("关闭"), this);
    closeButton->setObjectName(QStringLiteral("imageToolClose"));
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setFocusPolicy(Qt::NoFocus);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::close);
    bottom->addWidget(closeButton);
    root->addLayout(bottom);

    setStyleSheet(QStringLiteral(R"css(
        QDialog#imageToolWindow { background: #fffefa; }
        QLabel#imageToolTitle { font-size: 13px; font-weight: 650; color: #253431; }
        QLabel#imageToolSubtitle { font-size: 10px; color: #93a39a; }
        QPushButton#imageToolTab {
            border: 1px solid transparent; border-radius: 5px; background: transparent;
            color: #51645b; font-size: 11px; padding: 4px 9px;
        }
        QPushButton#imageToolTab:hover { background: #f1f6f3; }
        QPushButton#imageToolTab[future="true"] { color: #9aa8a1; }
        QPushButton#imageToolTab:checked {
            background: #e2eee7; border-color: #c9dcd2; color: #285c4e; font-weight: 600;
        }
        QFrame#imageToolCard {
            background: #fbfdfb; border: 1px solid #e1ebe5; border-radius: 7px;
        }
        QLabel#imageToolSectionTitle { font-size: 11px; font-weight: 600; color: #34443d; }
        QLabel#imageToolNote { font-size: 10px; color: #8a9a91; }
        QLabel#imageToolPlaceholder { font-size: 11px; color: #8a9a91; }
        QLabel#imageToolPlaceholderTitle { font-size: 11px; font-weight: 600; color: #5f7268; }
        QFrame#imageToolPlaceholderBox {
            background: #ffffff; border: 1px dashed #cbdad2; border-radius: 6px;
        }
        QPushButton#imageToolClose {
            height: 28px; min-width: 68px; border: 1px solid #d5e0da; border-radius: 6px;
            background: #ffffff; color: #34443d; font-size: 11px; padding: 0 12px;
        }
        QPushButton#imageToolClose:hover { background: #f1f6f3; }
        QPushButton:focus { outline: none; }
    )css"));

    setSizeState(size);
}

void ImageToolWindow::setSizeState(const ImageSizeState& state)
{
    if (sizeControls_) {
        sizeControls_->setState(state);
    }
}

QWidget* ImageToolWindow::createSizePage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    auto* sizeCard = card(page);
    auto* cardLayout = new QVBoxLayout(sizeCard);
    cardLayout->setContentsMargins(10, 9, 10, 10);
    cardLayout->setSpacing(5);
    auto* title = new QLabel(tr("尺寸"), sizeCard);
    title->setObjectName(QStringLiteral("imageToolSectionTitle"));
    sizeControls_ = new ImageSizeControls(sizeCard);
    connect(sizeControls_, &ImageSizeControls::widthCommitted, this, &ImageToolWindow::widthCommitted);
    connect(sizeControls_, &ImageSizeControls::heightCommitted, this, &ImageToolWindow::heightCommitted);
    auto* note = new QLabel(tr("输入后按回车或失焦生效，合并为一次撤销。"), sizeCard);
    note->setObjectName(QStringLiteral("imageToolNote"));
    cardLayout->addWidget(title);
    cardLayout->addWidget(sizeControls_);
    cardLayout->addWidget(note);
    layout->addWidget(sizeCard);

    auto* grid = new QHBoxLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(8);
    grid->addWidget(createPlaceholderCard(tr("裁剪与旋转"), tr("后续扩展\n裁剪、旋转、翻转等画布交互操作放在这里。")), 1);
    grid->addWidget(createPlaceholderCard(tr("调整与效果"), tr("后续扩展\n亮度、对比度、饱和度、滤镜等连续调整放在这里。")), 1);
    layout->addLayout(grid, 1);
    return page;
}

QWidget* ImageToolWindow::createFuturePage(const QString& title, const QString& description)
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    auto* cardWidget = card(page);
    auto* cardLayout = new QVBoxLayout(cardWidget);
    cardLayout->setContentsMargins(10, 9, 10, 10);
    cardLayout->setSpacing(8);
    auto* heading = new QLabel(title, cardWidget);
    heading->setObjectName(QStringLiteral("imageToolSectionTitle"));
    auto* box = new QFrame(cardWidget);
    box->setObjectName(QStringLiteral("imageToolPlaceholderBox"));
    auto* boxLayout = new QVBoxLayout(box);
    boxLayout->setContentsMargins(12, 12, 12, 12);
    auto* badge = new QLabel(tr("后续扩展"), box);
    badge->setObjectName(QStringLiteral("imageToolPlaceholderTitle"));
    auto* text = new QLabel(description, box);
    text->setObjectName(QStringLiteral("imageToolPlaceholder"));
    text->setWordWrap(true);
    boxLayout->addWidget(badge);
    boxLayout->addWidget(text);
    boxLayout->addStretch();
    cardLayout->addWidget(heading);
    cardLayout->addWidget(box, 1);
    layout->addWidget(cardWidget, 1);
    return page;
}

QWidget* ImageToolWindow::createPlaceholderCard(const QString& title, const QString& description)
{
    auto* frame = new QFrame(this);
    frame->setObjectName(QStringLiteral("imageToolCard"));
    auto* layout = new QVBoxLayout(frame);
    layout->setContentsMargins(10, 9, 10, 10);
    layout->setSpacing(6);
    auto* heading = new QLabel(title, frame);
    heading->setObjectName(QStringLiteral("imageToolSectionTitle"));
    auto* box = new QFrame(frame);
    box->setObjectName(QStringLiteral("imageToolPlaceholderBox"));
    auto* boxLayout = new QVBoxLayout(box);
    boxLayout->setContentsMargins(10, 10, 10, 10);
    boxLayout->setSpacing(4);
    auto* badge = new QLabel(tr("后续扩展"), box);
    badge->setObjectName(QStringLiteral("imageToolPlaceholderTitle"));
    auto* text = new QLabel(description.section(u'\n', 1), box);
    text->setObjectName(QStringLiteral("imageToolPlaceholder"));
    text->setWordWrap(true);
    boxLayout->addWidget(badge);
    boxLayout->addWidget(text);
    boxLayout->addStretch();
    layout->addWidget(heading);
    layout->addWidget(box, 1);
    return frame;
}
