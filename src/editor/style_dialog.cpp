#include "style_dialog.h"

#include "latex_source_editor.h"

#include "latex/latex_compiler.h"

#include <QBuffer>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfSelection>
#include <QPushButton>
#include <QResizeEvent>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabWidget>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <algorithm>

namespace {

using namespace NoteStyles;

class ParagraphLengthEdit final : public QLineEdit
{
public:
    using QLineEdit::QLineEdit;

    void setLength(ParagraphLength length)
    {
        unit_ = length.unit;
        const QStringList units{tr("磅"), tr("行"), tr("字符"), tr("厘米")};
        setText(locale().toString(length.value, 'g', 8) + u' ' + units.at(int(unit_)));
    }

    std::optional<ParagraphLength> length() const
    {
        static const QRegularExpression expression(
            QStringLiteral(R"(^\s*([+-]?[\d.,]+)\s*(磅|pt|行|字符|字|厘米|cm)?\s*$)"),
            QRegularExpression::CaseInsensitiveOption);
        const auto match = expression.match(text());
        bool valid = false;
        const qreal value = locale().toDouble(match.captured(1), &valid);
        if (!valid) {
            return {};
        }
        const auto suffix = match.captured(2).toLower();
        auto unit = unit_;
        if (suffix == u"磅" || suffix == u"pt") unit = LengthUnit::Points;
        if (suffix == u"行") unit = LengthUnit::Lines;
        if (suffix == u"字符" || suffix == u"字") unit = LengthUnit::Characters;
        if (suffix == u"厘米" || suffix == u"cm") unit = LengthUnit::Centimeters;
        return ParagraphLength{value, unit};
    }

private:
    LengthUnit unit_ = LengthUnit::Points;
};

class StyleComboBox final : public QComboBox
{
public:
    using QComboBox::QComboBox;

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QComboBox::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#536960"), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF center(width() - 12.0, height() / 2.0);
        const QPointF chevron[] = {center + QPointF(-3, -1), center + QPointF(0, 2), center + QPointF(3, -1)};
        painter.drawPolyline(chevron, 3);
    }
};

class StyleSample final : public QScrollArea
{
public:
    StyleSample(QPdfDocument* pdf, QWidget* parent) : QScrollArea(parent), pdf_(pdf), sample_(new QLabel)
    {
        setObjectName("styleSamplePreview");
        setFrameShape(QFrame::NoFrame);
        setWidgetResizable(true);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        verticalScrollBar()->setSingleStep(20);
        setMinimumWidth(0);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        sample_->setObjectName("styleSampleContent");
        sample_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        sample_->setContentsMargins(12, 6, 12, 6);
        sample_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        sample_->setStyleSheet(QStringLiteral("background: #fffefa; color: #536960;"));
        sample_->setText(tr("正在排版示例…"));
        setWidget(sample_);
    }

    void updateSample()
    {
        if (pdf_->status() != QPdfDocument::Status::Ready || pdf_->pageCount() == 0) {
            return;
        }
        const auto page = pdf_->pagePointSize(0);
        const auto pixels = devicePixelRatioF();
        const auto margin = NoteStyles::pageLayout().margin;
        const int width = viewport()->width() - sample_->contentsMargins().left() - sample_->contentsMargins().right();
        const qreal scale = pixels * qMin(logicalDpiX() / 72.0, width / (page.width() - 2 * margin));
        if (scale <= 0) {
            return;
        }
        const auto bounds = pdf_->getAllText(0).boundingRectangle();
        const int top = qMax(0, qFloor((bounds.top() - 5) * scale));
        const int bottom = qMin(qRound(page.height() * scale), qCeil((bounds.bottom() + 5) * scale));
        auto image = pdf_->render(0, (page * scale).toSize()).copy(qRound(margin * scale), top,
            qRound((page.width() - 2 * margin) * scale), qMax(1, bottom - top));
        image.setDevicePixelRatio(pixels);
        sample_->setMinimumHeight(qCeil(image.deviceIndependentSize().height())
            + sample_->contentsMargins().top() + sample_->contentsMargins().bottom());
        sample_->setPixmap(QPixmap::fromImage(image));
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QScrollArea::resizeEvent(event);
        if (event->size().width() != event->oldSize().width()) {
            updateSample();
        }
    }

private:
    QPdfDocument* pdf_;
    QLabel* sample_;
};

}

std::optional<NoteStyles::StyleSettings> editParagraphStyle(
    QWidget* parent, const QTextDocument& document, int id, const QMap<int, QString>& names, int paragraphCount)
{
    const auto tr = [](const char* text) { return QObject::tr(text); };
    const bool creating = id < 0;
    const int sampleId = creating ? int(NoteStyles::Style::Body) : id;
    auto settings = NoteStyles::styleSettings(document, sampleId);
    settings.name = creating ? tr("新样式") : names.value(id);
    if (creating) {
        settings.sourceWordId.clear();
        settings.chineseFont = QStringLiteral("SimSun");
        settings.latinFont = QStringLiteral("Times New Roman");
    }

    QDialog dialog(parent);
    dialog.setObjectName("styleEditor");
    dialog.setWindowTitle(creating ? tr("创建样式") : tr("修改样式"));
    dialog.setStyleSheet(QStringLiteral(R"(
        QDialog#styleEditor QComboBox {
            background: #fffefa;
            border: 1px solid #d7e0da;
            border-radius: 5px;
            padding: 4px 26px 4px 12px;
            min-height: 22px;
        }
        QDialog#styleEditor QComboBox:focus { border-color: #528475; }
        QDialog#styleEditor QComboBox::drop-down { width: 22px; border: 0; }
        QDialog#styleEditor QComboBox::down-arrow { image: none; }
        QDialog#styleEditor QComboBox QAbstractItemView::item { padding: 3px 10px; }
        QDialog#styleEditor QGroupBox {
            border: 1px solid #d7e0da;
            border-radius: 6px;
            margin-top: 7px;
            padding-top: 7px;
        }
        QDialog#styleEditor QGroupBox::title {
            subcontrol-origin: margin;
            left: 10px;
            padding: 0 4px;
        }
        QToolButton#styleHelp {
            border: 1px solid #b8c9c0; border-radius: 8px; color: #536960;
            background: transparent; font-size: 11px;
        }
        QToolButton#styleHelp:hover, QToolButton#styleHelp:focus { background: #e5efe9; border-color: #528475; }
    )"));
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(17, 14, 17, 14);
    layout->setSpacing(12);
    auto* identity = new QFormLayout;
    identity->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->addLayout(identity);
    auto* name = new QLineEdit(settings.name, &dialog);
    name->setObjectName("styleNameInput");
    name->setMaxLength(253);
    identity->addRow(tr("名称"), name);
    QComboBox* base = nullptr;
    if (creating) {
        base = new StyleComboBox(&dialog);
        base->setObjectName("styleBase");
        for (auto it = names.cbegin(); it != names.cend(); ++it) {
            base->addItem(it.value(), it.key());
        }
        base->setCurrentIndex(base->findData(sampleId));
        identity->addRow(tr("基于"), base);
    }
    auto* nextStyle = new StyleComboBox(&dialog);
    nextStyle->setObjectName("styleNextParagraph");
    nextStyle->addItem(tr("使用列表首项"), StyleSettings::FirstNextStyle);
    nextStyle->setItemData(0, tr("按回车时使用段落样式列表的第一项，随列表排序更新。"), Qt::ToolTipRole);
    nextStyle->addItem(tr("继续使用当前样式"), StyleSettings::SameNextStyle);
    auto nextNames = names;
    const auto documentStyles = NoteStyles::documentStyles(document);
    for (auto it = documentStyles.cbegin(); it != documentStyles.cend(); ++it) {
        if (!nextNames.contains(it.key())) nextNames.insert(it.key(), it->name);
    }
    if (!nextNames.contains(int(Style::Body))) nextNames.insert(int(Style::Body), tr("正文"));
    for (auto it = nextNames.cbegin(); it != nextNames.cend(); ++it) {
        if (it.key() == id) continue;
        nextStyle->addItem(it.value(), it.key());
    }
    nextStyle->setToolTip(tr("按回车新建段落时使用的样式。使用列表首项时，后续样式随列表排序更新。"));
    const int firstStyleId = NoteStyles::defaultStyleId(document);
    int initialNextIndex = -1;
    identity->addRow(tr("后续段落样式"), nextStyle);
    auto* columns = new QHBoxLayout;
    columns->setSpacing(14);
    layout->addLayout(columns);
    auto* textGroup = new QGroupBox(tr("文字"), &dialog);
    auto* paragraphGroup = new QGroupBox(tr("段落"), &dialog);
    columns->addWidget(textGroup, 1);
    columns->addWidget(paragraphGroup, 1);
    auto* textForm = new QFormLayout(textGroup);
    auto* paragraphForm = new QFormLayout(paragraphGroup);
    for (auto* form : {textForm, paragraphForm}) {
        form->setContentsMargins(11, 8, 11, 10);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setVerticalSpacing(6);
    }
    auto* chinese = new StyleComboBox(&dialog);
    chinese->addItem(tr("宋体"), QStringLiteral("SimSun"));
    chinese->addItem(tr("黑体"), QStringLiteral("SimHei"));
    chinese->addItem(tr("楷体"), QStringLiteral("KaiTi"));
    chinese->addItem(tr("华文行楷"), QStringLiteral("STXingkai"));
    textForm->addRow(tr("中文字体"), chinese);
    auto* latin = new StyleComboBox(&dialog);
    latin->addItems({QStringLiteral("Times New Roman"), QStringLiteral("Arial"), QStringLiteral("Georgia")});
    textForm->addRow(tr("西文字体"), latin);
    auto addDimension = [&](int minimum, int maximum) {
        auto* input = new QDoubleSpinBox(&dialog);
        input->setRange(minimum, maximum);
        input->setDecimals(1);
        input->setSingleStep(0.5);
        input->setSuffix(QStringLiteral(" pt"));
        return input;
    };
    auto addField = [&dialog](QGridLayout* fields, const QString& label, QWidget* control, int row, int column,
                              const QString& help = QString{}) -> QToolButton* {
        auto* field = new QVBoxLayout;
        field->setSpacing(4);
        auto* caption = new QLabel(label, &dialog);
        caption->setBuddy(control);
        QToolButton* hint = nullptr;
        if (help.isEmpty()) {
            field->addWidget(caption);
        } else {
            auto* heading = new QHBoxLayout;
            heading->setSpacing(5);
            heading->addWidget(caption);
            hint = new QToolButton(&dialog);
            hint->setObjectName("styleHelp");
            hint->setFixedSize(17, 17);
            hint->setText(QStringLiteral("?"));
            hint->setAccessibleName(label + QObject::tr("说明"));
            hint->setToolTip(help);
            QObject::connect(hint, &QToolButton::clicked, hint, [hint] {
                QToolTip::showText(hint->mapToGlobal(QPoint(0, hint->height())), hint->toolTip(), hint, hint->rect());
            });
            heading->addWidget(hint);
            heading->addStretch();
            field->addLayout(heading);
        }
        field->addWidget(control);
        fields->addLayout(field, row, column, Qt::AlignTop);
        fields->setColumnStretch(column, 1);
        return hint;
    };
    auto* textFields = new QGridLayout;
    textFields->setVerticalSpacing(3);
    auto* size = addDimension(4, 96);
    auto* color = new QPushButton(&dialog);
    color->setAccessibleName(tr("文字颜色"));
    color->setMinimumHeight(size->sizeHint().height());
    addField(textFields, tr("字号"), size, 0, 0);
    addField(textFields, tr("颜色"), color, 0, 1);
    textForm->addRow(textFields);
    auto* emphasis = new QHBoxLayout;
    auto* bold = new QCheckBox(tr("加粗"), &dialog);
    auto* italic = new QCheckBox(tr("斜体"), &dialog);
    auto* underline = new QCheckBox(tr("下划线"), &dialog);
    underline->setObjectName("styleUnderline");
    emphasis->addWidget(bold);
    emphasis->addWidget(italic);
    emphasis->addWidget(underline);
    emphasis->addStretch();
    textForm->addRow(emphasis);
    auto* alignment = new StyleComboBox(&dialog);
    alignment->addItem(tr("左对齐"), int(Qt::AlignLeft));
    alignment->addItem(tr("居中"), int(Qt::AlignHCenter));
    alignment->addItem(tr("右对齐"), int(Qt::AlignRight));
    alignment->addItem(tr("两端对齐"), int(Qt::AlignJustify));
    paragraphForm->addRow(tr("对齐"), alignment);
    auto* paragraphFields = new QGridLayout;
    paragraphFields->setVerticalSpacing(14);
    enum LineChoice { Single, OneAndHalf, Double, Minimum, Fixed, Multiple };
    auto* lineMode = new StyleComboBox(&dialog);
    lineMode->setObjectName("styleLineMode");
    lineMode->addItems({tr("单倍行距"), tr("1.5 倍行距"), tr("2 倍行距"), tr("最小值"), tr("固定值"), tr("多倍行距")});
    auto* leading = addDimension(0, 720);
    leading->setObjectName("styleLineValue");
    leading->setDecimals(2);
    auto* indentMode = new StyleComboBox(&dialog);
    indentMode->setObjectName("styleIndentMode");
    indentMode->addItems({tr("无"), tr("首行"), tr("悬挂")});
    auto* indent = new ParagraphLengthEdit(&dialog);
    indent->setObjectName("styleIndentValue");
    auto* left = new ParagraphLengthEdit(&dialog);
    left->setObjectName("styleLeftIndent");
    auto* right = new ParagraphLengthEdit(&dialog);
    right->setObjectName("styleRightIndent");
    auto* before = new ParagraphLengthEdit(&dialog);
    before->setObjectName("styleSpaceBefore");
    auto* after = new ParagraphLengthEdit(&dialog);
    after->setObjectName("styleSpaceAfter");
    const QStringList lineHelp{
        tr("按当前段落的单倍行高。"),
        tr("按当前段落的单倍行高 × 1.5。"),
        tr("按当前段落的单倍行高 × 2。"),
        tr("行高至少达到输入值，内容较高时自动撑开。"),
        tr("每行使用指定的行高，单位是磅。"),
        tr("按单倍行高乘以输入的倍数。")};
    auto* lineHint = addField(paragraphFields, tr("行距"), lineMode, 0, 0, lineHelp.constFirst());
    addField(paragraphFields, tr("设置值"), leading, 0, 1);
    addField(paragraphFields, tr("左侧缩进"), left, 1, 0, tr("从左边距向内缩进，可输入 2 字符、0.5 厘米或 12 pt。"));
    addField(paragraphFields, tr("右侧缩进"), right, 1, 1, tr("从右边距向内缩进，可输入字符、厘米或磅。"));
    addField(paragraphFields, tr("特殊缩进"), indentMode, 2, 0,
        tr("首行只缩进第一行。悬挂缩进第一行之后的各行。"));
    addField(paragraphFields, tr("缩进量"), indent, 2, 1);
    addField(paragraphFields, tr("段前"), before, 3, 0, tr("段落上方的留白，可输入 0.5 行或 5 pt。"));
    addField(paragraphFields, tr("段后"), after, 3, 1, tr("段落下方的留白，可输入 0.5 行或 5 pt。"));
    paragraphForm->addRow(paragraphFields);

    auto* tabs = new QTabWidget(&dialog);
    layout->addWidget(tabs);
    auto* buffer = new QBuffer(&dialog);
    auto* pdf = new QPdfDocument(&dialog);
    auto* view = new StyleSample(pdf, tabs);
    tabs->addTab(view, tr("版式预览"));
    auto* source = new LatexSourceEditor(tabs);
    source->setObjectName("styleLatexSource");
    source->setReadOnly(true);
    tabs->addTab(source, tr("LaTeX 源码"));
    tabs->setFixedHeight(152);
    QObject::connect(tabs, &QTabWidget::currentChanged, &dialog, [tabs, layout, &dialog](int index) {
        tabs->setFixedHeight(index == 0 ? 152 : 200);
        layout->activate();
        dialog.resize(dialog.width(), dialog.sizeHint().height());
    });
    auto* footer = new QHBoxLayout;
    auto* status = new QLabel(&dialog);
    footer->addWidget(status, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText(creating ? tr("创建样式") : tr("保存修改"));
    buttons->button(QDialogButtonBox::Save)->setStyleSheet(QStringLiteral(
        "QPushButton { background: #255c4d; color: #ffffff; border: 1px solid #255c4d; border-radius: 5px; padding: 5px 12px; }"
        "QPushButton:hover { background: #34725e; }"
        "QPushButton:disabled { background: #dbe4de; color: #536960; border-color: #dbe4de; }"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    footer->addWidget(buttons);
    layout->addLayout(footer);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (nextStyle->currentIndex() != initialNextIndex) settings.nextStyleId = nextStyle->currentData().toInt();
        dialog.accept();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    QLabel renderStatus;
    renderStatus.setWordWrap(true);
    layout->insertWidget(layout->indexOf(tabs) + 1, &renderStatus);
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
        compiler.compile(activeSource, LatexCompiler::Job::StyleSample);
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
        view->updateSample();
        view->verticalScrollBar()->setValue(0);
        renderStatus.hide();
    });
    QObject::connect(&compiler, &LatexCompiler::failed, &dialog, [&](LatexCompiler::Error, const QString& message) {
        if (activeSource != pendingSource) {
            timer.start(0);
            return;
        }
        renderStatus.setText(tr("样例排版失败"));
        renderStatus.setToolTip(message.right(1800));
        renderStatus.show();
    });
    bool loading = false;
    const auto sampleText = tr("研究方法 · Methods　本文比较了不同条件下的实验结果。我们先整理各组数据，再核对记录中的时间、单位和样本数量，最后根据同一标准汇总分析结果。");
    const auto beforeSample = tr("上一段");
    const auto afterSample = tr("下一段");
    auto showLineInputs = [&] {
        const int choice = lineMode->currentIndex();
        lineHint->setToolTip(lineHelp.at(choice));
        const bool multiplier = choice == Multiple;
        leading->setSuffix(multiplier ? tr(" 倍") : tr(" 磅"));
        leading->setSpecialValueText(choice < Minimum ? QStringLiteral("—") : QString{});
        leading->setRange(multiplier ? 0.06 : choice == Fixed ? 1.0 : 0.0, multiplier ? 20 : 720);
        leading->setSingleStep(multiplier ? 0.05 : 0.5);
        leading->setEnabled(choice >= Minimum);
        indent->setEnabled(indentMode->currentIndex() != int(IndentKind::None));
    };
    auto showColor = [&] {
        color->setToolTip(settings.color.name().toUpper());
        color->setStyleSheet(QStringLiteral("QPushButton { background: %1; border: 1px solid #b7c7bd; border-radius: 4px; }"
            "QPushButton:focus { border: 2px solid #528475; }").arg(settings.color.name()));
    };
    auto showSettings = [&] {
        loading = true;
        if (chinese->findData(settings.chineseFont) < 0) {
            chinese->addItem(settings.chineseFont, settings.chineseFont);
        }
        if (latin->findText(settings.latinFont) < 0) {
            latin->addItem(settings.latinFont);
        }
        chinese->setCurrentIndex(chinese->findData(settings.chineseFont));
        latin->setCurrentText(settings.latinFont);
        size->setValue(settings.size);
        const auto& p = settings.paragraph;
        int choice = Fixed;
        if (p.line.rule == LineRule::AtLeast) {
            choice = Minimum;
        } else if (p.line.rule == LineRule::Multiple) {
            choice = p.line.value == 1 ? Single : p.line.value == 1.5 ? OneAndHalf : p.line.value == 2 ? Double : Multiple;
        }
        lineMode->setCurrentIndex(choice);
        indentMode->setCurrentIndex(int(p.indentKind));
        showLineInputs();
        leading->setValue(choice >= Minimum ? p.line.value : 0);
        indent->setLength(p.indent);
        left->setLength(p.left);
        right->setLength(p.right);
        before->setLength(p.before);
        after->setLength(p.after);
        alignment->setCurrentIndex(alignment->findData(int(settings.alignment)));
        const int baseId = creating ? base->currentData().toInt() : id;
        int next = settings.nextStyleId;
        if (nextStyle->findData(next) < 0) {
            next = NoteStyles::followingStyleId(baseId, settings, documentStyles, firstStyleId);
            if (next == baseId) next = StyleSettings::SameNextStyle;
        }
        initialNextIndex = nextStyle->findData(next);
        if (initialNextIndex < 0) initialNextIndex = nextStyle->findData(StyleSettings::SameNextStyle);
        nextStyle->setCurrentIndex(initialNextIndex);
        bold->setChecked(settings.bold);
        italic->setChecked(settings.italic);
        underline->setChecked(settings.underline);
        showColor();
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
        settings.alignment = Qt::Alignment(alignment->currentData().toInt());
        settings.bold = bold->isChecked();
        settings.italic = italic->isChecked();
        settings.underline = underline->isChecked();
        const bool duplicate = std::any_of(names.keyBegin(), names.keyEnd(), [&](int other) {
            return other != id && names.value(other).compare(settings.name, Qt::CaseInsensitive) == 0;
        });
        const auto choice = lineMode->currentIndex();
        auto& p = settings.paragraph;
        if (choice < Minimum) {
            p.line = {LineRule::Multiple, 1 + choice * 0.5};
        } else {
            const auto rule = choice == Minimum ? LineRule::AtLeast : choice == Fixed ? LineRule::Exact : LineRule::Multiple;
            p.line = {rule, leading->value()};
        }
        p.indentKind = IndentKind(indentMode->currentIndex());
        const auto special = p.indentKind == IndentKind::None ? std::optional(ParagraphLength{}) : indent->length();
        const auto leftValue = left->length();
        const auto rightValue = right->length();
        const auto beforeValue = before->length();
        const auto afterValue = after->length();
        const bool hasLengths = special && leftValue && rightValue && beforeValue && afterValue;
        if (hasLengths) {
            p.indent = *special;
            p.left = *leftValue;
            p.right = *rightValue;
            p.before = *beforeValue;
            p.after = *afterValue;
        }
        const bool validLayout = hasLengths && NoteStyles::isParagraphLayoutValid(settings);
        const bool valid = !settings.name.isEmpty() && !duplicate && validLayout;
        buttons->button(QDialogButtonBox::Save)->setEnabled(valid);
        status->setText(duplicate ? tr("样式名称已存在") : !validLayout ? tr("请检查段落数值、单位和可用行宽")
                        : creating ? tr("保存到当前文档") : tr("更新使用此样式的 %1 个段落").arg(paragraphCount));
        if (!validLayout) {
            return;
        }
        const auto latex = NoteStyles::styleLatex(100, settings) + QStringLiteral("\\MedleyStyled{100}{%1}").arg(sampleText);
        if (source->toPlainText() != latex) {
            source->setPlainText(latex);
        }
        auto draft = settings;
        draft.name = QStringLiteral("Preview");
        QTextDocument sample;
        QList<Paragraph> paragraphs;
        if (p.before.value > 0) {
            paragraphs.append(Paragraph{Style::Body, {{beforeSample}}, false, {}, 101});
        }
        paragraphs.append(Paragraph{draft.base, {{sampleText}}, false, {}, 100});
        if (p.after.value > 0) {
            paragraphs.append(Paragraph{Style::Body, {{afterSample}}, false, {}, 101});
        }
        NoteStyles::loadParagraphs(sample, paragraphs);
        NoteStyles::saveStyle(sample, 100, draft);
        if (paragraphs.size() > 1) {
            auto reference = NoteStyles::styleSettings(sample, int(Style::Body));
            reference.name = QStringLiteral("Context");
            reference.size = 9;
            reference.color = QColor("#9ba9a1");
            reference.paragraph.line.value = 12;
            reference.paragraph.indentKind = IndentKind::None;
            reference.paragraph.indent = {};
            reference.paragraph.before = {};
            reference.paragraph.after = {};
            NoteStyles::saveStyle(sample, 101, reference);
        }
        const auto tex = NoteStyles::toLatex(sample).toUtf8();
        if (tex != pendingSource) {
            pendingSource = tex;
            timer.start(200);
        }
    };
    for (auto* field : {size, leading}) {
        QObject::connect(field, &QDoubleSpinBox::valueChanged, &dialog, update);
    }
    for (auto* field : {chinese, latin, alignment}) {
        QObject::connect(field, &QComboBox::currentIndexChanged, &dialog, update);
    }
    for (auto* field : {indent, left, right, before, after}) {
        QObject::connect(field, &QLineEdit::textChanged, &dialog, update);
        QObject::connect(field, &QLineEdit::editingFinished, &dialog, [field] {
            if (const auto length = field->length()) {
                field->setLength(*length);
            }
        });
    }
    qreal lastPoints = settings.paragraph.line.rule == LineRule::Multiple ? settings.size : settings.paragraph.line.value;
    qreal lastMultiplier = settings.paragraph.line.rule == LineRule::Multiple ? settings.paragraph.line.value : 1.15;
    int lastChoice = lineMode->currentIndex();
    QObject::connect(lineMode, &QComboBox::currentIndexChanged, &dialog, [&](int choice) {
        if (loading) {
            return;
        }
        if (lastChoice == Minimum || lastChoice == Fixed) {
            lastPoints = leading->value();
        } else if (lastChoice == Multiple) {
            lastMultiplier = leading->value();
        }
        loading = true;
        showLineInputs();
        leading->setValue(choice == Multiple ? lastMultiplier : choice >= Minimum ? lastPoints : 0);
        lastChoice = choice;
        loading = false;
        update();
    });
    QObject::connect(indentMode, &QComboBox::currentIndexChanged, &dialog, [&] {
        showLineInputs();
        update();
    });
    for (auto* field : {bold, italic, underline}) {
        QObject::connect(field, &QCheckBox::toggled, &dialog, update);
    }
    QObject::connect(name, &QLineEdit::textChanged, &dialog, update);
    if (base) {
        QObject::connect(base, &QComboBox::currentIndexChanged, &dialog, [&] {
            const auto chosen = NoteStyles::styleSettings(document, base->currentData().toInt());
            const auto currentName = name->text();
            settings = chosen;
            settings.sourceWordId.clear();
            showSettings();
            lastChoice = lineMode->currentIndex();
            if (chosen.paragraph.line.rule == LineRule::Multiple) {
                lastMultiplier = chosen.paragraph.line.value;
            } else {
                lastPoints = chosen.paragraph.line.value;
            }
            name->setText(currentName);
            update();
        });
    }
    QObject::connect(color, &QPushButton::clicked, &dialog, [&] {
        const auto selected = QColorDialog::getColor(settings.color, &dialog, tr("文字颜色"));
        if (selected.isValid()) {
            settings.color = selected;
            showColor();
            update();
        }
    });
    update();
    dialog.resize(720, dialog.sizeHint().height());
    return dialog.exec() == QDialog::Accepted ? std::optional(settings) : std::nullopt;
}
