#include "style_dialog.h"

#include "latex/latex_compiler.h"

#include <QBuffer>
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
#include <QPdfDocument>
#include <QPdfView>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTextDocument>
#include <QTimer>
#include <algorithm>

std::optional<NoteStyles::StyleSettings> editParagraphStyle(
    QWidget* parent, const QTextDocument& document, int id, const QMap<int, QString>& names, int paragraphCount)
{
    const auto tr = [](const char* text) { return QObject::tr(text); };
    const bool creating = id < 0;
    const int sampleId = creating ? int(NoteStyles::Style::Body) : id;
    auto settings = NoteStyles::styleSettings(document, sampleId);
    settings.name = creating ? tr("新样式") : names.value(id);
    if (creating) {
        settings.chineseFont = QStringLiteral("SimSun");
        settings.latinFont = QStringLiteral("Times New Roman");
    }

    QDialog dialog(parent);
    dialog.setObjectName("styleEditor");
    dialog.setWindowTitle(creating ? tr("创建样式") : tr("修改样式"));
    dialog.resize(860, 610);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(17, 14, 17, 14);
    layout->setSpacing(12);
    auto* heading = new QLabel(dialog.windowTitle(), &dialog);
    auto headingFont = heading->font();
    headingFont.setPointSize(14);
    headingFont.setBold(true);
    heading->setFont(headingFont);
    layout->addWidget(heading);
    auto* columns = new QHBoxLayout;
    columns->setSpacing(15);
    layout->addLayout(columns, 1);
    auto* settingsPanel = new QWidget(&dialog);
    settingsPanel->setMinimumWidth(280);
    auto* form = new QFormLayout(settingsPanel);
    form->setContentsMargins(0, 0, 0, 0);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setVerticalSpacing(8);
    columns->addWidget(settingsPanel);
    auto* name = new QLineEdit(settings.name, &dialog);
    name->setObjectName("styleNameInput");
    name->setMaxLength(40);
    form->addRow(tr("名称"), name);
    auto* base = new QComboBox(&dialog);
    if (creating) {
        for (auto it = names.cbegin(); it != names.cend(); ++it) {
            base->addItem(it.value(), it.key());
        }
        base->setCurrentIndex(base->findData(sampleId));
        form->addRow(tr("基于"), base);
    }
    form->addRow(new QLabel(tr("文字"), &dialog));
    auto* chinese = new QComboBox(&dialog);
    chinese->addItem(tr("宋体"), QStringLiteral("SimSun"));
    chinese->addItem(tr("黑体"), QStringLiteral("SimHei"));
    chinese->addItem(tr("楷体"), QStringLiteral("KaiTi"));
    form->addRow(tr("中文字体"), chinese);
    auto* latin = new QComboBox(&dialog);
    latin->addItems({QStringLiteral("Times New Roman"), QStringLiteral("Arial"), QStringLiteral("Georgia")});
    form->addRow(tr("西文字体"), latin);
    auto addDimension = [&](const QString& label, int minimum, int maximum) {
        auto* input = new QDoubleSpinBox(&dialog);
        input->setRange(minimum, maximum);
        input->setDecimals(1);
        input->setSingleStep(0.5);
        input->setSuffix(QStringLiteral(" pt"));
        form->addRow(label, input);
        return input;
    };
    auto* size = addDimension(tr("字号"), 8, 32);
    auto* color = new QPushButton(&dialog);
    form->addRow(tr("文字颜色"), color);
    auto* emphasis = new QHBoxLayout;
    auto* bold = new QCheckBox(tr("加粗"), &dialog);
    auto* italic = new QCheckBox(tr("斜体"), &dialog);
    auto* underline = new QCheckBox(tr("下划线"), &dialog);
    underline->setObjectName("styleUnderline");
    emphasis->addWidget(bold);
    emphasis->addWidget(italic);
    emphasis->addWidget(underline);
    form->addRow(emphasis);
    form->addRow(new QLabel(tr("段落"), &dialog));
    auto* alignment = new QComboBox(&dialog);
    alignment->addItem(tr("左对齐"), int(Qt::AlignLeft));
    alignment->addItem(tr("居中"), int(Qt::AlignHCenter));
    alignment->addItem(tr("右对齐"), int(Qt::AlignRight));
    alignment->addItem(tr("两端对齐"), int(Qt::AlignJustify));
    form->addRow(tr("对齐"), alignment);
    auto* leading = addDimension(tr("固定行距"), 8, 72);
    auto* indent = addDimension(tr("首行缩进"), 0, 72);
    auto* before = addDimension(tr("段前"), 0, 48);
    auto* after = addDimension(tr("段后"), 0, 48);

    auto* tabs = new QTabWidget(&dialog);
    columns->addWidget(tabs, 1);
    auto* buffer = new QBuffer(&dialog);
    auto* pdf = new QPdfDocument(&dialog);
    auto* view = new QPdfView(tabs);
    view->setDocument(pdf);
    view->setDocumentMargins(QMargins(10, 10, 10, 10));
    view->setZoomMode(QPdfView::ZoomMode::FitToWidth);
    tabs->addTab(view, tr("版式预览"));
    auto* source = new QPlainTextEdit(tabs);
    source->setReadOnly(true);
    source->setLineWrapMode(QPlainTextEdit::NoWrap);
    tabs->addTab(source, tr("LaTeX 源码"));
    auto* footer = new QHBoxLayout;
    auto* status = new QLabel(&dialog);
    footer->addWidget(status, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText(creating ? tr("创建样式") : tr("保存修改"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    footer->addWidget(buttons);
    layout->addLayout(footer);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    QLabel renderStatus;
    renderStatus.setWordWrap(true);
    layout->insertWidget(2, &renderStatus);
    renderStatus.hide();
    LatexCompiler compiler;
    QTimer timer;
    timer.setSingleShot(true);
    QByteArray activeSource;
    QByteArray pendingSource;
    QObject::connect(&timer, &QTimer::timeout, &dialog, [&] {
        if (compiler.isRunning()) {
            return;
        }
        activeSource = pendingSource;
        compiler.compile(activeSource, LatexCompiler::Job::Preview);
    });
    QObject::connect(&compiler, &LatexCompiler::ready, &dialog, [&](const QByteArray& bytes) {
        if (activeSource != pendingSource) {
            timer.start(0);
            return;
        }
        pdf->close();
        buffer->close();
        buffer->setData(bytes);
        buffer->open(QIODevice::ReadOnly);
        pdf->load(buffer);
        renderStatus.hide();
    });
    QObject::connect(&compiler, &LatexCompiler::failed, &dialog, [&](LatexCompiler::Error, const QString& message) {
        if (activeSource != pendingSource) {
            timer.start(0);
            return;
        }
        renderStatus.setText(tr("样例排版失败"));
        renderStatus.setToolTip(message);
        renderStatus.show();
    });
    bool loading = false;
    auto showSettings = [&] {
        loading = true;
        chinese->setCurrentIndex(chinese->findData(settings.chineseFont));
        latin->setCurrentText(settings.latinFont);
        size->setValue(settings.size);
        leading->setValue(settings.leading);
        indent->setValue(settings.indent);
        before->setValue(settings.before);
        after->setValue(settings.after);
        alignment->setCurrentIndex(alignment->findData(int(settings.alignment)));
        bold->setChecked(settings.bold);
        italic->setChecked(settings.italic);
        underline->setChecked(settings.underline);
        color->setText(settings.color.name().toUpper());
        loading = false;
    };
    showSettings();

    auto update = [&] {
        if (loading) {
            return;
        }
        settings.name = name->text().trimmed();
        settings.chineseFont = chinese->currentData().toString();
        settings.latinFont = latin->currentText();
        settings.size = size->value();
        settings.leading = leading->value();
        settings.indent = indent->value();
        settings.before = before->value();
        settings.after = after->value();
        settings.alignment = Qt::Alignment(alignment->currentData().toInt());
        settings.bold = bold->isChecked();
        settings.italic = italic->isChecked();
        settings.underline = underline->isChecked();
        const bool duplicate = std::any_of(names.keyBegin(), names.keyEnd(), [&](int other) {
            return other != id && names.value(other).compare(settings.name, Qt::CaseInsensitive) == 0;
        });
        const bool valid = !settings.name.isEmpty() && !duplicate && settings.leading >= settings.size;
        buttons->button(QDialogButtonBox::Save)->setEnabled(valid);
        status->setText(duplicate ? tr("样式名称已存在") : settings.leading < settings.size ? tr("行距需大于或等于字号")
                        : creating ? tr("保存到当前文档") : tr("更新使用此样式的 %1 个段落").arg(paragraphCount));
        source->setPlainText(NoteStyles::styleLatex(100, settings));
        auto draft = settings;
        draft.name = QStringLiteral("Preview");
        draft.leading = qMax(draft.size, draft.leading);
        QTextDocument sample;
        NoteStyles::loadParagraphs(sample, {
            {draft.base, {{tr("归档范围 · Scope")}}, false, {}, 100},
            {NoteStyles::Style::Body, {{tr("归档覆盖正文、原始图表和参考资料。")}}},
            {draft.base, {{tr("交付检查 · Review")}}, false, {}, 100},
            {NoteStyles::Style::Body, {{tr("交付前核对文档编号与附件。")}}},
        });
        NoteStyles::saveStyle(sample, 100, draft);
        const auto tex = NoteStyles::toLatex(sample).toUtf8();
        if (tex != pendingSource) {
            pendingSource = tex;
            timer.start(200);
        }
    };
    for (auto* field : {size, leading, indent, before, after}) {
        QObject::connect(field, &QDoubleSpinBox::valueChanged, &dialog, update);
    }
    for (auto* field : {chinese, latin, alignment}) {
        QObject::connect(field, &QComboBox::currentIndexChanged, &dialog, update);
    }
    for (auto* field : {bold, italic, underline}) {
        QObject::connect(field, &QCheckBox::toggled, &dialog, update);
    }
    QObject::connect(name, &QLineEdit::textChanged, &dialog, update);
    if (creating) {
        QObject::connect(base, &QComboBox::currentIndexChanged, &dialog, [&] {
            const auto chosen = NoteStyles::styleSettings(document, base->currentData().toInt());
            const auto currentName = name->text();
            settings = chosen;
            showSettings();
            name->setText(currentName);
            update();
        });
    }
    QObject::connect(color, &QPushButton::clicked, &dialog, [&] {
        const auto selected = QColorDialog::getColor(settings.color, &dialog, tr("文字颜色"));
        if (selected.isValid()) {
            settings.color = selected;
            color->setText(selected.name().toUpper());
            update();
        }
    });
    update();
    return dialog.exec() == QDialog::Accepted ? std::optional(settings) : std::nullopt;
}
