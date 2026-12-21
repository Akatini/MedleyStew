#include "style_dialog.h"

#include "latex/latex_compiler.h"

#include <QBuffer>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfSelection>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSyntaxHighlighter>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>
#include <algorithm>

namespace {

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

class LatexHighlight final : public QSyntaxHighlighter
{
public:
    explicit LatexHighlight(QTextDocument* document) : QSyntaxHighlighter(document) {}

protected:
    void highlightBlock(const QString& text) override
    {
        static const QRegularExpression tokens(QStringLiteral(
            R"((\\(?:[A-Za-z@]+|.))|(%.*$)|(#\d+|\d+(?:\.\d+)?(?:bp|pt))|([{}\[\]]))"));
        auto matches = tokens.globalMatch(text);
        while (matches.hasNext()) {
            const auto token = matches.next();
            QTextCharFormat format;
            if (token.hasCaptured(1)) {
                format.setForeground(QColor("#593095"));
                format.setFontWeight(QFont::DemiBold);
            } else if (token.hasCaptured(2)) {
                format.setForeground(QColor("#536960"));
            } else if (token.hasCaptured(3)) {
                format.setForeground(QColor("#09614b"));
            } else {
                format.setForeground(QColor("#7f4c17"));
            }
            setFormat(token.capturedStart(), token.capturedLength(), format);
        }
    }
};

class StyleSourceView final : public QPlainTextEdit
{
public:
    explicit StyleSourceView(QWidget* parent) : QPlainTextEdit(parent), gutter_(new Gutter(this))
    {
        setObjectName("styleLatexSource");
        setAccessibleName(tr("LaTeX 源码"));
        setReadOnly(true);
        setFrameShape(QFrame::NoFrame);
        setLineWrapMode(QPlainTextEdit::NoWrap);
        auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        font.setFamilies({QStringLiteral("Consolas"), QStringLiteral("Monospace")});
        font.setPointSize(10);
        setFont(font);
        setStyleSheet(QStringLiteral("background: #f0f5f3; color: #24382f;"));
        new LatexHighlight(document());
        connect(this, &QPlainTextEdit::blockCountChanged, this, &StyleSourceView::layoutGutter);
        connect(this, &QPlainTextEdit::updateRequest, this, [this] { gutter_->update(); });
        layoutGutter();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QPlainTextEdit::resizeEvent(event);
        layoutGutter();
    }

private:
    class Gutter final : public QWidget
    {
    public:
        explicit Gutter(StyleSourceView* view) : QWidget(view), view_(view) {}

    protected:
        void paintEvent(QPaintEvent*) override
        {
            QPainter painter(this);
            painter.fillRect(rect(), QColor("#f0f5f3"));
            painter.setPen(QColor("#d7e0da"));
            painter.drawLine(width() - 1, 0, width() - 1, height());
            painter.setPen(QColor("#536960"));
            painter.setFont(view_->font());
            for (auto block = view_->firstVisibleBlock(); block.isValid(); block = block.next()) {
                const auto y = view_->blockBoundingGeometry(block).translated(view_->contentOffset()).top();
                if (y >= height()) {
                    break;
                }
                painter.drawText(0, qRound(y), width() - 8, view_->fontMetrics().height(),
                                 Qt::AlignRight | Qt::AlignVCenter, QString::number(block.blockNumber() + 1));
            }
        }

    private:
        StyleSourceView* view_;
    };

    void layoutGutter()
    {
        const int width = 16 + fontMetrics().horizontalAdvance(QString::number(qMax(99, blockCount())));
        setViewportMargins(width, 0, 0, 0);
        const auto area = viewport()->geometry();
        gutter_->setGeometry(area.left() - width, area.top(), width, area.height());
    }

    Gutter* gutter_;
};

class StyleSample final : public QLabel
{
public:
    StyleSample(QPdfDocument* pdf, QWidget* parent) : QLabel(parent), pdf_(pdf)
    {
        setObjectName("styleSamplePreview");
        setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        setContentsMargins(12, 0, 12, 0);
        setMinimumWidth(0);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        setStyleSheet(QStringLiteral("background: #fffefa; color: #536960;"));
        setText(tr("正在排版示例…"));
    }

    void updateSample()
    {
        if (pdf_->status() != QPdfDocument::Status::Ready || pdf_->pageCount() == 0) {
            return;
        }
        const auto page = pdf_->pagePointSize(0);
        const auto pixels = devicePixelRatioF();
        const auto margin = NoteStyles::pageLayout().margin;
        const qreal scale = pixels * qMin(logicalDpiX() / 72.0, contentsRect().width() / (page.width() - 2 * margin));
        if (scale <= 0) {
            return;
        }
        const auto bounds = pdf_->getAllText(0).boundingRectangle();
        const int top = qMax(0, qFloor((bounds.top() - 5) * scale));
        const int bottom = qMin(qRound(page.height() * scale), qCeil((bounds.bottom() + 5) * scale));
        auto image = pdf_->render(0, (page * scale).toSize()).copy(qRound(margin * scale), top,
            qRound((page.width() - 2 * margin) * scale), qMax(1, bottom - top));
        image.setDevicePixelRatio(pixels);
        setPixmap(QPixmap::fromImage(image));
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QLabel::resizeEvent(event);
        updateSample();
    }

private:
    QPdfDocument* pdf_;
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
    )"));
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(17, 14, 17, 14);
    layout->setSpacing(12);
    auto* heading = new QLabel(dialog.windowTitle(), &dialog);
    auto headingFont = heading->font();
    headingFont.setPointSize(14);
    headingFont.setBold(true);
    heading->setFont(headingFont);
    layout->addWidget(heading);
    auto* identity = new QFormLayout;
    identity->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->addLayout(identity);
    auto* name = new QLineEdit(settings.name, &dialog);
    name->setObjectName("styleNameInput");
    name->setMaxLength(40);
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
    auto addField = [&dialog](QGridLayout* fields, const QString& label, QWidget* control, int row, int column) {
        auto* caption = new QLabel(label, &dialog);
        caption->setBuddy(control);
        fields->addWidget(caption, row, column);
        fields->addWidget(control, row + 1, column);
        fields->setColumnStretch(column, 1);
    };
    auto* textFields = new QGridLayout;
    textFields->setVerticalSpacing(3);
    auto* size = addDimension(8, 32);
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
    paragraphFields->setVerticalSpacing(3);
    auto* leading = addDimension(8, 72);
    auto* indent = addDimension(0, 72);
    auto* before = addDimension(0, 48);
    auto* after = addDimension(0, 48);
    addField(paragraphFields, tr("固定行距"), leading, 0, 0);
    addField(paragraphFields, tr("首行缩进"), indent, 0, 1);
    addField(paragraphFields, tr("段前"), before, 2, 0);
    addField(paragraphFields, tr("段后"), after, 2, 1);
    paragraphForm->addRow(paragraphFields);

    auto* tabs = new QTabWidget(&dialog);
    layout->addWidget(tabs);
    auto* buffer = new QBuffer(&dialog);
    auto* pdf = new QPdfDocument(&dialog);
    auto* view = new StyleSample(pdf, tabs);
    tabs->addTab(view, tr("版式预览"));
    auto* source = new StyleSourceView(tabs);
    tabs->addTab(source, tr("LaTeX 源码"));
    tabs->setFixedHeight(108);
    QObject::connect(tabs, &QTabWidget::currentChanged, &dialog, [tabs, layout, &dialog](int index) {
        tabs->setFixedHeight(index == 0 ? 108 : 200);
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
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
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
        view->updateSample();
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
    const auto sampleText = tr("研究方法 · Methods");
    auto showColor = [&] {
        color->setToolTip(settings.color.name().toUpper());
        color->setStyleSheet(QStringLiteral("QPushButton { background: %1; border: 1px solid #b7c7bd; border-radius: 4px; }"
            "QPushButton:focus { border: 2px solid #528475; }").arg(settings.color.name()));
    };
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
        const auto latex = NoteStyles::styleLatex(100, settings) + QStringLiteral("\\MedleyStyled{100}{%1}").arg(sampleText);
        if (source->toPlainText() != latex) {
            source->setPlainText(latex);
        }
        auto draft = settings;
        draft.name = QStringLiteral("Preview");
        draft.leading = qMax(draft.size, draft.leading);
        QTextDocument sample;
        NoteStyles::loadParagraphs(sample, {
            {draft.base, {{sampleText}}, false, {}, 100},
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
    if (base) {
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
            showColor();
            update();
        }
    });
    update();
    dialog.resize(720, dialog.sizeHint().height());
    return dialog.exec() == QDialog::Accepted ? std::optional(settings) : std::nullopt;
}
