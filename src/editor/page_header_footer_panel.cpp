#include "page_header_footer_panel.h"
#include "settings/user_settings.h"

#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QStyle>
#include <QSyntaxHighlighter>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace {

class VariableHighlighter final : public QSyntaxHighlighter
{
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    void highlightBlock(const QString& text) override
    {
        static const QRegularExpression variables(
            QStringLiteral("\\b(?:PAGE_TEXT|SECTION_PAGE_INDEX|SECTION_PAGES|SECTION_INDEX|SECTIONS|SECTION|PAGES|INDEX|PAGE)\\b"));
        QTextCharFormat variableFormat;
        variableFormat.setForeground(QColor(QStringLiteral("#1d5b4d")));
        variableFormat.setFontWeight(QFont::Bold);
        for (auto it = variables.globalMatch(text); it.hasNext();) {
            const auto match = it.next();
            setFormat(int(match.capturedStart()), int(match.capturedLength()), variableFormat);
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
body { color: #253431; font-size: 13px; }
code { background: #eef3ef; color: #1d5b4d; }
th { color: #34443d; text-align: left; }
td { vertical-align: top; }
</style>
<b>页脚写法</b><br>
直接输入文字，用 <code>{表达式}</code> 插入动态内容，例如：<br>
<code>第 {PAGE} 页 / 共 {PAGES} 页</code><br>
格式：<code>{PAGE:02d}</code>、<code>{PAGE:roman}</code>、<code>{PAGE:ROMAN}</code><br>
条件：<code>{"封面" if INDEX == 0 else "第 " + PAGE_TEXT + " 页"}</code><br>
也兼容 Python 风格完整表达式，如 <code>f"第 {PAGE} 页"</code>、<code>"奇数" if PAGE % 2 else "偶数"</code>。<br>
点击右侧“预设”可选择内置设计，也可把当前代码保存为自定义预设。<br><br>
<b>可用变量</b><br>
<table border="1" cellspacing="0" cellpadding="4">
<tr><th>变量</th><th>含义</th><th>示例</th></tr>
<tr><td><code>PAGE</code></td><td>当前页真正显示的逻辑页码数值，受本节起始页码影响</td><td><code>{PAGE}</code> → 3</td></tr>
<tr><td><code>PAGE_TEXT</code></td><td>按本节页码格式得到的显示文本</td><td><code>{PAGE_TEXT}</code> → iii</td></tr>
<tr><td><code>PAGES</code></td><td>文档总页数</td><td><code>共 {PAGES} 页</code></td></tr>
<tr><td><code>INDEX</code></td><td>文档物理页下标，从 0 开始，跨分节连续</td><td><code>{INDEX}</code> → 0, 1, 2</td></tr>
<tr><td><code>SECTION</code></td><td>当前节序号，从 1 开始</td><td><code>第 {SECTION} 节</code></td></tr>
<tr><td><code>SECTION_INDEX</code></td><td>当前节序号，从 0 开始</td><td><code>{SECTION_INDEX}</code> → 0</td></tr>
<tr><td><code>SECTIONS</code></td><td>文档总节数</td><td><code>共 {SECTIONS} 节</code></td></tr>
<tr><td><code>SECTION_PAGE_INDEX</code></td><td>当前页在本节内的页下标，从 0 开始</td><td><code>{SECTION_PAGE_INDEX}</code> → 0</td></tr>
<tr><td><code>SECTION_PAGES</code></td><td>当前节总页数</td><td><code>本节共 {SECTION_PAGES} 页</code></td></tr>
</table>
<br>
<b>常用例子</b><br>
首页显示封面：<code>{"封面" if INDEX == 0 else "第 " + PAGE_TEXT + " 页"}</code><br>
奇偶页不同：<code>{"偶 " + PAGE_TEXT if PAGE % 2 == 0 else "奇 " + PAGE_TEXT}</code><br>
每节第一页特殊：<code>{"节首 " + PAGE_TEXT if SECTION_PAGE_INDEX == 0 else PAGE_TEXT}</code>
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
        setFixedHeight(38);
        setLineWrapMode(QTextEdit::NoWrap);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setPlaceholderText(tr("例如：第 {PAGE} 页 / 共 {PAGES} 页"));
        new VariableHighlighter(document());
    }

    void setInvalid(bool invalid)
    {
        if (property("invalid").toBool() == invalid) return;
        setProperty("invalid", invalid);
        style()->unpolish(this);
        style()->polish(this);
    }

protected:
    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            event->accept();
            return;
        }
        QTextEdit::keyPressEvent(event);
    }
};

PageHeaderFooterPanel::PageHeaderFooterPanel(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("pageHeaderFooterPanel"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 7, 18, 8);
    layout->setSpacing(5);

    auto* top = new QHBoxLayout;
    top->setSpacing(8);
    auto* title = new QLabel(tr("页眉页脚"), this);
    title->setObjectName(QStringLiteral("pagePanelTitle"));
    sectionInfo_ = new QLabel(this);
    sectionInfo_->setObjectName(QStringLiteral("pagePanelHint"));
    auto* headerHint = new QLabel(tr("页眉：暂未启用（本版预留）"), this);
    headerHint->setObjectName(QStringLiteral("pagePanelHint"));
    auto* helpButton = new QToolButton(this);
    helpButton->setObjectName(QStringLiteral("pageHelpButton"));
    helpButton->setText(tr("变量与语法 ?"));
    helpButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    helpButton->setCursor(Qt::PointingHandCursor);
    helpMenu_ = new QMenu(this);
    helpMenu_->setObjectName(QStringLiteral("footerHelpMenu"));
    auto* helpLabel = new QLabel(helpHtml(), helpMenu_);
    helpLabel->setObjectName(QStringLiteral("footerHelpLabel"));
    helpLabel->setTextFormat(Qt::RichText);
    helpLabel->setWordWrap(false);
    helpLabel->setMinimumWidth(620);
    helpLabel->setContentsMargins(10, 8, 10, 8);
    auto* helpAction = new QWidgetAction(helpMenu_);
    helpAction->setDefaultWidget(helpLabel);
    helpMenu_->addAction(helpAction);
    helpButton->setMenu(helpMenu_);
    helpButton->setPopupMode(QToolButton::InstantPopup);
    top->addWidget(title);
    top->addWidget(sectionInfo_);
    top->addStretch();
    top->addWidget(helpButton);
    top->addSpacing(6);
    top->addWidget(headerHint);
    layout->addLayout(top);

    auto* contentRow = new QHBoxLayout;
    contentRow->setSpacing(7);
    auto* footerLabel = new QLabel(tr("页脚"), this);
    footerLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    auto* alignLabel = new QLabel(tr("对齐"), this);
    alignLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    alignment_ = new QButtonGroup(this);
    alignment_->setExclusive(true);
    const auto addAlign = [this, contentRow](const QString& text, int id, const QString& objectName) {
        auto* button = new QPushButton(text, this);
        button->setObjectName(objectName);
        button->setCheckable(true);
        button->setFixedWidth(34);
        alignment_->addButton(button, id);
        contentRow->addWidget(button);
    };
    addAlign(tr("左"), 0, QStringLiteral("footerAlignLeft"));
    addAlign(tr("中"), 1, QStringLiteral("footerAlignCenter"));
    addAlign(tr("右"), 2, QStringLiteral("footerAlignRight"));
    expression_ = new FooterExpressionEdit(this);
    expression_->setAccessibleName(tr("页脚表达式"));
    presetMenu_ = new QMenu(this);
    presetMenu_->setObjectName(QStringLiteral("footerPresetMenu"));
    presetMenu_->setToolTipsVisible(true);
    presetButton_ = new QToolButton(this);
    presetButton_->setObjectName(QStringLiteral("footerPresetButton"));
    presetButton_->setText(tr("预设 ▾"));
    presetButton_->setToolTip(tr("打开页脚预设，或把当前代码保存为自定义预设"));
    presetButton_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    presetButton_->setCursor(Qt::PointingHandCursor);
    presetButton_->setMenu(presetMenu_);
    presetButton_->setPopupMode(QToolButton::InstantPopup);
    contentRow->addWidget(footerLabel);
    contentRow->addWidget(alignLabel);
    contentRow->addSpacing(1);
    contentRow->addWidget(expression_, 1);
    contentRow->addWidget(presetButton_);
    layout->addLayout(contentRow);

    auto* statusRow = new QHBoxLayout;
    statusRow->setSpacing(8);
    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("footerStatus"));
    status_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    wordStatus_ = new QLabel(this);
    wordStatus_->setObjectName(QStringLiteral("footerWordStatus"));
    auto* numberingLabel = new QLabel(tr("本节页码"), this);
    numberingLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    restart_ = new QCheckBox(tr("起始"), this);
    restart_->setObjectName(QStringLiteral("pageRestartNumber"));
    restart_->setToolTip(tr("不勾选时续前节；第 1 节默认从 1 开始"));
    startNumber_ = new QSpinBox(this);
    startNumber_->setObjectName(QStringLiteral("pageStartNumber"));
    startNumber_->setRange(1, 9999);
    startNumber_->setValue(1);
    startNumber_->setKeyboardTracking(false);
    auto* formatLabel = new QLabel(tr("格式"), this);
    formatLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    format_ = new QComboBox(this);
    format_->setObjectName(QStringLiteral("pageNumberFormat"));
    format_->addItem(tr("1, 2, 3"), int(PageHeaderFooter::NumberFormat::Arabic));
    format_->addItem(tr("i, ii, iii"), int(PageHeaderFooter::NumberFormat::LowerRoman));
    format_->addItem(tr("I, II, III"), int(PageHeaderFooter::NumberFormat::UpperRoman));
    statusRow->addWidget(status_, 1);
    statusRow->addWidget(wordStatus_);
    statusRow->addSpacing(8);
    statusRow->addWidget(numberingLabel);
    statusRow->addWidget(restart_);
    statusRow->addWidget(startNumber_);
    statusRow->addWidget(formatLabel);
    statusRow->addWidget(format_);
    layout->addLayout(statusRow);

    connect(expression_, &QTextEdit::textChanged, this, [this] {
        if (updating_) return;
        commitScript();
    });
    connect(presetMenu_, &QMenu::aboutToShow, this, &PageHeaderFooterPanel::rebuildPresetMenu);
    connect(alignment_, &QButtonGroup::idClicked, this, [this](int) {
        if (updating_) return;
        commitScript();
    });
    connect(restart_, &QCheckBox::toggled, this, [this](bool checked) {
        if (updating_) return;
        const int start = checked ? startNumber_->value() : 0;
        startNumber_->setEnabled(checked);
        applyNumbering([start](PageHeaderFooter::PageNumbering& numbering) { numbering.start = start; });
    });
    connect(startNumber_, &QSpinBox::valueChanged, this, [this](int value) {
        if (updating_ || !restart_->isChecked()) return;
        applyNumbering([value](PageHeaderFooter::PageNumbering& numbering) { numbering.start = value; });
    });
    connect(format_, &QComboBox::currentIndexChanged, this, [this] {
        if (updating_) return;
        const auto format = static_cast<PageHeaderFooter::NumberFormat>(format_->currentData().toInt());
        applyNumbering([format](PageHeaderFooter::PageNumbering& numbering) { numbering.format = format; });
    });
}

void PageHeaderFooterPanel::setDocument(QTextDocument* document)
{
    document_ = document;
    cursorPosition_ = 0;
    sectionIndex_ = 0;
    refresh();
}

void PageHeaderFooterPanel::setCursorPosition(int position)
{
    cursorPosition_ = position;
    refresh();
}

Qt::Alignment PageHeaderFooterPanel::currentAlignment() const
{
    const int id = alignment_->checkedId();
    if (id == 0) return Qt::AlignLeft;
    if (id == 2) return Qt::AlignRight;
    return Qt::AlignHCenter;
}

void PageHeaderFooterPanel::refresh()
{
    if (!document_) return;
    const QScopedValueRollback updating(updating_, true);
    sectionIndex_ = PageHeaderFooter::sectionIndexAt(*document_, cursorPosition_);
    sectionInfo_->setText(tr("第 %1 节 / 共 %2 节 · 光标所在节")
        .arg(sectionIndex_ + 1).arg(PageHeaderFooter::sectionCount(*document_)));
    const auto script = PageHeaderFooter::footerScript(*document_);
    if (expression_->toPlainText() != script.expression) {
        expression_->setPlainText(script.expression);
    }
    const int alignId = script.alignment.testFlag(Qt::AlignLeft) ? 0
        : script.alignment.testFlag(Qt::AlignRight) ? 2 : 1;
    if (auto* button = alignment_->button(alignId)) button->setChecked(true);
    const auto current = PageHeaderFooter::section(*document_, sectionIndex_);
    const bool restart = current.numbering.start > 0;
    restart_->setChecked(restart);
    startNumber_->setValue(restart ? current.numbering.start : 1);
    startNumber_->setEnabled(restart);
    const int formatIndex = format_->findData(int(current.numbering.format));
    if (formatIndex >= 0) format_->setCurrentIndex(formatIndex);
    updating_ = false;
    updateStatus();
}

void PageHeaderFooterPanel::commitScript()
{
    if (!document_) return;
    PageHeaderFooter::FooterScript script;
    script.expression = expression_->toPlainText();
    script.alignment = currentAlignment();
    if (script == PageHeaderFooter::footerScript(*document_)) return;
    QTextCursor transaction(document_);
    transaction.beginEditBlock();
    PageHeaderFooter::setFooterScript(*document_, script);
    transaction.endEditBlock();
    document_->setModified(true);
    updateStatus();
    emit documentModified();
}

void PageHeaderFooterPanel::updateStatus()
{
    if (!document_) return;
    const auto expression = expression_->toPlainText();
    QString error;
    if (!expression.trimmed().isEmpty()) {
        const auto compiled = FooterExpression::compile(expression);
        if (!compiled.ok) error = compiled.error;
    }
    expression_->setInvalid(!error.isEmpty());
    expression_->setToolTip(error);
    if (!error.isEmpty()) {
        status_->setText(tr("语法错误：%1").arg(error));
        status_->setProperty("state", QStringLiteral("error"));
        wordStatus_->setText(tr("Word 兼容：表达式有误"));
        wordStatus_->setProperty("state", QStringLiteral("error"));
        wordStatus_->setToolTip(error);
    } else if (PageHeaderFooter::footerScript(*document_).isEmpty()) {
        status_->setText(tr("页脚为空（留空则不显示页脚）"));
        status_->setProperty("state", QStringLiteral("ok"));
        wordStatus_->setText(tr("页脚为空"));
        wordStatus_->setProperty("state", QStringLiteral("ok"));
        wordStatus_->setToolTip(QString{});
    } else {
        status_->setText(tr("语法正确"));
        status_->setProperty("state", QStringLiteral("ok"));
        const auto compatibility = PageHeaderFooter::wordCompatibility(*document_);
        if (compatibility.dynamic) {
            wordStatus_->setText(tr("Word 动态兼容"));
            wordStatus_->setProperty("state", QStringLiteral("ok"));
            wordStatus_->setToolTip(tr("导出 DOCX 时生成原生 Word 域，Word 中会自动更新"));
        } else {
            wordStatus_->setText(tr("Word 兼容：受限"));
            wordStatus_->setProperty("state", QStringLiteral("warning"));
            wordStatus_->setToolTip(compatibility.reason);
        }
    }
    for (auto* label : {status_, wordStatus_}) {
        label->style()->unpolish(label);
        label->style()->polish(label);
    }
}

void PageHeaderFooterPanel::applyNumbering(const std::function<void(PageHeaderFooter::PageNumbering&)>& edit)
{
    if (!document_) return;
    auto current = PageHeaderFooter::section(*document_, sectionIndex_);
    edit(current.numbering);
    QTextCursor transaction(document_);
    transaction.beginEditBlock();
    PageHeaderFooter::setSection(*document_, sectionIndex_, current);
    transaction.endEditBlock();
    document_->setModified(true);
    updateStatus();
    emit documentModified();
}

void PageHeaderFooterPanel::rebuildPresetMenu()
{
    presetMenu_->clear();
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
        {"本节页码", "第 {SECTION_PAGE_INDEX + 1} 页 / 共 {SECTION_PAGES} 页"},
        {"节与页码", "第 {SECTION} 节 · 第 {PAGE} 页"},
        {"首页封面", "{\"封面\" if INDEX == 0 else \"第 \" + PAGE_TEXT + \" 页\"}"},
        {"首页空白", "{ \"\" if INDEX == 0 else PAGE_TEXT }"},
        {"奇偶页不同", "{\"偶 \" + PAGE_TEXT if PAGE % 2 == 0 else \"奇 \" + PAGE_TEXT}"},
        {"共 N 页", "共 {PAGES} 页"},
    };
    const auto current = expression_ ? expression_->toPlainText() : QString{};
    const auto addPresetAction = [&](QMenu* menu, const QString& label, const QString& expression) {
        auto* action = menu->addAction(label);
        action->setToolTip(expression);
        action->setCheckable(true);
        action->setChecked(current == expression);
        connect(action, &QAction::triggered, this, [this, expression] {
            applyPresetExpression(expression);
        });
        return action;
    };
    for (const auto& preset : builtIns) {
        addPresetAction(presetMenu_, QString::fromUtf8(preset.name), QString::fromUtf8(preset.expression));
    }
    const auto custom = UserSettings::instance().footerPresets();
    if (!custom.isEmpty()) {
        presetMenu_->addSeparator();
        for (const auto& preset : custom) {
            addPresetAction(presetMenu_, tr("★ %1").arg(preset.name), preset.expression);
        }
    }
    presetMenu_->addSeparator();
    auto* save = presetMenu_->addAction(tr("保存当前为自定义预设…"));
    connect(save, &QAction::triggered, this, &PageHeaderFooterPanel::saveCurrentPreset);
    if (!custom.isEmpty()) {
        auto* removeMenu = presetMenu_->addMenu(tr("删除自定义预设"));
        for (const auto& preset : custom) {
            auto* action = removeMenu->addAction(preset.name);
            connect(action, &QAction::triggered, this, [this, name = preset.name] {
                removePreset(name);
            });
        }
    }
}

void PageHeaderFooterPanel::applyPresetExpression(const QString& expression)
{
    if (!expression_) return;
    expression_->setPlainText(expression);
    QTextCursor cursor(expression_->document());
    cursor.movePosition(QTextCursor::End);
    expression_->setTextCursor(cursor);
    expression_->setFocus();
}

void PageHeaderFooterPanel::saveCurrentPreset()
{
    if (!expression_) return;
    const auto expression = expression_->toPlainText();
    if (expression.trimmed().isEmpty()) {
        QMessageBox::information(this, tr("保存自定义预设"), tr("当前页脚为空，请先填写页脚代码。"));
        return;
    }
    bool accepted = false;
    const auto name = QInputDialog::getText(this, tr("保存自定义预设"), tr("预设名称"),
        QLineEdit::Normal, QString{}, &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    UserSettings::instance().saveFooterPreset(name, expression);
    if (status_) {
        status_->setText(tr("已保存自定义预设「%1」").arg(name));
        status_->setProperty("state", QStringLiteral("ok"));
        status_->style()->unpolish(status_);
        status_->style()->polish(status_);
    }
}

void PageHeaderFooterPanel::removePreset(const QString& name)
{
    const auto answer = QMessageBox::question(this, tr("删除自定义预设"),
        tr("确定删除自定义预设「%1」？").arg(name), QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    UserSettings::instance().removeFooterPreset(name);
}
