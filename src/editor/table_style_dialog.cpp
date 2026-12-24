#include "table_style_dialog.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontMetricsF>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <functional>

namespace {

class ColorButton final : public QPushButton
{
public:
    explicit ColorButton(const QColor& color, QWidget* parent = nullptr)
        : QPushButton(parent), color_(color.isValid() ? color : QColor(Qt::black))
    {
        setFixedSize(48, 24);
        setCursor(Qt::PointingHandCursor);
        updateLabel();
        connect(this, &QPushButton::clicked, this, [this] {
            const QColor chosen = QColorDialog::getColor(color_, this, tr("选择颜色"), QColorDialog::DontUseNativeDialog);
            if (chosen.isValid()) {
                color_ = chosen;
                updateLabel();
                if (onColorChanged) onColorChanged();
            }
        });
    }
    QColor color() const { return color_; }
    void setColor(const QColor& color)
    {
        if (color.isValid()) {
            color_ = color;
            updateLabel();
            if (onColorChanged) onColorChanged();
        }
    }
    std::function<void()> onColorChanged;

private:
    void updateLabel()
    {
        setText(color_.name(QColor::HexRgb).toUpper());
        setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; border: 1px solid #b8c9c0; "
                                     "border-radius: 4px; font-size: 10px; }")
                          .arg(color_.name(), color_.lightness() > 140 || color_.value() > 160
                              ? QStringLiteral("#253431") : QStringLiteral("#ffffff")));
    }
    QColor color_;
};

QDoubleSpinBox* borderSpin(qreal value, QWidget* parent)
{
    auto* spin = new QDoubleSpinBox(parent);
    spin->setRange(0, 12);
    spin->setDecimals(2);
    spin->setSingleStep(0.25);
    spin->setSuffix(QStringLiteral(" 磅"));
    spin->setValue(value);
    return spin;
}

}

class TableStylePreview final : public QWidget
{
public:
    explicit TableStylePreview(QWidget* parent = nullptr) : QWidget(parent)
    {
        setMinimumSize(250, 300);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    void setPreview(const TableStyle& style, const QMap<int, NoteStyles::StyleSettings>& settings)
    {
        style_ = style;
        settings_ = settings;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF canvas = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(QPen(QColor(QStringLiteral("#dbe4de")), 1.0));
        painter.setBrush(QColor(QStringLiteral("#fffefa")));
        painter.drawRoundedRect(canvas, 8.0, 8.0);

        const auto styleFor = [&](int id, bool header) {
            const auto found = settings_.constFind(id);
            if (found != settings_.cend()) return found.value();
            NoteStyles::StyleSettings fallback;
            fallback.name = header ? tr("表头") : tr("表格文字");
            fallback.size = header ? 10.0 : 9.0;
            fallback.alignment = header ? Qt::AlignHCenter : Qt::AlignLeft;
            return fallback;
        };
        const auto headerSettings = styleFor(style_.headerParagraphStyleId, true);
        const auto bodySettings = styleFor(style_.bodyParagraphStyleId, false);
        const auto previewFont = [](const NoteStyles::StyleSettings& settings, qreal fallbackSize) {
            QFont font = NoteStyles::characterFormat(settings).font();
            qreal size = font.pointSizeF();
            if (size <= 0) size = settings.size > 0 ? settings.size : fallbackSize;
            font.setPointSizeF(qBound(6.0, size, 14.0));
            return font;
        };
        const QFont headerFont = previewFont(headerSettings, 10.0);
        const QFont bodyFont = previewFont(bodySettings, 9.0);
        const QFontMetricsF headerMetrics(headerFont);
        const QFontMetricsF bodyMetrics(bodyFont);
        const qreal pixelsPerPoint = 96.0 / 72.0;
        const qreal padding = qBound(0.0, style_.padding, 36.0) * pixelsPerPoint;
        const QList<qreal> ratios{0.34, 0.26, 0.40};
        const QStringList headerTexts{tr("项目"), tr("参数"), tr("说明")};
        const QList<QStringList> bodyRows{
            {tr("示例内容"), tr("12.5"), tr("用于预览表格样式")},
            {tr("第一项"), tr("6.0"), tr("隔行底纹示例")},
            {tr("第二项"), tr("8.5"), tr("边框与内边距")},
        };
        const qreal headerHeight = qMax(22.0, headerMetrics.height() + 2.0 * padding);
        const qreal bodyHeight = qMax(22.0, bodyMetrics.height() + 2.0 * padding);
        const int rows = 1 + bodyRows.size();
        const int columns = 3;
        const qreal tableWidth = qMax(80.0, width() - 52.0);
        const qreal tableHeight = headerHeight + bodyRows.size() * bodyHeight;
        const qreal availableWidth = qMax(1.0, width() - 28.0);
        const qreal availableHeight = qMax(1.0, height() - 28.0);
        const qreal scale = qMin(1.0, qMin(availableWidth / tableWidth, availableHeight / tableHeight));
        const qreal tableX = (width() - tableWidth * scale) / 2.0;
        const qreal tableY = (height() - tableHeight * scale) / 2.0;
        painter.save();
        painter.setClipRect(canvas.adjusted(1.0, 1.0, -1.0, -1.0));
        painter.translate(tableX, tableY);
        painter.scale(scale, scale);

        QList<qreal> widths;
        qreal used = 0.0;
        for (int column = 0; column < columns; ++column) {
            const qreal w = column == columns - 1 ? tableWidth - used : tableWidth * ratios.at(column);
            widths.append(w);
            used += w;
        }
        const auto borderPixels = [pixelsPerPoint](qreal points) {
            return points > 0 ? points * pixelsPerPoint : 0.0;
        };
        const qreal outer = borderPixels(style_.outerBorder);
        const qreal header = borderPixels(style_.headerBorder);
        const qreal innerH = borderPixels(style_.innerHorizontal);
        const qreal innerV = borderPixels(style_.innerVertical);
        const bool verticalOuter = style_.innerVertical > 0;
        const auto drawCell = [&](int row, int column, const QRectF& cellRect, const QString& text,
                                  const NoteStyles::StyleSettings& settings, const QFont& font) {
            QColor background;
            if (row == 0 && style_.headerBackground.isValid()) {
                background = style_.headerBackground;
            } else if (row > 0 && style_.bandedBackground.isValid() && ((row - 1) % 2 == 1)) {
                background = style_.bandedBackground;
            }
            if (background.isValid()) painter.fillRect(cellRect, background);
            const qreal top = row == 0 ? outer : 0.0;
            qreal bottom = 0.0;
            QColor bottomColor = style_.innerHorizontalColor;
            if (row == rows - 1 && outer > 0) {
                bottom = outer;
                bottomColor = style_.outerColor;
            } else if (row == 0 && header > 0) {
                bottom = header;
                bottomColor = style_.headerColor;
            } else if (innerH > 0) {
                bottom = innerH;
                bottomColor = style_.innerHorizontalColor;
            }
            const qreal left = column == 0 && verticalOuter ? outer : 0.0;
            qreal right = 0.0;
            QColor rightColor = style_.innerVerticalColor;
            if (column == columns - 1) {
                if (verticalOuter && outer > 0) {
                    right = outer;
                    rightColor = style_.outerColor;
                }
            } else if (innerV > 0) {
                right = innerV;
                rightColor = style_.innerVerticalColor;
            }
            painter.fillRect(QRectF(cellRect.left(), cellRect.top(), cellRect.width(), top), style_.outerColor);
            painter.fillRect(QRectF(cellRect.left(), cellRect.bottom() - bottom, cellRect.width(), bottom), bottomColor);
            painter.fillRect(QRectF(cellRect.left(), cellRect.top(), left, cellRect.height()), style_.outerColor);
            painter.fillRect(QRectF(cellRect.right() - right, cellRect.top(), right, cellRect.height()), rightColor);

            const QRectF textRect = cellRect.adjusted(padding + left + 0.5, padding + top + 0.5,
                -(padding + right + 0.5), -(padding + bottom + 0.5));
            if (textRect.width() <= 1.0 || textRect.height() <= 1.0) return;
            painter.setFont(font);
            painter.setPen(settings.color.isValid() ? settings.color : QColor(QStringLiteral("#202a27")));
            Qt::Alignment alignment = settings.alignment;
            if (alignment.testFlag(Qt::AlignJustify)) alignment = Qt::AlignLeft;
            if (!(alignment & (Qt::AlignLeft | Qt::AlignRight | Qt::AlignHCenter))) alignment = Qt::AlignLeft;
            alignment |= Qt::AlignVCenter;
            painter.drawText(textRect, alignment | Qt::TextWordWrap, text);
        };
        qreal y = 0.0;
        for (int row = 0; row < rows; ++row) {
            const qreal rowHeight = row == 0 ? headerHeight : bodyHeight;
            qreal x = 0.0;
            for (int column = 0; column < columns; ++column) {
                const QRectF cellRect(x, y, widths.at(column), rowHeight);
                if (row == 0) {
                    drawCell(row, column, cellRect, headerTexts.value(column), headerSettings, headerFont);
                } else {
                    drawCell(row, column, cellRect, bodyRows.at(row - 1).value(column), bodySettings, bodyFont);
                }
                x += widths.at(column);
            }
            y += rowHeight;
        }
        painter.restore();
    }

private:
    TableStyle style_;
    QMap<int, NoteStyles::StyleSettings> settings_;
};

std::optional<TableStyle> editTableStyle(QWidget* parent, const TableStyle& initial,
    const QMap<int, TableStyle>& existing, int id,
    const QList<QPair<int, QString>>& paragraphStyles,
    const QMap<int, NoteStyles::StyleSettings>& paragraphStyleSettings)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("tableStyleDialog"));
    dialog.setWindowTitle(id > 0 ? QObject::tr("修改表格样式") : QObject::tr("创建表格样式"));
    dialog.resize(760, 560);
    auto* root = new QVBoxLayout(&dialog);
    auto* form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

    auto* name = new QLineEdit(id > 0 ? initial.name : QString{}, &dialog);
    name->setMaxLength(48);
    form->addRow(QObject::tr("样式名称"), name);

    auto* outerWidth = borderSpin(initial.outerBorder, &dialog);
    auto* outerColor = new ColorButton(initial.outerColor, &dialog);
    auto* outerRow = new QHBoxLayout;
    outerRow->setContentsMargins(0, 0, 0, 0);
    outerRow->addWidget(outerWidth);
    outerRow->addWidget(outerColor);
    outerRow->addStretch();
    form->addRow(QObject::tr("外框线"), outerRow);

    auto* headerWidth = borderSpin(initial.headerBorder, &dialog);
    auto* headerColor = new ColorButton(initial.headerColor, &dialog);
    auto* headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->addWidget(headerWidth);
    headerRow->addWidget(headerColor);
    headerRow->addStretch();
    form->addRow(QObject::tr("表头下线"), headerRow);

    auto* innerHWidth = borderSpin(initial.innerHorizontal, &dialog);
    auto* innerHColor = new ColorButton(initial.innerHorizontalColor, &dialog);
    auto* innerHRow = new QHBoxLayout;
    innerHRow->setContentsMargins(0, 0, 0, 0);
    innerHRow->addWidget(innerHWidth);
    innerHRow->addWidget(innerHColor);
    innerHRow->addStretch();
    form->addRow(QObject::tr("内部横线"), innerHRow);

    auto* innerVWidth = borderSpin(initial.innerVertical, &dialog);
    auto* innerVColor = new ColorButton(initial.innerVerticalColor, &dialog);
    auto* innerVRow = new QHBoxLayout;
    innerVRow->setContentsMargins(0, 0, 0, 0);
    innerVRow->addWidget(innerVWidth);
    innerVRow->addWidget(innerVColor);
    innerVRow->addStretch();
    form->addRow(QObject::tr("内部竖线"), innerVRow);

    auto* padding = new QDoubleSpinBox(&dialog);
    padding->setRange(0, 36);
    padding->setDecimals(1);
    padding->setSingleStep(0.5);
    padding->setSuffix(QStringLiteral(" 磅"));
    padding->setValue(initial.padding);
    form->addRow(QObject::tr("单元格内边距"), padding);

    auto* headerBackground = new QCheckBox(QObject::tr("启用"), &dialog);
    headerBackground->setChecked(initial.headerBackground.isValid());
    auto* headerBackgroundColor = new ColorButton(initial.headerBackground.isValid()
        ? initial.headerBackground : QColor(QStringLiteral("#eef3ef")), &dialog);
    headerBackgroundColor->setEnabled(headerBackground->isChecked());
    QObject::connect(headerBackground, &QCheckBox::toggled, headerBackgroundColor, &QWidget::setEnabled);
    auto* headerBackgroundRow = new QHBoxLayout;
    headerBackgroundRow->setContentsMargins(0, 0, 0, 0);
    headerBackgroundRow->addWidget(headerBackground);
    headerBackgroundRow->addWidget(headerBackgroundColor);
    headerBackgroundRow->addStretch();
    form->addRow(QObject::tr("表头底纹"), headerBackgroundRow);

    auto* bandedBackground = new QCheckBox(QObject::tr("启用"), &dialog);
    bandedBackground->setChecked(initial.bandedBackground.isValid());
    auto* bandedBackgroundColor = new ColorButton(initial.bandedBackground.isValid()
        ? initial.bandedBackground : QColor(QStringLiteral("#f6f9f6")), &dialog);
    bandedBackgroundColor->setEnabled(bandedBackground->isChecked());
    QObject::connect(bandedBackground, &QCheckBox::toggled, bandedBackgroundColor, &QWidget::setEnabled);
    auto* bandedBackgroundRow = new QHBoxLayout;
    bandedBackgroundRow->setContentsMargins(0, 0, 0, 0);
    bandedBackgroundRow->addWidget(bandedBackground);
    bandedBackgroundRow->addWidget(bandedBackgroundColor);
    bandedBackgroundRow->addStretch();
    form->addRow(QObject::tr("隔行底纹"), bandedBackgroundRow);

    const auto addParagraphStyleCombo = [&](const QString& label, int initialId) {
        auto* combo = new QComboBox(&dialog);
        for (const auto& [styleId, styleName] : paragraphStyles) {
            combo->addItem(styleName, styleId);
        }
        const int index = combo->findData(initialId);
        if (index >= 0) combo->setCurrentIndex(index);
        form->addRow(label, combo);
        return combo;
    };
    auto* headerParagraph = addParagraphStyleCombo(QObject::tr("表头段落样式"), initial.headerParagraphStyleId);
    auto* bodyParagraph = addParagraphStyleCombo(QObject::tr("单元格段落样式"), initial.bodyParagraphStyleId);

    auto* content = new QHBoxLayout;
    content->setSpacing(16);
    auto* formColumn = new QVBoxLayout;
    formColumn->setSpacing(0);
    formColumn->addLayout(form);
    formColumn->addStretch();
    content->addLayout(formColumn, 1);
    auto* previewBox = new QGroupBox(QObject::tr("样式预览"), &dialog);
    previewBox->setObjectName(QStringLiteral("tableStylePreviewBox"));
    previewBox->setFixedWidth(310);
    previewBox->setStyleSheet(QStringLiteral(
        "QGroupBox#tableStylePreviewBox { border: 1px solid #d7e0da; border-radius: 6px; margin-top: 7px; padding-top: 7px; }"
        "QGroupBox#tableStylePreviewBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }"));
    auto* previewLayout = new QVBoxLayout(previewBox);
    previewLayout->setContentsMargins(8, 10, 8, 8);
    auto* preview = new TableStylePreview(previewBox);
    previewLayout->addWidget(preview);
    content->addWidget(previewBox);
    root->addLayout(content);
    root->addSpacing(4);
    auto* note = new QLabel(QObject::tr("列宽、行高和合并单元格随表格本身保存，不写入表格样式。"), &dialog);
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: #6e7d74; font-size: 11px;"));
    root->addWidget(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText(id > 0 ? QObject::tr("保存") : QObject::tr("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QObject::tr("取消"));
    root->addWidget(buttons);

    const auto currentStyle = [&] {
        TableStyle style = initial;
        style.name = name->text().trimmed();
        style.outerBorder = outerWidth->value();
        style.outerColor = outerColor->color();
        style.headerBorder = headerWidth->value();
        style.headerColor = headerColor->color();
        style.innerHorizontal = innerHWidth->value();
        style.innerHorizontalColor = innerHColor->color();
        style.innerVertical = innerVWidth->value();
        style.innerVerticalColor = innerVColor->color();
        style.padding = padding->value();
        style.headerBackground = headerBackground->isChecked() ? headerBackgroundColor->color() : QColor();
        style.bandedBackground = bandedBackground->isChecked() ? bandedBackgroundColor->color() : QColor();
        style.headerParagraphStyleId = headerParagraph->currentData().toInt();
        style.bodyParagraphStyleId = bodyParagraph->currentData().toInt();
        return style;
    };
    const auto refreshPreview = [&] { preview->setPreview(currentStyle(), paragraphStyleSettings); };
    for (auto* spin : {outerWidth, headerWidth, innerHWidth, innerVWidth, padding}) {
        QObject::connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dialog,
            [refreshPreview](double) { refreshPreview(); });
    }
    for (auto* colorButton : {outerColor, headerColor, innerHColor, innerVColor,
                              headerBackgroundColor, bandedBackgroundColor}) {
        colorButton->onColorChanged = refreshPreview;
    }
    for (auto* check : {headerBackground, bandedBackground}) {
        QObject::connect(check, &QCheckBox::toggled, &dialog, [refreshPreview](bool) { refreshPreview(); });
    }
    for (auto* combo : {headerParagraph, bodyParagraph}) {
        QObject::connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), &dialog,
            [refreshPreview](int) { refreshPreview(); });
    }
    refreshPreview();

    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const auto trimmed = name->text().trimmed();
        if (trimmed.isEmpty()) {
            QMessageBox::information(&dialog, dialog.windowTitle(), QObject::tr("请输入样式名称。"));
            name->setFocus();
            return;
        }
        for (auto it = existing.cbegin(); it != existing.cend(); ++it) {
            if (it.key() != id && it.value().name.compare(trimmed, Qt::CaseInsensitive) == 0) {
                QMessageBox::information(&dialog, dialog.windowTitle(), QObject::tr("已有同名表格样式。"));
                name->setFocus();
                return;
            }
        }
        dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }
    TableStyle result = initial;
    result.name = name->text().trimmed();
    result.outerBorder = outerWidth->value();
    result.outerColor = outerColor->color();
    result.headerBorder = headerWidth->value();
    result.headerColor = headerColor->color();
    result.innerHorizontal = innerHWidth->value();
    result.innerHorizontalColor = innerHColor->color();
    result.innerVertical = innerVWidth->value();
    result.innerVerticalColor = innerVColor->color();
    result.padding = padding->value();
    result.headerBackground = headerBackground->isChecked() ? headerBackgroundColor->color() : QColor();
    result.bandedBackground = bandedBackground->isChecked() ? bandedBackgroundColor->color() : QColor();
    result.headerParagraphStyleId = headerParagraph->currentData().toInt();
    result.bodyParagraphStyleId = bodyParagraph->currentData().toInt();
    return result;
}
