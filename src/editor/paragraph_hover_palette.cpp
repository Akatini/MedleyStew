#include "paragraph_hover_palette.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

ParagraphHoverPalette::ParagraphHoverPalette(QWidget* parent) : QFrame(parent)
{
    setObjectName("paragraphHoverPalette");
    setFrameShape(QFrame::StyledPanel);
    setFixedWidth(270);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);

    auto* title = new QLabel(tr("颜色与显示"), this);
    title->setObjectName("paragraphHoverPaletteTitle");
    layout->addWidget(title);

    auto* display = new QHBoxLayout;
    display->setSpacing(7);
    docked_ = new QCheckBox(tr("停靠显示"), this);
    docked_->setObjectName("paragraphHoverDocked");
    auto* help = new QToolButton(this);
    help->setObjectName("paragraphHoverDockHelp");
    help->setText(QStringLiteral("?"));
    help->setToolTip(tr("仅编辑页单独显示时停靠在编辑区一侧。并排预览时可点开查看。"));
    help->setAccessibleName(tr("停靠显示适用范围"));
    display->addWidget(docked_);
    display->addWidget(help);
    display->addStretch();
    layout->addLayout(display);

    auto* note = new QLabel(tr("按样式顺序查看或修改颜色"), this);
    note->setObjectName("paragraphHoverPaletteHint");
    layout->addWidget(note);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName("paragraphHoverPaletteScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setMaximumHeight(330);
    auto* content = new QWidget(scroll);
    rows_ = new QGridLayout(content);
    rows_->setContentsMargins(0, 2, 0, 2);
    rows_->setHorizontalSpacing(7);
    rows_->setVerticalSpacing(4);
    scroll->setWidget(content);
    layout->addWidget(scroll);

    auto* footer = new QLabel(tr("点击色块修改颜色，右键恢复顺序默认色"), this);
    footer->setObjectName("paragraphHoverPaletteFooter");
    footer->setWordWrap(true);
    layout->addWidget(footer);
    connect(docked_, &QCheckBox::toggled, this, &ParagraphHoverPalette::dockedChanged);
}

void ParagraphHoverPalette::setStyles(const QList<StyleEntry>& styles)
{
    if (styles_ == styles) return;
    styles_ = styles;
    while (auto* item = rows_->takeAt(0)) {
        if (auto* widget = item->widget()) delete widget;
        delete item;
    }
    for (int index = 0; index < styles_.size(); ++index) {
        const auto& style = styles_.at(index);
        auto* number = new QLabel(QStringLiteral("%1").arg(index + 1, 2, 10, QLatin1Char('0')), rows_->parentWidget());
        number->setObjectName(QStringLiteral("paragraphHoverOrder_%1").arg(style.id));
        number->setAlignment(Qt::AlignCenter);
        auto* swatch = new QToolButton(rows_->parentWidget());
        swatch->setObjectName(QStringLiteral("paragraphHoverColor_%1").arg(style.id));
        swatch->setFixedSize(30, 23);
        swatch->setToolTip(tr("修改「%1」的悬停颜色").arg(style.name));
        swatch->setStyleSheet(QStringLiteral("QToolButton { background: %1; border: 1px solid #b8c8be; border-radius: 4px; }"
            "QToolButton:hover { border: 2px solid #528475; }").arg(style.color.name(QColor::HexRgb)));
        swatch->setContextMenuPolicy(Qt::CustomContextMenu);
        auto* name = new QLabel(style.name, rows_->parentWidget());
        name->setObjectName(QStringLiteral("paragraphHoverName_%1").arg(style.id));
        name->setToolTip(style.name);
        rows_->addWidget(number, index, 0);
        rows_->addWidget(swatch, index, 1);
        rows_->addWidget(name, index, 2);
        connect(swatch, &QToolButton::clicked, this, [this, style] { showColorDialog(style.id, style.color); });
        connect(swatch, &QWidget::customContextMenuRequested, this, [this, swatch, style](const QPoint&) {
            showColorMenu(swatch, style.id, style.color, style.customized);
        });
    }
    rows_->setColumnStretch(2, 1);
}

void ParagraphHoverPalette::setDocked(bool docked)
{
    if (docked_->isChecked() != docked) docked_->setChecked(docked);
}

void ParagraphHoverPalette::setDockAvailable(bool available)
{
    docked_->setEnabled(available);
    docked_->setToolTip(available ? tr("把颜色面板停靠在编辑区一侧")
                                  : tr("并排预览时不占用编辑区宽度，请切换到仅编辑模式设置停靠"));
}

bool ParagraphHoverPalette::isDocked() const
{
    return docked_->isChecked();
}

void ParagraphHoverPalette::showColorDialog(int styleId, const QColor& initial)
{
    const auto selected = QColorDialog::getColor(initial, this, tr("段落悬停颜色"), QColorDialog::DontUseNativeDialog);
    if (selected.isValid()) emit colorChanged(styleId, selected);
}

void ParagraphHoverPalette::showColorMenu(QToolButton* button, int styleId, const QColor& initial, bool customized)
{
    QMenu menu(this);
    auto* change = menu.addAction(tr("修改颜色…"));
    auto* reset = menu.addAction(tr("恢复顺序默认色"));
    reset->setEnabled(customized);
    const auto* selected = menu.exec(button->mapToGlobal(QPoint(0, button->height())));
    if (selected == change) showColorDialog(styleId, initial);
    else if (selected == reset) emit colorResetRequested(styleId);
}
