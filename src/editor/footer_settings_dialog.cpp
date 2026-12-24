#include "footer_settings_dialog.h"
#include "settings/user_settings.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>
#include <QSyntaxHighlighter>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

namespace {

class VariableHighlighter final : public QSyntaxHighlighter
{
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    void highlightBlock(const QString& text) override
    {
        static const QRegularExpression variables(
            QStringLiteral("\\b(?:SECTION_PAGE_INDEX|SECTION_PAGES|SECTION_INDEX|SECTIONS|SECTION|PAGES|INDEX|PAGE)\\b"));
        QTextCharFormat variableFormat;
        variableFormat.setForeground(QColor(QStringLiteral("#1d5b4d")));
        variableFormat.setFontWeight(QFont::Bold);
        for (auto it = variables.globalMatch(text); it.hasNext();) {
            const auto match = it.next();
            setFormat(int(match.capturedStart()), int(match.capturedLength()), variableFormat);
        }
        static const QRegularExpression layoutFunctions(QStringLiteral("\\b(?:left|middle|right)\\b"));
        QTextCharFormat layoutFormat;
        layoutFormat.setForeground(QColor(QStringLiteral("#2b5f8a")));
        layoutFormat.setFontWeight(QFont::Bold);
        for (auto it = layoutFunctions.globalMatch(text); it.hasNext();) {
            const auto match = it.next();
            setFormat(int(match.capturedStart()), int(match.capturedLength()), layoutFormat);
        }
        QTextCharFormat stringFormat;
        stringFormat.setForeground(QColor(QStringLiteral("#7a4e2d")));
        static const QRegularExpression strings(QStringLiteral(R"((?:f)?\"(?:\\.|[^\"\\])*\")"));
        for (auto it = strings.globalMatch(text); it.hasNext();) {
            const auto match = it.next();
            setFormat(int(match.capturedStart()), int(match.capturedLength()), stringFormat);
        }
        static const QRegularExpression stringSingle(QStringLiteral(R"((?:f)?'(?:\\.|[^'\\])*')"));
        for (auto it = stringSingle.globalMatch(text); it.hasNext();) {
            const auto match = it.next();
            setFormat(int(match.capturedStart()), int(match.capturedLength()), stringFormat);
        }
    }
};

QString helpHtml()
{
    return QStringLiteral(R"html(
<style>
body { color: #253431; font-size: 12px; }
code { background: #eef3ef; color: #1d5b4d; }
th { color: #34443d; text-align: left; }
td, th { vertical-align: top; }
</style>
<b>写法</b>（页眉、页脚通用）<br>
模板：<code>第 {PAGE} 页 / 共 {PAGES} 页</code>（默认居中）<br>
布局：<code>left(...)</code> / <code>middle(...)</code> / <code>right(...)</code>，可用 <code>+</code> 组合，<b>不能互相嵌套</b>。<br>
格式/偏移：<code>{PAGE:02d}</code>、<code>{PAGE:roman}</code>、<code>{PAGE:ROMAN}</code>、<code>{PAGE + 4}</code><br>
线条：<code>line_above(内容[, 粗细, 颜色])</code> / <code>line_below(...)</code>，只能放在整个表达式最外层；粗细单位为 pt，颜色如 <code>"#7a8a82"</code><br>
条件：<code>{"封面" if INDEX == 0 else f"第 {PAGE} 页"}</code><br>
运算：<code>+ - * // %</code>；比较 <code>== != &lt; &lt;= &gt; &gt;=</code>；<code>and / or / not</code><br>
也兼容完整 Python 风格表达式。预设可悬停查看代码。<br><br>
<b>常用例子</b><br>
首页封面：<code>{"封面" if INDEX == 0 else f"第 {PAGE} 页"}</code><br>
奇数页靠左、偶数页靠右：<br>
<code>left(f"奇 {PAGE}") if PAGE % 2 else right(f"偶 {PAGE}")</code><br>
左右分布：<code>left(f"第 {PAGE} 页") + right(f"共 {PAGES} 页")</code><br>
每节首页特殊：<code>{"节首 " if SECTION_PAGE_INDEX == 0 else ""}第 {PAGE} 页</code><br>
页眉下划线：<code>line_below(left(f"第 {PAGE} 页") + right("文档标题"))</code><br>
页脚上划线：<code>line_above(f"第 {PAGE} 页 / 共 {PAGES} 页", 0.75, "#7a8a82")</code><br><br>
<b>可用变量</b><br>
<table border="1" cellspacing="0" cellpadding="2">
<tr><th>变量</th><th>含义 / 示例</th></tr>
<tr><td><code>PAGE</code></td><td>当前逻辑页码数值（如 3；即使显示为 iii，数值仍是 3）；<code>{PAGE}</code> → 3</td></tr>
<tr><td><code>PAGES</code></td><td>文档总页数；<code>共 {PAGES} 页</code></td></tr>
<tr><td><code>INDEX</code></td><td>物理页下标，从 0 开始跨节连续；<code>{INDEX}</code> → 0, 1, 2</td></tr>
<tr><td><code>SECTION</code></td><td>当前节序号，从 1 开始；<code>第 {SECTION} 节</code></td></tr>
<tr><td><code>SECTION_INDEX</code></td><td>当前节序号，从 0 开始；<code>{SECTION_INDEX}</code> → 0</td></tr>
<tr><td><code>SECTIONS</code></td><td>文档总节数；<code>共 {SECTIONS} 节</code></td></tr>
<tr><td><code>SECTION_PAGE_INDEX</code></td><td>当前页在本节内的页下标，从 0 开始；<code>{SECTION_PAGE_INDEX}</code> → 0</td></tr>
<tr><td><code>SECTION_PAGES</code></td><td>当前节总页数；<code>本节共 {SECTION_PAGES} 页</code></td></tr>
</table>
)html");
}

}

class FooterExpressionEdit final : public QTextEdit
{
public:
    explicit FooterExpressionEdit(QWidget* parent = nullptr) : QTextEdit(parent)
    {
        setObjectName(QStringLiteral("footerExpressionEdit"));
        setAcceptRichText(false);
        document()->setDocumentMargin(0);
        setFixedHeight(108);
        setLineWrapMode(QTextEdit::NoWrap);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setPlaceholderText(tr("例如：第 {PAGE} 页 / 共 {PAGES} 页\n或：left(f\"奇 {PAGE}\") if PAGE % 2 else right(f\"偶 {PAGE}\")"));
        new VariableHighlighter(document());
    }

    void setInvalid(bool invalid)
    {
        if (property("invalid").toBool() == invalid) return;
        setProperty("invalid", invalid);
        style()->unpolish(this);
        style()->polish(this);
    }
};

class FooterPresetCombo final : public QComboBox
{
public:
    explicit FooterPresetCombo(QWidget* parent = nullptr) : QComboBox(parent)
    {
        setObjectName(QStringLiteral("footerPresetCombo"));
        setPlaceholderText(tr("选择预设…"));
        setMaxVisibleItems(16);
        view()->setMouseTracking(true);
        view()->viewport()->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == view()->viewport()) {
            if (event->type() == QEvent::MouseMove) {
                auto* mouse = static_cast<QMouseEvent*>(event);
                const auto index = view()->indexAt(mouse->position().toPoint());
                const auto code = index.isValid() ? index.data(Qt::UserRole).toString() : QString{};
                if (code.isEmpty()) QToolTip::hideText();
                else QToolTip::showText(QCursor::pos() + QPoint(14, 18), code, view());
            } else if (event->type() == QEvent::Leave) {
                QToolTip::hideText();
            } else if (event->type() == QEvent::MouseButtonPress) {
                QToolTip::hideText();
            }
        }
        return QComboBox::eventFilter(watched, event);
    }
};

class FooterPreviewWidget final : public QWidget
{
public:
    explicit FooterPreviewWidget(QWidget* parent = nullptr) : QWidget(parent)
    {
        setObjectName(QStringLiteral("footerPreview"));
        setMinimumHeight(184);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void setPreview(const QString& expression, PageHeaderFooter::NumberFormat format, int start,
                    PageHeaderFooter::Slot slot)
    {
        expression_ = expression;
        format_ = format;
        start_ = start;
        slot_ = slot;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF canvas = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(QPen(QColor(QStringLiteral("#dbe4de")), 1.0));
        painter.setBrush(QColor(QStringLiteral("#fffefa")));
        painter.drawRoundedRect(canvas, 7.0, 7.0);
        if (expression_.trimmed().isEmpty()) {
            painter.setPen(QColor(QStringLiteral("#6e7d74")));
            painter.drawText(rect(), Qt::AlignCenter,
                slot_ == PageHeaderFooter::Slot::Header ? tr("页眉为空，不显示页眉") : tr("页脚为空，不显示页脚"));
            return;
        }
        const auto compiled = FooterExpression::compile(expression_);
        if (!compiled.ok) {
            painter.setPen(QColor(QStringLiteral("#b03d32")));
            painter.drawText(rect(), Qt::AlignCenter, tr("代码有误，修正后显示预览"));
            return;
        }
        const int first = start_ > 0 ? start_ : 1;
        struct Sample {
            QString caption;
            FooterExpression::Context context;
        };
        QList<Sample> samples;
        const auto addSample = [&](const QString& caption, int index, int page, int section,
                                   int sectionPageIndex, int sectionPages) {
            FooterExpression::Context context;
            context.page = page;
            context.pages = 3;
            context.index = index;
            context.section = section;
            context.sections = 2;
            context.sectionPageIndex = sectionPageIndex;
            context.sectionPages = sectionPages;
            context.pageText = PageHeaderFooter::formatPageNumber(page, format_);
            samples.append(Sample{caption, context});
        };
        addSample(tr("第 1 节 · 首页 · 当前页码 %1").arg(PageHeaderFooter::formatPageNumber(first, format_)),
            0, first, 1, 0, 2);
        addSample(tr("第 1 节 · 次页 · 当前页码 %1").arg(PageHeaderFooter::formatPageNumber(first + 1, format_)),
            1, first + 1, 1, 1, 2);
        const int secondFirst = start_ > 0 ? start_ : first + 2;
        addSample(tr("第 2 节 · 首页 · 当前页码 %1").arg(PageHeaderFooter::formatPageNumber(secondFirst, format_)),
            2, secondFirst, 2, 0, 1);

        QFont captionFont = font();
        captionFont.setPointSizeF(9.0);
        QFont footerFont;
        footerFont.setFamilies({QStringLiteral("Times New Roman"), QStringLiteral("SimSun")});
        footerFont.setPointSizeF(10.5);
        const qreal rowHeight = (height() - 12.0) / 3.0;
        for (int index = 0; index < samples.size(); ++index) {
            const auto& sample = samples.at(index);
            const qreal top = 6.0 + index * rowHeight;
            painter.setFont(captionFont);
            painter.setPen(QColor(QStringLiteral("#6e7d74")));
            painter.drawText(QRectF(12.0, top, width() - 24.0, 16.0), Qt::AlignLeft | Qt::AlignVCenter, sample.caption);
            const QRectF paper(12.0, top + 17.0, width() - 24.0, rowHeight - 23.0);
            painter.setPen(QPen(QColor(QStringLiteral("#dbe4de")), 1.0));
            painter.setBrush(QColor(QStringLiteral("#ffffff")));
            painter.drawRoundedRect(paper, 4.0, 4.0);
            const auto evaluated = FooterExpression::evaluate(*compiled.node, sample.context);
            if (!evaluated.ok) continue;
            QString left, middle, right;
            if (evaluated.value.type == FooterExpression::ValueType::Layout) {
                left = evaluated.value.left;
                middle = evaluated.value.middle;
                right = evaluated.value.right;
            } else {
                middle = evaluated.value.text();
            }
            painter.setFont(footerFont);
            painter.setPen(QColor(QStringLiteral("#202a27")));
            const QFontMetricsF metrics(footerFont, painter.device());
            const qreal available = paper.width() - 24.0;
            const qreal leftX = paper.left() + 12.0;
            const qreal baseline = slot_ == PageHeaderFooter::Slot::Header
                ? paper.top() + metrics.ascent() + 5.0
                : paper.bottom() - metrics.descent() - 5.0;
            painter.setClipRect(paper);
            const qreal pointScale = qMax(1.0, painter.device()->logicalDpiY() / 72.0);
            const auto drawBorder = [&](const FooterExpression::BorderLine& border, qreal y) {
                if (!border.enabled) return;
                QColor borderColor(border.color);
                if (!borderColor.isValid()) borderColor = QColor(QStringLiteral("#000000"));
                QPen pen(borderColor);
                pen.setWidthF(qMax(0.5, border.width * pointScale));
                painter.setPen(pen);
                painter.drawLine(QPointF(leftX, y), QPointF(leftX + available, y));
                painter.setPen(QColor(QStringLiteral("#202a27")));
            };
            drawBorder(compiled.style.top, baseline - metrics.ascent() - 2.0 * pointScale);
            drawBorder(compiled.style.bottom, baseline + metrics.descent() + 2.0 * pointScale);
            if (!left.isEmpty()) painter.drawText(QPointF(leftX, baseline), left);
            if (!middle.isEmpty()) {
                const qreal x = leftX + (available - metrics.horizontalAdvance(middle)) / 2.0;
                painter.drawText(QPointF(x, baseline), middle);
            }
            if (!right.isEmpty()) {
                const qreal x = leftX + available - metrics.horizontalAdvance(right);
                painter.drawText(QPointF(x, baseline), right);
            }
            painter.setClipping(false);
        }
    }

private:
    QString expression_;
    PageHeaderFooter::Slot slot_ = PageHeaderFooter::Slot::Footer;
    PageHeaderFooter::NumberFormat format_ = PageHeaderFooter::NumberFormat::Arabic;
    int start_ = 0;
};

FooterSettingsDialog::FooterSettingsDialog(PageHeaderFooter::Slot slot,
    const PageHeaderFooter::FooterScript& script,
    const PageHeaderFooter::PageNumbering& numbering, int sectionIndex, int sectionCount, QWidget* parent)
    : QDialog(parent), slot_(slot),
      partName_(slot == PageHeaderFooter::Slot::Header ? tr("页眉") : tr("页脚"))
{
    setObjectName(QStringLiteral("footerSettingsDialog"));
    setWindowTitle(tr("%1设置").arg(partName_));
    setModal(true);
    setMinimumWidth(780);
    resize(780, 560);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    auto* headerRow = new QHBoxLayout;
    headerRow->setSpacing(8);
    sectionInfo_ = new QLabel(this);
    sectionInfo_->setObjectName(QStringLiteral("pagePanelHint"));
    sectionInfo_->setText(tr("正在编辑第 %1 节 / 共 %2 节 · 光标所在节")
        .arg(qBound(1, sectionIndex + 1, qMax(1, sectionCount))).arg(qMax(1, sectionCount)));
    helpToggle_ = new QToolButton(this);
    helpToggle_->setObjectName(QStringLiteral("footerHelpToggle"));
    helpToggle_->setText(tr("变量、语法与示例 ?"));
    helpToggle_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    helpToggle_->setCheckable(true);
    helpToggle_->setCursor(Qt::PointingHandCursor);
    headerRow->addWidget(sectionInfo_);
    headerRow->addStretch();
    headerRow->addWidget(helpToggle_);
    layout->addLayout(headerRow);

    auto* presetRow = new QHBoxLayout;
    presetRow->setSpacing(7);
    auto* presetLabel = new QLabel(tr("预设"), this);
    presetLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    presetCombo_ = new FooterPresetCombo(this);
    presetCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    savePresetButton_ = new QPushButton(tr("保存…"), this);
    savePresetButton_->setObjectName(QStringLiteral("footerPresetSave"));
    savePresetButton_->setToolTip(tr("把当前%1代码保存为自定义预设").arg(partName_));
    deletePresetButton_ = new QPushButton(tr("删除…"), this);
    deletePresetButton_->setObjectName(QStringLiteral("footerPresetDelete"));
    deletePresetButton_->setToolTip(tr("删除自定义%1预设").arg(partName_));
    presetRow->addWidget(presetLabel);
    presetRow->addWidget(presetCombo_, 1);
    presetRow->addWidget(savePresetButton_);
    presetRow->addWidget(deletePresetButton_);
    layout->addLayout(presetRow);

    auto* codeLabel = new QLabel(tr("%1代码").arg(partName_), this);
    codeLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    layout->addWidget(codeLabel);
    expression_ = new FooterExpressionEdit(this);
    expression_->setAccessibleName(tr("%1表达式").arg(partName_));
    layout->addWidget(expression_);

    auto* statusRow = new QHBoxLayout;
    statusRow->setSpacing(8);
    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("footerStatus"));
    status_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    status_->setWordWrap(true);
    statusRow->addWidget(status_, 1);
    layout->addLayout(statusRow);

    auto* previewLabel = new QLabel(tr("预览示例（代码修改后自动更新）"), this);
    previewLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    layout->addWidget(previewLabel);
    preview_ = new FooterPreviewWidget(this);
    layout->addWidget(preview_);

    helpPanel_ = new QFrame(this);
    helpPanel_->setObjectName(QStringLiteral("footerHelpPanel"));
    auto* helpOuter = new QVBoxLayout(helpPanel_);
    helpOuter->setContentsMargins(4, 4, 4, 4);
    auto* helpScroll = new QScrollArea(helpPanel_);
    helpScroll->setObjectName(QStringLiteral("footerHelpScroll"));
    helpScroll->setFrameShape(QFrame::NoFrame);
    helpScroll->setWidgetResizable(true);
    helpScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    helpScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    helpScroll->setFixedHeight(250);
    helpLabel_ = new QLabel(helpHtml(), helpScroll);
    helpLabel_->setObjectName(QStringLiteral("footerHelpLabel"));
    helpLabel_->setTextFormat(Qt::RichText);
    helpLabel_->setWordWrap(false);
    helpLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    helpLabel_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    helpScroll->setWidget(helpLabel_);
    helpOuter->addWidget(helpScroll);
    helpPanel_->hide();
    layout->addWidget(helpPanel_);

    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    buttons->addStretch();
    cancelButton_ = new QPushButton(tr("取消"), this);
    cancelButton_->setObjectName(QStringLiteral("footerSettingsCancel"));
    okButton_ = new QPushButton(tr("确定"), this);
    okButton_->setObjectName(QStringLiteral("footerSettingsOk"));
    okButton_->setDefault(true);
    buttons->addWidget(cancelButton_);
    buttons->addWidget(okButton_);
    layout->addLayout(buttons);

    expression_->setPlainText(script.expression);
    format_ = numbering.format;
    start_ = numbering.start > 0 ? numbering.start : 0;

    connect(expression_, &QTextEdit::textChanged, this, [this] {
        validate();
    });
    connect(presetCombo_, &QComboBox::activated, this, [this](int index) {
        const auto code = presetCombo_->itemData(index, Qt::UserRole).toString();
        if (!code.isEmpty()) applyPresetExpression(code);
        presetCombo_->setCurrentIndex(-1);
    });
    connect(savePresetButton_, &QPushButton::clicked, this, &FooterSettingsDialog::saveCurrentPreset);
    connect(deletePresetButton_, &QPushButton::clicked, this, &FooterSettingsDialog::deletePreset);
    connect(helpToggle_, &QToolButton::toggled, this, [this](bool checked) {
        helpPanel_->setVisible(checked);
        adjustSize();
    });
    connect(cancelButton_, &QPushButton::clicked, this, &QDialog::reject);
    connect(okButton_, &QPushButton::clicked, this, &QDialog::accept);

    rebuildPresetCombo();
    validate();
}

PageHeaderFooter::FooterScript FooterSettingsDialog::script() const
{
    PageHeaderFooter::FooterScript result;
    result.expression = expression_->toPlainText();
    return result;
}

void FooterSettingsDialog::validate()
{
    const auto expression = expression_->toPlainText();
    QString error;
    if (!expression.trimmed().isEmpty()) {
        const auto compiled = FooterExpression::compile(expression);
        if (!compiled.ok) error = compiled.error;
    }
    hasError_ = !error.isEmpty();
    expression_->setInvalid(hasError_);
    expression_->setToolTip(error);
    okButton_->setEnabled(!hasError_);
    if (!error.isEmpty()) {
        status_->setText(tr("语法错误：%1").arg(error));
        status_->setProperty("state", QStringLiteral("error"));
    } else if (expression.trimmed().isEmpty()) {
        status_->setText(tr("%1为空（留空则不显示%1）").arg(partName_));
        status_->setProperty("state", QStringLiteral("ok"));
    } else {
        status_->setText(tr("语法正确"));
        status_->setProperty("state", QStringLiteral("ok"));
    }
    status_->style()->unpolish(status_);
    status_->style()->polish(status_);
    updatePreview();
}

void FooterSettingsDialog::updatePreview()
{
    if (!preview_) return;
    preview_->setPreview(expression_->toPlainText(), format_, start_, slot_);
}

void FooterSettingsDialog::rebuildPresetCombo()
{
    const QSignalBlocker blocker(presetCombo_);
    presetCombo_->clear();
    struct Preset {
        const char* name;
        const char* expression;
    };
    static const Preset builtIns[] = {
        {"页码", "{PAGE}"},
        {"第 X 页", "第 {PAGE} 页"},
        {"第 X 页 / 共 Y 页", "第 {PAGE} 页 / 共 {PAGES} 页"},
        {"X / Y", "{PAGE} / {PAGES}"},
        {"大写罗马页码", "{PAGE:ROMAN}"},
        {"小写罗马页码", "{PAGE:roman}"},
        {"本节页码", "第 {PAGE} 页 / 共 {SECTION_PAGES} 页"},
        {"节与页码", "第 {SECTION} 节 · 第 {PAGE} 页"},
        {"首页封面", "{\"封面\" if INDEX == 0 else f\"第 {PAGE} 页\"}"},
        {"首页空白", "{\"\" if INDEX == 0 else f\"{PAGE}\"}"},
        {"奇偶左右", "left(f\"奇 {PAGE}\") if PAGE % 2 else right(f\"偶 {PAGE}\")"},
        {"左右分布", "left(f\"第 {PAGE} 页\") + right(f\"共 {PAGES} 页\")"},
        {"共 N 页", "共 {PAGES} 页"},
        {"上方横线", "line_above(f\"第 {PAGE} 页 / 共 {PAGES} 页\")"},
        {"下方横线", "line_below(f\"第 {PAGE} 页 / 共 {PAGES} 页\")"},
    };
    const auto addPreset = [&](const QString& label, const QString& expression) {
        presetCombo_->addItem(label, expression);
        const int index = presetCombo_->count() - 1;
        presetCombo_->setItemData(index, expression, Qt::ToolTipRole);
    };
    for (const auto& preset : builtIns) {
        addPreset(QString::fromUtf8(preset.name), QString::fromUtf8(preset.expression));
    }
    const auto custom = slot_ == PageHeaderFooter::Slot::Header
        ? UserSettings::instance().headerPresets()
        : UserSettings::instance().footerPresets();
    if (!custom.isEmpty()) {
        presetCombo_->insertSeparator(presetCombo_->count());
        for (const auto& preset : custom) {
            addPreset(tr("★ %1").arg(preset.name), preset.expression);
        }
    }
    presetCombo_->setCurrentIndex(-1);
    deletePresetButton_->setEnabled(!custom.isEmpty());
}

void FooterSettingsDialog::applyPresetExpression(const QString& expression)
{
    expression_->setPlainText(expression);
    QTextCursor cursor(expression_->document());
    cursor.movePosition(QTextCursor::End);
    expression_->setTextCursor(cursor);
    expression_->setFocus();
}

void FooterSettingsDialog::saveCurrentPreset()
{
    const auto expression = expression_->toPlainText();
    if (expression.trimmed().isEmpty()) {
        QMessageBox::information(this, tr("保存自定义预设"),
            tr("当前%1为空，请先填写%1代码。").arg(partName_));
        return;
    }
    bool accepted = false;
    const auto name = QInputDialog::getText(this, tr("保存自定义预设"), tr("预设名称"),
        QLineEdit::Normal, QString{}, &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    if (slot_ == PageHeaderFooter::Slot::Header) {
        UserSettings::instance().saveHeaderPreset(name, expression);
    } else {
        UserSettings::instance().saveFooterPreset(name, expression);
    }
    rebuildPresetCombo();
    status_->setText(tr("已保存自定义预设「%1」").arg(name));
    status_->setProperty("state", QStringLiteral("ok"));
    status_->style()->unpolish(status_);
    status_->style()->polish(status_);
}

void FooterSettingsDialog::deletePreset()
{
    const auto custom = slot_ == PageHeaderFooter::Slot::Header
        ? UserSettings::instance().headerPresets()
        : UserSettings::instance().footerPresets();
    if (custom.isEmpty()) return;
    QStringList names;
    for (const auto& preset : custom) names.append(preset.name);
    bool accepted = false;
    const auto name = QInputDialog::getItem(this, tr("删除自定义预设"), tr("选择要删除的预设"),
        names, 0, false, &accepted);
    if (!accepted || name.isEmpty()) return;
    const auto answer = QMessageBox::question(this, tr("删除自定义预设"),
        tr("确定删除自定义预设「%1」？").arg(name), QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    if (slot_ == PageHeaderFooter::Slot::Header) {
        UserSettings::instance().removeHeaderPreset(name);
    } else {
        UserSettings::instance().removeFooterPreset(name);
    }
    rebuildPresetCombo();
}

std::optional<PageHeaderFooter::FooterScript> editFooterSettings(QWidget* parent,
    const PageHeaderFooter::FooterScript& script,
    const PageHeaderFooter::PageNumbering& numbering,
    int sectionIndex, int sectionCount)
{
    FooterSettingsDialog dialog(PageHeaderFooter::Slot::Footer, script, numbering, sectionIndex, sectionCount, parent);
    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
    return dialog.script();
}

std::optional<PageHeaderFooter::FooterScript> editHeaderSettings(QWidget* parent,
    const PageHeaderFooter::FooterScript& script,
    const PageHeaderFooter::PageNumbering& numbering,
    int sectionIndex, int sectionCount)
{
    FooterSettingsDialog dialog(PageHeaderFooter::Slot::Header, script, numbering, sectionIndex, sectionCount, parent);
    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
    return dialog.script();
}
