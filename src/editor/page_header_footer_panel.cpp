#include "page_header_footer_panel.h"
#include "settings/user_settings.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QRegularExpression>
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
            QStringLiteral("\\b(?:PAGE_TEXT|SECTION_PAGE_INDEX|SECTION_PAGES|SECTION_INDEX|SECTIONS|SECTION|PAGES|INDEX|PAGE)\\b"));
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
body { color: #253431; font-size: 13px; }
code { background: #eef3ef; color: #1d5b4d; }
th { color: #34443d; text-align: left; }
td { vertical-align: top; }
</style>
<b>页脚写法</b><br>
直接输入文字，用 <code>{表达式}</code> 插入动态内容，默认居中：<code>第 {PAGE} 页 / 共 {PAGES} 页</code><br>
用布局函数指定左 / 中 / 右，可多行书写：<br>
<code>left("奇 " + PAGE_TEXT) if PAGE % 2 else right("偶 " + PAGE_TEXT)</code><br>
多栏组合：<code>left("第 " + PAGE_TEXT + " 页") + right(f"共 {PAGES} 页")</code><br>
<code>left()</code>、<code>middle()</code>、<code>right()</code> <b>不能互相嵌套</b>；格式：<code>{PAGE:02d}</code>、<code>{PAGE:roman}</code>、<code>{PAGE:ROMAN}</code>。<br>
条件：<code>{"封面" if INDEX == 0 else "第 " + PAGE_TEXT + " 页"}</code><br>
也兼容 Python 风格完整表达式。预设可悬停查看代码，也可保存当前代码为自定义预设。<br><br>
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
奇数页靠左、偶数页靠右：<code>left("奇 " + PAGE_TEXT) if PAGE % 2 else right("偶 " + PAGE_TEXT)</code><br>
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
        setFixedHeight(104);
        setLineWrapMode(QTextEdit::NoWrap);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setPlaceholderText(tr("例如：第 {PAGE} 页 / 共 {PAGES} 页\n或：left(\"奇 \" + PAGE_TEXT) if PAGE % 2 else right(\"偶 \" + PAGE_TEXT)"));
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

PageHeaderFooterPanel::PageHeaderFooterPanel(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("pageHeaderFooterPanel"));
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(18, 7, 18, 8);
    layout->setSpacing(8);

    auto* title = new QLabel(tr("页眉页脚"), this);
    title->setObjectName(QStringLiteral("pagePanelTitle"));
    sectionInfo_ = new QLabel(this);
    sectionInfo_->setObjectName(QStringLiteral("pagePanelHint"));
    summary_ = new QLabel(this);
    summary_->setObjectName(QStringLiteral("footerSummary"));
    summary_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    summary_->setMinimumWidth(80);
    auto* headerHint = new QLabel(tr("页眉：暂未启用（本版预留）"), this);
    headerHint->setObjectName(QStringLiteral("pagePanelHint"));
    settingsButton_ = new QToolButton(this);
    settingsButton_->setObjectName(QStringLiteral("footerSettingsButton"));
    settingsButton_->setText(tr("页脚设置"));
    settingsButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    settingsButton_->setArrowType(Qt::DownArrow);
    settingsButton_->setCursor(Qt::PointingHandCursor);
    settingsButton_->setToolTip(tr("编辑页脚代码、预设、页码设置及语法说明"));
    layout->addWidget(title);
    layout->addWidget(sectionInfo_);
    layout->addSpacing(4);
    layout->addWidget(summary_, 1);
    layout->addWidget(headerHint);
    layout->addWidget(settingsButton_);
    layout->addStretch(0);

    popup_ = new QFrame(window());
    popup_->setObjectName(QStringLiteral("footerSettingsPopup"));
    popup_->hide();
    auto* popupLayout = new QVBoxLayout(popup_);
    popupLayout->setContentsMargins(14, 12, 14, 12);
    popupLayout->setSpacing(7);

    auto* popupHeader = new QHBoxLayout;
    popupHeader->setSpacing(8);
    auto* popupTitle = new QLabel(tr("页脚设置"), popup_);
    popupTitle->setObjectName(QStringLiteral("pagePanelTitle"));
    helpToggle_ = new QToolButton(popup_);
    helpToggle_->setObjectName(QStringLiteral("footerHelpToggle"));
    helpToggle_->setText(tr("变量、语法与示例 ?"));
    helpToggle_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    helpToggle_->setCheckable(true);
    helpToggle_->setCursor(Qt::PointingHandCursor);
    popupHeader->addWidget(popupTitle);
    popupHeader->addStretch();
    popupHeader->addWidget(helpToggle_);
    popupLayout->addLayout(popupHeader);

    auto* presetRow = new QHBoxLayout;
    presetRow->setSpacing(7);
    auto* presetLabel = new QLabel(tr("预设"), popup_);
    presetLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    presetCombo_ = new FooterPresetCombo(popup_);
    presetCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    savePresetButton_ = new QPushButton(tr("保存…"), popup_);
    savePresetButton_->setObjectName(QStringLiteral("footerPresetSave"));
    savePresetButton_->setToolTip(tr("把当前页脚代码保存为自定义预设"));
    deletePresetButton_ = new QPushButton(tr("删除…"), popup_);
    deletePresetButton_->setObjectName(QStringLiteral("footerPresetDelete"));
    deletePresetButton_->setToolTip(tr("删除自定义预设"));
    presetRow->addWidget(presetLabel);
    presetRow->addWidget(presetCombo_, 1);
    presetRow->addWidget(savePresetButton_);
    presetRow->addWidget(deletePresetButton_);
    popupLayout->addLayout(presetRow);

    expression_ = new FooterExpressionEdit(popup_);
    expression_->setAccessibleName(tr("页脚表达式"));
    popupLayout->addWidget(expression_);

    auto* statusRow = new QHBoxLayout;
    statusRow->setSpacing(8);
    status_ = new QLabel(popup_);
    status_->setObjectName(QStringLiteral("footerStatus"));
    status_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* numberingLabel = new QLabel(tr("本节页码"), popup_);
    numberingLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    restart_ = new QCheckBox(tr("起始"), popup_);
    restart_->setObjectName(QStringLiteral("pageRestartNumber"));
    restart_->setToolTip(tr("不勾选时续前节；第 1 节默认从 1 开始"));
    startNumber_ = new QSpinBox(popup_);
    startNumber_->setObjectName(QStringLiteral("pageStartNumber"));
    startNumber_->setRange(1, 9999);
    startNumber_->setValue(1);
    startNumber_->setKeyboardTracking(false);
    auto* formatLabel = new QLabel(tr("格式"), popup_);
    formatLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    format_ = new QComboBox(popup_);
    format_->setObjectName(QStringLiteral("pageNumberFormat"));
    format_->addItem(tr("1, 2, 3"), int(PageHeaderFooter::NumberFormat::Arabic));
    format_->addItem(tr("i, ii, iii"), int(PageHeaderFooter::NumberFormat::LowerRoman));
    format_->addItem(tr("I, II, III"), int(PageHeaderFooter::NumberFormat::UpperRoman));
    statusRow->addWidget(status_, 1);
    statusRow->addSpacing(8);
    statusRow->addWidget(numberingLabel);
    statusRow->addWidget(restart_);
    statusRow->addWidget(startNumber_);
    statusRow->addWidget(formatLabel);
    statusRow->addWidget(format_);
    popupLayout->addLayout(statusRow);

    helpPanel_ = new QFrame(popup_);
    helpPanel_->setObjectName(QStringLiteral("footerHelpPanel"));
    auto* helpLayout = new QVBoxLayout(helpPanel_);
    helpLayout->setContentsMargins(8, 6, 8, 6);
    auto* helpLabel = new QLabel(helpHtml(), helpPanel_);
    helpLabel->setObjectName(QStringLiteral("footerHelpLabel"));
    helpLabel->setTextFormat(Qt::RichText);
    helpLabel->setWordWrap(false);
    helpLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    helpLayout->addWidget(helpLabel);
    helpPanel_->hide();
    popupLayout->addWidget(helpPanel_);

    connect(settingsButton_, &QToolButton::clicked, this, &PageHeaderFooterPanel::toggleSettingsPopup);
    connect(expression_, &QTextEdit::textChanged, this, [this] {
        if (updating_) return;
        commitScript();
    });
    connect(presetCombo_, &QComboBox::activated, this, [this](int index) {
        const auto expression = presetCombo_->itemData(index, Qt::UserRole).toString();
        if (!expression.isEmpty()) applyPresetExpression(expression);
        presetCombo_->setCurrentIndex(-1);
    });
    connect(savePresetButton_, &QPushButton::clicked, this, &PageHeaderFooterPanel::saveCurrentPreset);
    connect(deletePresetButton_, &QPushButton::clicked, this, &PageHeaderFooterPanel::deletePreset);
    connect(helpToggle_, &QToolButton::toggled, this, [this](bool checked) {
        helpPanel_->setVisible(checked);
        if (popup_->isVisible()) {
            positionSettingsPopup();
            popup_->raise();
        }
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
    qApp->installEventFilter(this);
}

PageHeaderFooterPanel::~PageHeaderFooterPanel()
{
    qApp->removeEventFilter(this);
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

void PageHeaderFooterPanel::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateSummary();
}

bool PageHeaderFooterPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (!popup_ || !popup_->isVisible()) return QWidget::eventFilter(watched, event);
    const auto type = event->type();
    if (type == QEvent::MouseButtonPress) {
        if (QApplication::activePopupWidget()) return false;
        auto* widget = qobject_cast<QWidget*>(watched);
        if (!widget) return false;
        if (widget == popup_ || popup_->isAncestorOf(widget)
            || widget == settingsButton_ || settingsButton_->isAncestorOf(widget)) {
            return false;
        }
        hideSettingsPopup();
    } else if (type == QEvent::KeyPress) {
        if (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape && !QApplication::activePopupWidget()) {
            hideSettingsPopup();
            settingsButton_->setFocus();
            return true;
        }
    } else if (type == QEvent::ApplicationDeactivate) {
        hideSettingsPopup();
    } else if ((type == QEvent::Move || type == QEvent::Resize) && watched == window()) {
        hideSettingsPopup();
    }
    return QWidget::eventFilter(watched, event);
}

void PageHeaderFooterPanel::toggleSettingsPopup()
{
    if (!popup_) return;
    if (popup_->isVisible()) {
        hideSettingsPopup();
        return;
    }
    refresh();
    rebuildPresetCombo();
    helpToggle_->setChecked(false);
    helpPanel_->hide();
    positionSettingsPopup();
    popup_->show();
    popup_->raise();
    expression_->setFocus();
}

void PageHeaderFooterPanel::hideSettingsPopup()
{
    if (popup_ && popup_->isVisible()) popup_->hide();
    QToolTip::hideText();
}

void PageHeaderFooterPanel::positionSettingsPopup()
{
    if (!popup_ || !window()) return;
    const int width = qMax(460, qMin(780, window()->width() - 24));
    popup_->setFixedWidth(width);
    popup_->adjustSize();
    const int height = popup_->sizeHint().height();
    const QPoint anchor = settingsButton_->mapTo(window(), QPoint(settingsButton_->width(), settingsButton_->height() + 2));
    const int x = qBound(8, anchor.x() - width, qMax(8, window()->width() - width - 8));
    const int y = qBound(8, anchor.y(), qMax(8, window()->height() - height - 8));
    popup_->move(x, y);
}

void PageHeaderFooterPanel::refresh()
{
    if (!document_) return;
    const QScopedValueRollback updating(updating_, true);
    sectionIndex_ = PageHeaderFooter::sectionIndexAt(*document_, cursorPosition_);
    sectionInfo_->setText(tr("第 %1 节 / 共 %2 节")
        .arg(sectionIndex_ + 1).arg(PageHeaderFooter::sectionCount(*document_)));
    const auto script = PageHeaderFooter::footerScript(*document_);
    if (expression_->toPlainText() != script.expression) {
        expression_->setPlainText(script.expression);
    }
    const auto current = PageHeaderFooter::section(*document_, sectionIndex_);
    const bool restart = current.numbering.start > 0;
    restart_->setChecked(restart);
    startNumber_->setValue(restart ? current.numbering.start : 1);
    startNumber_->setEnabled(restart);
    const int formatIndex = format_->findData(int(current.numbering.format));
    if (formatIndex >= 0) format_->setCurrentIndex(formatIndex);
    updating_ = false;
    updateSummary();
    updateStatus();
}

void PageHeaderFooterPanel::updateSummary()
{
    if (!document_ || !summary_) return;
    const auto script = PageHeaderFooter::footerScript(*document_);
    const auto text = script.isEmpty() ? tr("未设置") : script.expression.simplified();
    const int available = qMax(80, summary_->width());
    summary_->setText(tr("页脚：%1").arg(fontMetrics().elidedText(text, Qt::ElideRight, available - 42)));
    summary_->setToolTip(script.expression);
}

void PageHeaderFooterPanel::commitScript()
{
    if (!document_) return;
    PageHeaderFooter::FooterScript script;
    script.expression = expression_->toPlainText();
    if (script == PageHeaderFooter::footerScript(*document_)) return;
    QTextCursor transaction(document_);
    transaction.beginEditBlock();
    PageHeaderFooter::setFooterScript(*document_, script);
    transaction.endEditBlock();
    document_->setModified(true);
    updateSummary();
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
    } else if (PageHeaderFooter::footerScript(*document_).isEmpty()) {
        status_->setText(tr("页脚为空（留空则不显示页脚）"));
        status_->setProperty("state", QStringLiteral("ok"));
    } else {
        status_->setText(tr("语法正确"));
        status_->setProperty("state", QStringLiteral("ok"));
    }
    status_->style()->unpolish(status_);
    status_->style()->polish(status_);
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
    updateSummary();
    updateStatus();
    emit documentModified();
}

void PageHeaderFooterPanel::rebuildPresetCombo()
{
    if (!presetCombo_) return;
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
        {"本节页码", "第 {SECTION_PAGE_INDEX + 1} 页 / 共 {SECTION_PAGES} 页"},
        {"节与页码", "第 {SECTION} 节 · 第 {PAGE} 页"},
        {"首页封面", "{\"封面\" if INDEX == 0 else \"第 \" + PAGE_TEXT + \" 页\"}"},
        {"首页空白", "{\"\" if INDEX == 0 else PAGE_TEXT}"},
        {"奇偶左右", "left(\"奇 \" + PAGE_TEXT) if PAGE % 2 else right(\"偶 \" + PAGE_TEXT)"},
        {"左右分布", "left(\"第 \" + PAGE_TEXT + \" 页\") + right(f\"共 {PAGES} 页\")"},
        {"共 N 页", "共 {PAGES} 页"},
    };
    const auto addPreset = [&](const QString& label, const QString& expression) {
        presetCombo_->addItem(label, expression);
        const int index = presetCombo_->count() - 1;
        presetCombo_->setItemData(index, expression, Qt::ToolTipRole);
    };
    for (const auto& preset : builtIns) {
        addPreset(QString::fromUtf8(preset.name), QString::fromUtf8(preset.expression));
    }
    const auto custom = UserSettings::instance().footerPresets();
    if (!custom.isEmpty()) {
        presetCombo_->insertSeparator(presetCombo_->count());
        for (const auto& preset : custom) {
            addPreset(tr("★ %1").arg(preset.name), preset.expression);
        }
    }
    presetCombo_->setCurrentIndex(-1);
    deletePresetButton_->setEnabled(!custom.isEmpty());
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
    rebuildPresetCombo();
    if (status_) {
        status_->setText(tr("已保存自定义预设「%1」").arg(name));
        status_->setProperty("state", QStringLiteral("ok"));
        status_->style()->unpolish(status_);
        status_->style()->polish(status_);
    }
    if (popup_->isVisible()) {
        positionSettingsPopup();
        popup_->raise();
    }
}

void PageHeaderFooterPanel::deletePreset()
{
    const auto custom = UserSettings::instance().footerPresets();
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
    UserSettings::instance().removeFooterPreset(name);
    rebuildPresetCombo();
}
