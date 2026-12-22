#include "picture_style_dialog.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>

namespace {

std::optional<ImageStyle> editPicture(QWidget* parent, const ImageStyle& initial,
    const ImageStyles::Library* existing, int id)
{
    const auto tr = [](const char* text) { return QCoreApplication::translate("PictureStyleDialog", text); };
    QDialog dialog(parent);
    dialog.setObjectName("pictureStyleDialog");
    dialog.setWindowTitle(!existing ? tr("图片设置") : id > 0 ? tr("修改图片样式") : tr("创建图片样式"));
    QFormLayout form(&dialog);

    auto* name = new QLineEdit(id > 0 ? initial.name : QString{}, &dialog);
    name->setObjectName("pictureStyleName");
    name->setMaxLength(48);
    if (existing) form.addRow(tr("样式名称"), name);
    else name->hide();

    auto* layout = new QComboBox(&dialog);
    layout->setObjectName("pictureStyleLayout");
    layout->addItem(tr("嵌入型 · 行内"), int(ImageStyle::Inline));
    layout->addItem(tr("嵌入型 · 独立段落"), int(ImageStyle::Paragraph));
    layout->addItem(tr("四周型"), int(ImageStyle::Wrap));
    layout->setCurrentIndex(layout->findData(int(initial.layout)));
    form.addRow(tr("布局"), layout);

    auto* alignment = new QComboBox(&dialog);
    alignment->setObjectName("pictureStyleAlignment");
    form.addRow(tr("对齐"), alignment);
    int preferredAlignment = int(initial.alignment);
    auto updateAlignment = [&] {
        const int mode = layout->currentData().toInt();
        const QSignalBlocker blocked(alignment);
        alignment->clear();
        if (mode == ImageStyle::Inline) alignment->addItem(tr("随段落"), 0);
        alignment->addItem(tr("左对齐"), int(Qt::AlignLeft));
        if (mode != ImageStyle::Wrap) alignment->addItem(tr("居中"), int(Qt::AlignHCenter));
        alignment->addItem(tr("右对齐"), int(Qt::AlignRight));
        const int preferred = alignment->findData(preferredAlignment);
        const int fallback = mode == ImageStyle::Wrap ? int(Qt::AlignRight) : int(Qt::AlignHCenter);
        alignment->setCurrentIndex(preferred >= 0 ? preferred : alignment->findData(fallback));
        alignment->setToolTip(mode == ImageStyle::Inline ? tr("行内图片与同段文字一起对齐。") : QString{});
    };

    auto* spacing = new QSpinBox(&dialog);
    spacing->setObjectName("pictureStyleSpacing");
    spacing->setRange(0, 36);
    spacing->setSuffix(tr(" 磅"));
    spacing->setValue(initial.spacing);
    form.addRow(tr("与文字间距"), spacing);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto* save = buttons->button(QDialogButtonBox::Save);
    save->setText(existing ? tr("保存") : tr("确定"));
    save->setEnabled(!existing || !name->text().trimmed().isEmpty());
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    form.addRow(buttons);
    QObject::connect(name, &QLineEdit::textChanged, save, [save](const QString& text) {
        save->setEnabled(!text.trimmed().isEmpty());
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (!existing) {
            dialog.accept();
            return;
        }
        for (auto it = existing->cbegin(); it != existing->cend(); ++it) {
            if (it.key() != id && it->name.compare(name->text().trimmed(), Qt::CaseInsensitive) == 0) {
                QMessageBox::information(&dialog, dialog.windowTitle(), tr("已有同名图片样式。"));
                name->setFocus();
                return;
            }
        }
        dialog.accept();
    });
    QObject::connect(alignment, &QComboBox::activated, &dialog, [&](int index) {
        preferredAlignment = alignment->itemData(index).toInt();
    });
    QObject::connect(layout, &QComboBox::currentIndexChanged, &dialog, [&] {
        updateAlignment();
        form.activate();
        dialog.resize(dialog.width(), dialog.sizeHint().height());
    });
    updateAlignment();
    dialog.resize(378, dialog.sizeHint().height());
    if (existing) name->selectAll();
    if (dialog.exec() != QDialog::Accepted) {
        return {};
    }
    return ImageStyle{name->text().trimmed(), ImageStyle::Layout(layout->currentData().toInt()),
        Qt::Alignment(alignment->currentData().toInt()), spacing->value()};
}

}

std::optional<ImageStyle> editPictureStyle(QWidget* parent, const ImageStyle& initial,
    const ImageStyles::Library& existing, int id)
{
    return editPicture(parent, initial, &existing, id);
}

std::optional<ImageStyle> editPictureLayout(QWidget* parent, const ImageStyle& initial)
{
    return editPicture(parent, initial, nullptr, 0);
}
