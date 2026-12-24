#include "page_header_footer_panel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QStyle>
#include <QSyntaxHighlighter>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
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
        static const QRegularExpression strings(QStringLiteral(R"((?:f)?\"(?:\\.|[^\"\\])*\")"));
        QTextCharFormat stringFormat;
        stringFormat.setForeground(QColor(QStringLiteral("#7a4e2d")));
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

}

class FooterExpressionEdit final : public QTextEdit
{
public:
    explicit FooterExpressionEdit(QWidget* parent = nullptr) : QTextEdit(parent)
    {
        setObjectName(QStringLiteral("footerExpressionEdit"));
        setAcceptRichText(false);
        setFixedHeight(36);
        setLineWrapMode(QTextEdit::NoWrap);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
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
    top->addWidget(title);
    top->addWidget(sectionInfo_);
    top->addStretch();
    top->addWidget(headerHint);
    layout->addLayout(top);

    auto* grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(4);
    const auto addZone = [this, grid](int row, const QString& labelText, const QString& objectName,
                                      const QString& placeholder, FooterExpressionEdit*& edit) {
        auto* label = new QLabel(labelText, this);
        label->setObjectName(QStringLiteral("pagePanelZoneLabel"));
        label->setFixedWidth(24);
        edit = new FooterExpressionEdit(this);
        edit->setObjectName(objectName);
        edit->setAccessibleName(tr("%1页脚表达式").arg(labelText));
        edit->setPlaceholderText(placeholder);
        grid->addWidget(label, row, 0);
        grid->addWidget(edit, row, 1);
    };
    addZone(0, tr("左"), QStringLiteral("footerLeftEdit"), tr("留空表示不显示左侧页脚"), left_);
    addZone(1, tr("中"), QStringLiteral("footerCenterEdit"), tr("例如：f\"第 {PAGE} 页 / 共 {PAGES} 页\""), center_);
    addZone(2, tr("右"), QStringLiteral("footerRightEdit"), tr("例如：f\"{PAGE_TEXT}\""), right_);
    grid->setColumnStretch(1, 1);
    layout->addLayout(grid);

    auto* statusRow = new QHBoxLayout;
    statusRow->setSpacing(8);
    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("footerStatus"));
    status_->setWordWrap(false);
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

    variableHint_ = new QLabel(tr("变量：PAGE  PAGE_TEXT  PAGES  INDEX  SECTION  SECTION_INDEX  SECTIONS  SECTION_PAGE_INDEX  SECTION_PAGES"), this);
    variableHint_->setObjectName(QStringLiteral("pagePanelHint"));
    variableHint_->setToolTip(tr("PAGE=显示逻辑页码数值，PAGE_TEXT=按本节格式显示的页码，PAGES=总页数，INDEX=物理页下标(从0)，SECTION=节序号(从1)，"
        "SECTION_INDEX=节序号(从0)，SECTIONS=总节数，SECTION_PAGE_INDEX=本节内页下标(从0)，SECTION_PAGES=本节总页数"));
    layout->addWidget(variableHint_);

    for (auto* edit : {left_, center_, right_}) {
        connect(edit, &QTextEdit::textChanged, this, [this] {
            if (updating_) return;
            commitScript();
        });
    }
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

void PageHeaderFooterPanel::refresh()
{
    if (!document_) return;
    const QScopedValueRollback updating(updating_, true);
    sectionIndex_ = PageHeaderFooter::sectionIndexAt(*document_, cursorPosition_);
    sectionInfo_->setText(tr("第 %1 节 / 共 %2 节 · 光标所在节")
        .arg(sectionIndex_ + 1).arg(PageHeaderFooter::sectionCount(*document_)));
    const auto script = PageHeaderFooter::footerScript(*document_);
    const auto setText = [](FooterExpressionEdit* edit, const QString& text) {
        if (edit->toPlainText() != text) edit->setPlainText(text);
    };
    setText(left_, script.left);
    setText(center_, script.center);
    setText(right_, script.right);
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
    script.left = left_->toPlainText();
    script.center = center_->toPlainText();
    script.right = right_->toPlainText();
    const auto current = PageHeaderFooter::footerScript(*document_);
    if (script == current) return;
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
    FooterExpressionEdit* edits[] = {left_, center_, right_};
    const QString names[] = {tr("左"), tr("中"), tr("右")};
    QString firstError;
    bool anyInvalid = false;
    for (int index = 0; index < 3; ++index) {
        const auto text = edits[index]->toPlainText();
        QString error;
        if (!text.trimmed().isEmpty()) {
            const auto compiled = FooterExpression::compile(text);
            if (!compiled.ok) {
                error = compiled.error;
                if (firstError.isEmpty()) firstError = names[index] + QStringLiteral("：") + error;
            }
        }
        edits[index]->setInvalid(!error.isEmpty());
        edits[index]->setToolTip(error.isEmpty() ? QString{} : error);
        anyInvalid |= !error.isEmpty();
    }
    const auto script = PageHeaderFooter::footerScript(*document_);
    if (anyInvalid) {
        status_->setText(firstError);
        status_->setProperty("state", QStringLiteral("error"));
        wordStatus_->setText(tr("Word 兼容：表达式有误"));
        wordStatus_->setProperty("state", QStringLiteral("error"));
        wordStatus_->setToolTip(firstError);
    } else {
        status_->setText(tr("语法正确"));
        status_->setProperty("state", QStringLiteral("ok"));
        if (script.isEmpty()) {
            wordStatus_->setText(tr("页脚为空"));
            wordStatus_->setProperty("state", QStringLiteral("ok"));
            wordStatus_->setToolTip(QString{});
        } else {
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
