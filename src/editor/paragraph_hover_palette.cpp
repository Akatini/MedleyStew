#include "paragraph_hover_palette.h"

#include <QColorDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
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

    auto* heading = new QHBoxLayout;
    heading->setSpacing(6);
    auto* title = new QLabel(tr("审阅辅助"), this);
    title->setObjectName("paragraphHoverPaletteTitle");
    auto* close = new QToolButton(this);
    close->setObjectName("reviewAssistantClose");
    close->setText(QStringLiteral("×"));
    close->setFixedSize(28, 28);
    close->setToolTip(tr("关闭审阅辅助"));
    close->setAccessibleName(tr("关闭审阅辅助"));
    heading->addWidget(title);
    heading->addStretch();
    heading->addWidget(close);
    layout->addLayout(heading);
    connect(close, &QToolButton::clicked, this, &ParagraphHoverPalette::closeRequested);

    auto* section = new QLabel(tr("段落悬停颜色"), this);
    section->setObjectName("paragraphHoverPaletteSection");
    layout->addWidget(section);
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
}

void ParagraphHoverPalette::setStyles(const QList<StyleEntry>& styles)
{
    if (styles_ == styles) return;
    styles_ = styles;
    while (auto* item = rows_->takeAt(0)) {
        if (auto* widget = item->widget()) delete widget;
        delete item;
    }
    currentMarkers_.clear();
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
        auto* current = new QLabel(tr("← 当前"), rows_->parentWidget());
        current->setObjectName(QStringLiteral("paragraphHoverCurrent_%1").arg(style.id));
        current->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        current->setStyleSheet(QStringLiteral("color: #315f4e; font-size: 12px; font-weight: 600;"));
        current->setVisible(style.id == currentStyleId_);
        currentMarkers_.append(current);
        rows_->addWidget(number, index, 0);
        rows_->addWidget(swatch, index, 1);
        rows_->addWidget(name, index, 2);
        rows_->addWidget(current, index, 3);
        connect(swatch, &QToolButton::clicked, this, [this, style] { showColorDialog(style.id, style.color); });
        connect(swatch, &QWidget::customContextMenuRequested, this, [this, swatch, style](const QPoint&) {
            showColorMenu(swatch, style.id, style.color, style.customized);
        });
    }
    rows_->setColumnStretch(2, 1);
}

void ParagraphHoverPalette::setCurrentStyle(int styleId)
{
    if (currentStyleId_ == styleId) return;
    currentStyleId_ = styleId;
    for (int index = 0; index < currentMarkers_.size(); ++index) {
        currentMarkers_.at(index)->setVisible(styles_.at(index).id == styleId);
    }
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
