#include "inline_color_palette.h"

#include <QConicalGradient>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>

namespace {

class ColorSwatch final : public QPushButton
{
public:
    ColorSwatch(const QColor& color, QWidget* parent)
        : QPushButton(parent), color_(color)
    {
        setFixedSize(19, 19);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover, true);
    }

    const QColor& color() const { return color_; }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF box = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
        const bool selected = property("selected").toBool();
        const QColor border = selected || underMouse() ? QColor(QStringLiteral("#285c4e")) : QColor(QStringLiteral("#c8d2cc"));
        painter.setPen(QPen(border, selected ? 2.0 : 1.0));
        painter.setBrush(color_);
        painter.drawRoundedRect(box, 3.0, 3.0);
    }
    void enterEvent(QEnterEvent* event) override
    {
        QPushButton::enterEvent(event);
        update();
    }
    void leaveEvent(QEvent* event) override
    {
        QPushButton::leaveEvent(event);
        update();
    }

private:
    QColor color_;
};

QList<QList<QColor>> themeRows()
{
    static const auto rows = [] {
        const QList<QList<QColor>> columns{
            {QColor("#ffffff"), QColor("#f2f2f2"), QColor("#d9d9d9"), QColor("#a6a6a6"), QColor("#737373")},
            {QColor("#253431"), QColor("#4f635d"), QColor("#7c8e88"), QColor("#b1beb9"), QColor("#dce3e0")},
            {QColor("#1f4e79"), QColor("#3f75a5"), QColor("#6b9cc4"), QColor("#a5c6e0"), QColor("#163a5a")},
            {QColor("#2e75b6"), QColor("#5a94cb"), QColor("#8cb7dc"), QColor("#c0dbee"), QColor("#1f4e79")},
            {QColor("#c0392b"), QColor("#d46458"), QColor("#e5958c"), QColor("#f3cbc6"), QColor("#8f251b")},
            {QColor("#4b8b3b"), QColor("#74aa67"), QColor("#a1c898"), QColor("#d1e5cc"), QColor("#356a28")},
            {QColor("#7b5ea7"), QColor("#9c85bd"), QColor("#bfb0d7"), QColor("#e0d9ed"), QColor("#5b427f")},
            {QColor("#2a8f8a"), QColor("#57aba7"), QColor("#8ccbc8"), QColor("#c4e7e5"), QColor("#1d6b67")},
            {QColor("#d9822b"), QColor("#e4a05f"), QColor("#efc197"), QColor("#f7dfcb"), QColor("#a85f18")},
            {QColor("#3b7ea1"), QColor("#6599b8"), QColor("#93bcd1"), QColor("#c6dfea"), QColor("#2b5f7a")},
        };
        QList<QList<QColor>> result;
        for (int row = 0; row < 5; ++row) {
            QList<QColor> line;
            for (const auto& column : columns) {
                line.append(column.at(row));
            }
            result.append(line);
        }
        return result;
    }();
    return rows;
}

QList<QColor> standardColors()
{
    return {
        QColor("#c00000"), QColor("#e02020"), QColor("#ff8c00"), QColor("#ffc000"), QColor("#ffff00"),
        QColor("#92d050"), QColor("#00b050"), QColor("#00b0f0"), QColor("#0070c0"), QColor("#7030a0"),
    };
}

QColor hslColor(int hue, int saturation, int lightness)
{
    return QColor::fromHsl(((hue % 360) + 360) % 360, qBound(0, saturation, 100) * 255 / 100,
                           qBound(0, lightness, 100) * 255 / 100);
}

QIcon slashedSwatchIcon()
{
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(QStringLiteral("#c7d5cc")), 1));
    painter.setBrush(QColor(QStringLiteral("#ffffff")));
    painter.drawRoundedRect(QRectF(1.5, 1.5, 13, 13), 3, 3);
    painter.setPen(QPen(QColor(QStringLiteral("#b8564d")), 1.5));
    painter.drawLine(QPointF(2.5, 13.5), QPointF(13.5, 2.5));
    return QIcon(pixmap);
}

QIcon colorWheelIcon()
{
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    QConicalGradient gradient(QPointF(8, 8), 0);
    gradient.setColorAt(0.0, QColor("#e95f5f"));
    gradient.setColorAt(0.17, QColor("#e8b54b"));
    gradient.setColorAt(0.34, QColor("#7dbb5b"));
    gradient.setColorAt(0.5, QColor("#4aa9b3"));
    gradient.setColorAt(0.67, QColor("#5a7fc7"));
    gradient.setColorAt(0.84, QColor("#a16bc2"));
    gradient.setColorAt(1.0, QColor("#e95f5f"));
    painter.setPen(Qt::NoPen);
    painter.setBrush(gradient);
    painter.drawEllipse(QRectF(1, 1, 14, 14));
    painter.setBrush(QColor("#fffefa"));
    painter.drawEllipse(QRectF(4.5, 4.5, 7, 7));
    return QIcon(pixmap);
}

QString sliderStyle(const QString& groove)
{
    return QStringLiteral(
        "QSlider::groove:horizontal { height: 10px; border-radius: 5px; border: 1px solid #d5e0da; background: %1; }"
        "QSlider::handle:horizontal { width: 14px; margin: -3px 0; border-radius: 7px; background: #ffffff; "
        "border: 2px solid #285c4e; }")
        .arg(groove);
}

}

InlineColorPalette::InlineColorPalette(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("inlineColorPalette"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(242);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 9, 10, 10);
    layout->setSpacing(0);
    pages_ = new QStackedWidget(this);
    pages_->setFrameShape(QFrame::NoFrame);
    mainPage_ = new QWidget(pages_);
    customPage_ = new QWidget(pages_);
    buildMainPage(mainPage_);
    buildCustomPage(customPage_);
    pages_->addWidget(mainPage_);
    pages_->addWidget(customPage_);
    layout->addWidget(pages_);

    setStyleSheet(QStringLiteral(R"css(
        QWidget#inlineColorPalette {
            background: #fffefa; border: 1px solid #b8c9c0; border-radius: 10px;
        }
        QWidget, QStackedWidget { background: transparent; }
        QLabel { background: transparent; color: #253431; }
        QLabel#paletteTitle { font-size: 11px; color: #6e7d74; }
        QLabel#paletteHint { font-size: 10px; color: #93a39a; }
        QLabel#paletteSection { font-size: 10px; color: #5f7268; font-weight: 600; }
        QLabel#paletteSectionHint { font-size: 10px; color: #93a39a; }
        QLabel#paletteNote { font-size: 10px; color: #8a9a91; }
        QLabel#paletteSliderLabel { font-size: 10px; color: #5f7268; }
        QLabel#palettePreview {
            background: #ffffff; border: 1px solid #dbe4de; border-radius: 7px;
            font-size: 18px; font-weight: 650; color: #253431;
        }
        QPushButton#paletteInherit {
            border: 1px solid #dde7e1; border-radius: 6px; background: #f7faf8;
            color: #34443d; font-size: 11px; text-align: left; padding: 0 6px;
        }
        QPushButton#paletteInherit:hover { background: #eaf1ec; }
        QPushButton#paletteInherit[selected="true"] {
            background: #e2eee7; border-color: #a9c9ba; color: #1f4d3f; font-weight: 600;
        }
        QPushButton#paletteOther {
            border: 1px solid #dde7e1; border-radius: 6px; background: #f7faf8;
            color: #34443d; font-size: 11px; text-align: left; padding: 0 6px;
        }
        QPushButton#paletteOther:hover { background: #eaf1ec; }
        QPushButton#paletteLink {
            border: 0; background: transparent; color: #285c4e; font-size: 10px;
            padding: 1px 4px; border-radius: 4px;
        }
        QPushButton#paletteLink:hover { background: #eaf1ec; }
        QLineEdit#paletteHex {
            height: 27px; border: 1px solid #d5e0da; border-radius: 6px; padding: 0 7px;
            font-family: "Consolas", "Courier New", monospace; font-size: 11px;
            letter-spacing: 0.03em; color: #253431; background: #ffffff;
            text-transform: uppercase;
        }
        QLineEdit#paletteHex:focus { border-color: #7fa99a; }
        QPushButton#paletteSecondary {
            border: 1px solid #d5e0da; border-radius: 6px; background: #ffffff;
            color: #34443d; font-size: 11px; height: 28px;
        }
        QPushButton#paletteSecondary:hover { background: #f1f6f3; }
        QPushButton#palettePrimary {
            border: 1px solid #285c4e; border-radius: 6px; background: #285c4e;
            color: #ffffff; font-size: 11px; font-weight: 600; height: 28px;
        }
        QPushButton#palettePrimary:hover { background: #214c40; }
        QPushButton:focus { outline: none; }
    )css"));

    connect(inheritButton_, &QPushButton::clicked, this, &InlineColorPalette::inheritRequested);
    connect(otherButton_, &QPushButton::clicked, this, &InlineColorPalette::openCustom);
    setTarget(Target::TextColor);
}

void InlineColorPalette::setTarget(Target target)
{
    target_ = target;
    const bool text = target_ == Target::TextColor;
    titleLabel_->setText(text ? tr("文字颜色") : tr("背景高亮"));
    customTitle_->setText(text ? tr("自定义文字颜色") : tr("自定义背景高亮"));
    inheritButton_->setText(text ? tr("继承样式（清除颜色）") : tr("无背景（继承样式）"));
    applyButton_->setText(text ? tr("应用到文字") : tr("应用到背景"));
    noteLabel_->setText(text ? tr("颜色只覆盖选中文字，其余字符属性继续继承段落样式。")
                             : tr("背景色只作用于选中文字，不改变字号、字距、行高与分页。"));
    pages_->setCurrentWidget(mainPage_);
    updateSelectionState();
}

InlineColorPalette::Target InlineColorPalette::target() const
{
    return target_;
}

void InlineColorPalette::setCurrentColor(const QColor& color)
{
    currentColor_ = color;
    updateSelectionState();
}

void InlineColorPalette::buildMainPage(QWidget* page)
{
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* titleRow = new QHBoxLayout;
    titleRow->setContentsMargins(0, 0, 0, 0);
    titleLabel_ = new QLabel(page);
    titleLabel_->setObjectName(QStringLiteral("paletteTitle"));
    hintLabel_ = new QLabel(tr("不影响排版"), page);
    hintLabel_->setObjectName(QStringLiteral("paletteHint"));
    titleRow->addWidget(titleLabel_);
    titleRow->addStretch();
    titleRow->addWidget(hintLabel_);
    layout->addLayout(titleRow);
    layout->addSpacing(6);

    inheritButton_ = new QPushButton(page);
    inheritButton_->setObjectName(QStringLiteral("paletteInherit"));
    inheritButton_->setIcon(slashedSwatchIcon());
    inheritButton_->setIconSize(QSize(16, 16));
    inheritButton_->setFixedHeight(28);
    inheritButton_->setCursor(Qt::PointingHandCursor);
    layout->addWidget(inheritButton_);
    layout->addSpacing(7);

    const auto addSection = [&](const QString& title, const QString& hint, int top) {
        if (top > 0) layout->addSpacing(top);
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 3);
        auto* label = new QLabel(title, page);
        label->setObjectName(QStringLiteral("paletteSection"));
        auto* hintLabel = new QLabel(hint, page);
        hintLabel->setObjectName(QStringLiteral("paletteSectionHint"));
        row->addWidget(label);
        row->addStretch();
        row->addWidget(hintLabel);
        layout->addLayout(row);
    };
    const auto addGrid = [&] {
        auto* grid = new QWidget(page);
        auto* gridLayout = new QGridLayout(grid);
        gridLayout->setContentsMargins(0, 0, 0, 0);
        gridLayout->setHorizontalSpacing(3);
        gridLayout->setVerticalSpacing(3);
        return grid;
    };

    addSection(tr("主题颜色"), tr("5 级明暗"), 0);
    auto* themeGrid = addGrid();
    const auto rows = themeRows();
    for (int row = 0; row < rows.size(); ++row) {
        for (int column = 0; column < rows.at(row).size(); ++column) {
            addSwatch(themeGrid, row, column, rows.at(row).at(column));
        }
    }
    layout->addWidget(themeGrid);

    addSection(tr("标准色"), tr("常用色"), 8);
    auto* standardGrid = addGrid();
    const auto standard = standardColors();
    for (int column = 0; column < standard.size(); ++column) {
        addSwatch(standardGrid, 0, column, standard.at(column));
    }
    layout->addWidget(standardGrid);

    otherButton_ = new QPushButton(tr("其他颜色…"), page);
    otherButton_->setObjectName(QStringLiteral("paletteOther"));
    otherButton_->setIcon(colorWheelIcon());
    otherButton_->setIconSize(QSize(16, 16));
    otherButton_->setFixedHeight(29);
    otherButton_->setCursor(Qt::PointingHandCursor);
    layout->addSpacing(8);
    layout->addWidget(otherButton_);
    layout->addSpacing(6);

    noteLabel_ = new QLabel(page);
    noteLabel_->setObjectName(QStringLiteral("paletteNote"));
    noteLabel_->setWordWrap(true);
    noteLabel_->setMinimumHeight(28);
    noteLabel_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    layout->addWidget(noteLabel_);
}

void InlineColorPalette::buildCustomPage(QWidget* page)
{
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* titleRow = new QHBoxLayout;
    titleRow->setContentsMargins(0, 0, 0, 0);
    customTitle_ = new QLabel(page);
    customTitle_->setObjectName(QStringLiteral("paletteTitle"));
    auto* back = new QPushButton(tr("← 返回色板"), page);
    back->setObjectName(QStringLiteral("paletteLink"));
    back->setCursor(Qt::PointingHandCursor);
    titleRow->addWidget(customTitle_);
    titleRow->addStretch();
    titleRow->addWidget(back);
    layout->addLayout(titleRow);
    layout->addSpacing(7);

    previewLabel_ = new QLabel(page);
    previewLabel_->setObjectName(QStringLiteral("palettePreview"));
    previewLabel_->setFixedHeight(46);
    previewLabel_->setAlignment(Qt::AlignCenter);
    previewLabel_->setTextFormat(Qt::RichText);
    layout->addWidget(previewLabel_);
    layout->addSpacing(7);

    const auto addSlider = [&](const QString& label, int maximum) {
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(7);
        auto* labelWidget = new QLabel(label, page);
        labelWidget->setObjectName(QStringLiteral("paletteSliderLabel"));
        labelWidget->setFixedWidth(38);
        auto* slider = new QSlider(Qt::Horizontal, page);
        slider->setRange(0, maximum);
        slider->setFixedHeight(18);
        slider->setFocusPolicy(Qt::NoFocus);
        row->addWidget(labelWidget);
        row->addWidget(slider, 1);
        layout->addLayout(row);
        layout->addSpacing(3);
        return slider;
    };
    hueSlider_ = addSlider(tr("色相"), 359);
    saturationSlider_ = addSlider(tr("饱和度"), 100);
    lightnessSlider_ = addSlider(tr("明度"), 100);

    layout->addSpacing(4);
    auto* hexRow = new QHBoxLayout;
    hexRow->setContentsMargins(0, 0, 0, 0);
    hexRow->setSpacing(7);
    auto* hexLabel = new QLabel(QStringLiteral("HEX"), page);
    hexLabel->setObjectName(QStringLiteral("paletteSliderLabel"));
    hexLabel->setFixedWidth(38);
    hexEdit_ = new QLineEdit(page);
    hexEdit_->setObjectName(QStringLiteral("paletteHex"));
    hexEdit_->setMaxLength(7);
    hexEdit_->setPlaceholderText(QStringLiteral("#RRGGBB"));
    hexRow->addWidget(hexLabel);
    hexRow->addWidget(hexEdit_, 1);
    layout->addLayout(hexRow);
    layout->addSpacing(9);

    auto* actions = new QHBoxLayout;
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(6);
    auto* cancel = new QPushButton(tr("取消"), page);
    cancel->setObjectName(QStringLiteral("paletteSecondary"));
    cancel->setCursor(Qt::PointingHandCursor);
    applyButton_ = new QPushButton(page);
    applyButton_->setObjectName(QStringLiteral("palettePrimary"));
    applyButton_->setCursor(Qt::PointingHandCursor);
    actions->addWidget(cancel, 1);
    actions->addWidget(applyButton_, 1);
    layout->addLayout(actions);

    connect(back, &QPushButton::clicked, this, [this] {
        pages_->setCurrentWidget(mainPage_);
    });
    connect(cancel, &QPushButton::clicked, this, &InlineColorPalette::dismissRequested);
    connect(applyButton_, &QPushButton::clicked, this, [this] {
        emit colorSelected(customColor());
    });

    const auto updateFromSliders = [this](int hue, int saturation, int lightness) {
        if (updating_) return;
        hue_ = hue;
        saturation_ = saturation;
        lightness_ = lightness;
        customHex_ = hslColor(hue_, saturation_, lightness_).name(QColor::HexRgb);
        renderCustom();
    };
    connect(hueSlider_, &QSlider::valueChanged, this, [=, this](int value) {
        updateFromSliders(value, saturation_, lightness_);
    });
    connect(saturationSlider_, &QSlider::valueChanged, this, [=, this](int value) {
        updateFromSliders(hue_, value, lightness_);
    });
    connect(lightnessSlider_, &QSlider::valueChanged, this, [=, this](int value) {
        updateFromSliders(hue_, saturation_, value);
    });
    connect(hexEdit_, &QLineEdit::textChanged, this, [this](const QString&) {
        if (!updating_) syncFromHex();
    });
    connect(hexEdit_, &QLineEdit::editingFinished, this, [this] {
        const QColor color(hexEdit_->text().trimmed());
        if (!color.isValid()) {
            renderCustom(true);
        } else {
            renderCustom(true);
        }
    });
}

void InlineColorPalette::addSwatch(QWidget* grid, int row, int column, const QColor& color)
{
    auto* button = new ColorSwatch(color, grid);
    button->setToolTip(color.name().toUpper());
    button->setAccessibleName(QStringLiteral("%1 %2").arg(target_ == Target::TextColor ? tr("文字颜色") : tr("背景高亮"),
                                                       color.name().toUpper()));
    if (auto* layout = qobject_cast<QGridLayout*>(grid->layout())) {
        layout->addWidget(button, row, column);
    }
    swatches_.append(button);
    connect(button, &QPushButton::clicked, this, [this, color] {
        emit colorSelected(color);
    });
}

void InlineColorPalette::updateSelectionState()
{
    for (auto* swatch : swatches_) {
        const auto* colorSwatch = static_cast<ColorSwatch*>(swatch);
        const bool selected = currentColor_.isValid() && colorSwatch->color() == currentColor_;
        swatch->setProperty("selected", selected);
        swatch->update();
    }
    inheritButton_->setProperty("selected", !currentColor_.isValid());
    repolish(inheritButton_);
}

void InlineColorPalette::openCustom()
{
    QColor initial = currentColor_.isValid() ? currentColor_
        : (target_ == Target::TextColor ? QColor(QStringLiteral("#253431")) : QColor(QStringLiteral("#fff3a8")));
    hue_ = qMax(0, initial.hslHue());
    saturation_ = initial.hslSaturation() * 100 / 255;
    lightness_ = initial.lightness() * 100 / 255;
    customHex_ = initial.name(QColor::HexRgb);
    pages_->setCurrentWidget(customPage_);
    renderCustom(true);
}

QColor InlineColorPalette::customColor() const
{
    return customHex_.isEmpty() ? hslColor(hue_, saturation_, lightness_) : QColor(customHex_);
}

void InlineColorPalette::renderCustom(bool updateHex)
{
    updating_ = true;
    hueSlider_->setValue(hue_);
    saturationSlider_->setValue(saturation_);
    lightnessSlider_->setValue(lightness_);
    const QColor color = customColor();
    if (updateHex) {
        hexEdit_->setText(color.name().toUpper());
    }
    if (target_ == Target::TextColor) {
        previewLabel_->setText(QStringLiteral("<span style=\"color:%1;\">样式文字</span>").arg(color.name()));
    } else {
        previewLabel_->setText(QStringLiteral("<span style=\"background-color:%1; color:#253431;\">&nbsp;样式文字&nbsp;</span>")
            .arg(color.name()));
    }
    updateSliderStyles();
    updating_ = false;
}

void InlineColorPalette::updateSliderStyles()
{
    const QColor start = hslColor(hue_, 0, lightness_);
    const QColor end = hslColor(hue_, 100, lightness_);
    const QColor middle = hslColor(hue_, saturation_, 50);
    hueSlider_->setStyleSheet(sliderStyle(QStringLiteral(
        "qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #ff0000, stop:0.1667 #ffff00, "
        "stop:0.3333 #00ff00, stop:0.5 #00ffff, stop:0.6667 #0000ff, stop:0.8333 #ff00ff, stop:1 #ff0000)")));
    saturationSlider_->setStyleSheet(sliderStyle(QStringLiteral(
        "qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 %1, stop:1 %2)")
        .arg(start.name(), end.name())));
    lightnessSlider_->setStyleSheet(sliderStyle(QStringLiteral(
        "qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #000000, stop:0.5 %1, stop:1 #ffffff)")
        .arg(middle.name())));
}

void InlineColorPalette::syncFromHex()
{
    QString value = hexEdit_->text().trimmed();
    if (!value.startsWith(u'#')) {
        value.prepend(u'#');
    }
    if (!QColor::isValidColorName(value) || value.size() != 7) {
        return;
    }
    const QColor color(value);
    if (!color.isValid()) {
        return;
    }
    hue_ = qMax(0, color.hslHue());
    saturation_ = color.hslSaturation() * 100 / 255;
    lightness_ = color.lightness() * 100 / 255;
    customHex_ = color.name(QColor::HexRgb);
    renderCustom(false);
}

void InlineColorPalette::repolish(QWidget* widget)
{
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}
