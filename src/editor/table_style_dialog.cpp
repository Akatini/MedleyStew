#include "table_style_dialog.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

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
            }
        });
    }
    QColor color() const { return color_; }
    void setColor(const QColor& color)
    {
        if (color.isValid()) {
            color_ = color;
            updateLabel();
        }
    }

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

std::optional<TableStyle> editTableStyle(QWidget* parent, const TableStyle& initial,
    const QMap<int, TableStyle>& existing, int id,
    const QList<QPair<int, QString>>& paragraphStyles)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("tableStyleDialog"));
    dialog.setWindowTitle(id > 0 ? QObject::tr("修改表格样式") : QObject::tr("创建表格样式"));
    dialog.resize(430, 520);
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

    root->addLayout(form);
    auto* note = new QLabel(QObject::tr("列宽、行高和合并单元格随表格本身保存，不写入表格样式。"), &dialog);
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: #6e7d74; font-size: 11px;"));
    root->addWidget(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText(id > 0 ? QObject::tr("保存") : QObject::tr("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QObject::tr("取消"));
    root->addWidget(buttons);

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
