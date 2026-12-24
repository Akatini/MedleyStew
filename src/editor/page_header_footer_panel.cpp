#include "page_header_footer_panel.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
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

PageHeaderFooter::Slot* slotFor(PageHeaderFooter::Section& section, PageHeaderFooter::Variant variant)
{
    if (variant == PageHeaderFooter::Variant::First) return &section.footerFirst;
    if (variant == PageHeaderFooter::Variant::Even) return &section.footerEven;
    return &section.footer;
}

const PageHeaderFooter::Slot* slotFor(const PageHeaderFooter::Section& section, PageHeaderFooter::Variant variant)
{
    if (variant == PageHeaderFooter::Variant::First) return &section.footerFirst;
    if (variant == PageHeaderFooter::Variant::Even) return &section.footerEven;
    return &section.footer;
}

PageHeaderFooter::Content parseContent(const QString& text, Qt::Alignment alignment)
{
    PageHeaderFooter::Content content;
    content.alignment = alignment;
    QString buffer;
    const auto flush = [&] {
        if (!buffer.isEmpty()) {
            content.runs.append(PageHeaderFooter::Run{PageHeaderFooter::RunType::Text, std::exchange(buffer, {})});
        }
    };
    for (qsizetype index = 0; index < text.size();) {
        if (text.mid(index).startsWith(QStringLiteral("{PAGE}"))) {
            flush();
            content.runs.append(PageHeaderFooter::Run{PageHeaderFooter::RunType::PageNumber, {}});
            index += 6;
        } else if (text.mid(index).startsWith(QStringLiteral("{NUMPAGES}"))) {
            flush();
            content.runs.append(PageHeaderFooter::Run{PageHeaderFooter::RunType::TotalPages, {}});
            index += 10;
        } else {
            buffer += text.at(index++);
        }
    }
    flush();
    return content;
}

class FieldHighlighter final : public QSyntaxHighlighter
{
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    void highlightBlock(const QString& text) override
    {
        static const QRegularExpression fields(QStringLiteral("\\{(?:PAGE|NUMPAGES)\\}"));
        for (auto it = fields.globalMatch(text); it.hasNext();) {
            const auto match = it.next();
            QTextCharFormat format;
            format.setForeground(QColor(QStringLiteral("#1d5b4d")));
            format.setBackground(QColor(QStringLiteral("#d9ece4")));
            format.setFontWeight(QFont::Bold);
            setFormat(int(match.capturedStart()), int(match.capturedLength()), format);
        }
    }
};

}

class PageContentEdit final : public QTextEdit
{
public:
    explicit PageContentEdit(QWidget* parent = nullptr) : QTextEdit(parent)
    {
        setObjectName(QStringLiteral("pageContentEdit"));
        setAcceptRichText(false);
        setFixedHeight(42);
        setLineWrapMode(QTextEdit::NoWrap);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setPlaceholderText(tr("输入页脚文字，或插入 {PAGE} / {NUMPAGES}"));
        new FieldHighlighter(document());
    }

    void insertToken(const QString& token)
    {
        insertPlainText(token);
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
    layout->setSpacing(6);

    auto* top = new QHBoxLayout;
    top->setSpacing(8);
    auto* title = new QLabel(tr("页眉页脚"), this);
    title->setObjectName(QStringLiteral("pagePanelTitle"));
    sectionInfo_ = new QLabel(this);
    sectionInfo_->setObjectName(QStringLiteral("pagePanelHint"));
    enabled_ = new QCheckBox(tr("启用页脚页码"), this);
    enabled_->setObjectName(QStringLiteral("pageFooterEnabled"));
    firstDifferent_ = new QCheckBox(tr("首页不同"), this);
    firstDifferent_->setObjectName(QStringLiteral("pageFirstDifferent"));
    oddEvenDifferent_ = new QCheckBox(tr("奇偶页不同"), this);
    oddEvenDifferent_->setObjectName(QStringLiteral("pageOddEvenDifferent"));
    auto* headerHint = new QLabel(tr("页眉：暂未启用（本版预留）"), this);
    headerHint->setObjectName(QStringLiteral("pagePanelHint"));
    top->addWidget(title);
    top->addWidget(sectionInfo_);
    top->addSpacing(8);
    top->addWidget(enabled_);
    top->addWidget(firstDifferent_);
    top->addWidget(oddEvenDifferent_);
    top->addStretch();
    top->addWidget(headerHint);
    layout->addLayout(top);

    auto* footerRow = new QHBoxLayout;
    footerRow->setSpacing(7);
    auto* footerLabel = new QLabel(tr("页脚"), this);
    footerLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    variant_ = new QComboBox(this);
    variant_->setObjectName(QStringLiteral("pageFooterVariant"));
    variant_->addItem(tr("默认页脚（奇数页/默认）"), int(PageHeaderFooter::Variant::Default));
    variant_->addItem(tr("首页页脚"), int(PageHeaderFooter::Variant::First));
    variant_->addItem(tr("偶数页页脚"), int(PageHeaderFooter::Variant::Even));
    variant_->setMinimumWidth(166);
    alignment_ = new QButtonGroup(this);
    alignment_->setExclusive(true);
    const auto addAlign = [this, footerRow](const QString& text, int id) {
        auto* button = new QPushButton(text, this);
        button->setObjectName(QStringLiteral("pageFooterAlign"));
        button->setCheckable(true);
        alignment_->addButton(button, id);
        footerRow->addWidget(button);
    };
    footerRow->addWidget(footerLabel);
    footerRow->addWidget(variant_);
    addAlign(tr("左"), 0);
    addAlign(tr("中"), 1);
    addAlign(tr("右"), 2);
    preset_ = new QComboBox(this);
    preset_->setObjectName(QStringLiteral("pageFooterPreset"));
    preset_->addItem(tr("自定义"), QString{});
    preset_->addItem(tr("1"), QStringLiteral("{PAGE}"));
    preset_->addItem(tr("第 1 页"), QStringLiteral("第 {PAGE} 页"));
    preset_->addItem(tr("第 1 页 / 共 N 页"), QStringLiteral("第 {PAGE} 页 / 共 {NUMPAGES} 页"));
    footerRow->addWidget(preset_);
    footerRow->addStretch();
    layout->addLayout(footerRow);

    auto* editRow = new QHBoxLayout;
    editRow->setSpacing(7);
    content_ = new PageContentEdit(this);
    content_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    insertPage_ = new QPushButton(tr("插入页码"), this);
    insertTotal_ = new QPushButton(tr("插入总页数"), this);
    insertPage_->setObjectName(QStringLiteral("pageInsertField"));
    insertTotal_->setObjectName(QStringLiteral("pageInsertField"));
    insertPage_->setToolTip(tr("在当前光标处插入自动页码字段 {PAGE}"));
    insertTotal_->setToolTip(tr("在当前光标处插入自动总页数字段 {NUMPAGES}"));
    editRow->addWidget(content_, 1);
    editRow->addWidget(insertPage_);
    editRow->addWidget(insertTotal_);
    layout->addLayout(editRow);

    auto* linkRow = new QHBoxLayout;
    linkRow->setSpacing(7);
    linkBadge_ = new QLabel(this);
    linkBadge_->setObjectName(QStringLiteral("footerLinkBadge"));
    linkAction_ = new QPushButton(this);
    linkAction_->setObjectName(QStringLiteral("pageFooterLinkAction"));
    linkDefaultAction_ = new QPushButton(tr("与默认页脚相同"), this);
    linkDefaultAction_->setObjectName(QStringLiteral("pageFooterLinkAction"));
    hint_ = new QLabel(this);
    hint_->setObjectName(QStringLiteral("pagePanelHint"));
    auto* restartLabel = new QLabel(tr("起始页码"), this);
    restartLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    restart_ = new QCheckBox(this);
    restart_->setObjectName(QStringLiteral("pageRestartNumber"));
    restart_->setToolTip(tr("不勾选时续前节；第 1 节默认从 1 开始"));
    startNumber_ = new QSpinBox(this);
    startNumber_->setObjectName(QStringLiteral("pageStartNumber"));
    startNumber_->setRange(1, 9999);
    startNumber_->setValue(1);
    startNumber_->setKeyboardTracking(false);
    auto* formatLabel = new QLabel(tr("页码格式"), this);
    formatLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    format_ = new QComboBox(this);
    format_->setObjectName(QStringLiteral("pageNumberFormat"));
    format_->addItem(tr("1, 2, 3"), int(PageHeaderFooter::NumberFormat::Arabic));
    format_->addItem(tr("i, ii, iii"), int(PageHeaderFooter::NumberFormat::LowerRoman));
    format_->addItem(tr("I, II, III"), int(PageHeaderFooter::NumberFormat::UpperRoman));
    linkRow->addWidget(linkBadge_);
    linkRow->addWidget(linkAction_);
    linkRow->addWidget(linkDefaultAction_);
    linkRow->addWidget(hint_, 1);
    linkRow->addWidget(restartLabel);
    linkRow->addWidget(restart_);
    linkRow->addWidget(startNumber_);
    linkRow->addWidget(formatLabel);
    linkRow->addWidget(format_);
    layout->addLayout(linkRow);

    connect(enabled_, &QCheckBox::toggled, this, [this](bool checked) {
        if (updating_) return;
        applyDocumentEdit([checked](PageHeaderFooter::Section& root) { root.numbering.enabled = checked; });
    });
    connect(firstDifferent_, &QCheckBox::toggled, this, [this](bool checked) {
        if (updating_) return;
        applyDocumentEdit([checked](PageHeaderFooter::Section& root) { root.differentFirstPage = checked; });
    });
    connect(oddEvenDifferent_, &QCheckBox::toggled, this, [this](bool checked) {
        if (updating_) return;
        applyDocumentEdit([checked](PageHeaderFooter::Section& root) { root.differentOddEven = checked; });
    });
    connect(variant_, &QComboBox::currentIndexChanged, this, [this] {
        if (!updating_) refresh();
    });
    connect(preset_, &QComboBox::activated, this, [this](int index) {
        if (updating_ || index <= 0 || !document_) return;
        const auto current = PageHeaderFooter::section(*document_, sectionIndex_);
        const auto root = PageHeaderFooter::section(*document_, 0);
        if (!slotEditable(root, current)) return;
        const QScopedValueRollback updating(updating_, true);
        content_->setPlainText(preset_->itemData(index).toString());
        updating_ = false;
        commitContent();
    });
    connect(content_, &QTextEdit::textChanged, this, [this] {
        if (updating_ || !document_) return;
        const auto current = PageHeaderFooter::section(*document_, sectionIndex_);
        const auto root = PageHeaderFooter::section(*document_, 0);
        if (!slotEditable(root, current)) return;
        commitContent();
    });
    connect(insertPage_, &QPushButton::clicked, this, [this] {
        insertToken(QStringLiteral("{PAGE}"));
    });
    connect(insertTotal_, &QPushButton::clicked, this, [this] {
        insertToken(QStringLiteral("{NUMPAGES}"));
    });
    connect(alignment_, &QButtonGroup::idClicked, this, [this](int id) {
        if (updating_ || !document_) return;
        const auto variant = currentVariant();
        const auto alignment = id == 0 ? Qt::AlignLeft : id == 2 ? Qt::AlignRight : Qt::AlignHCenter;
        applySectionEdit([variant, alignment](PageHeaderFooter::Section& section) {
            slotFor(section, variant)->content.alignment = alignment;
        });
    });
    connect(linkAction_, &QPushButton::clicked, this, [this] {
        if (!document_) return;
        const auto variant = currentVariant();
        const auto current = PageHeaderFooter::section(*document_, sectionIndex_);
        const auto* slot = slotFor(current, variant);
        if (sectionIndex_ > 0 && slot->linkedToPrevious) {
            const auto inherited = PageHeaderFooter::effectiveFooterContent(*document_, sectionIndex_, variant);
            applySectionEdit([variant, inherited](PageHeaderFooter::Section& section) {
                auto* target = slotFor(section, variant);
                target->linkedToPrevious = false;
                target->linkedToDefault = false;
                target->content = inherited;
            });
        } else if (variant != PageHeaderFooter::Variant::Default && slot->linkedToDefault) {
            const auto inherited = PageHeaderFooter::effectiveFooterContent(*document_, sectionIndex_, variant);
            applySectionEdit([variant, inherited](PageHeaderFooter::Section& section) {
                auto* target = slotFor(section, variant);
                target->linkedToDefault = false;
                target->content = inherited;
            });
        } else if (sectionIndex_ > 0) {
            applySectionEdit([variant](PageHeaderFooter::Section& section) {
                auto* target = slotFor(section, variant);
                target->linkedToPrevious = true;
                target->linkedToDefault = false;
            });
        }
    });
    connect(linkDefaultAction_, &QPushButton::clicked, this, [this] {
        const auto variant = currentVariant();
        applySectionEdit([variant](PageHeaderFooter::Section& section) {
            slotFor(section, variant)->linkedToDefault = true;
        });
    });
    connect(restart_, &QCheckBox::toggled, this, [this](bool checked) {
        if (updating_) return;
        const int start = checked ? startNumber_->value() : 0;
        startNumber_->setEnabled(checked);
        applySectionEdit([start](PageHeaderFooter::Section& section) { section.numbering.start = start; });
    });
    connect(startNumber_, &QSpinBox::valueChanged, this, [this](int value) {
        if (updating_ || !restart_->isChecked()) return;
        applySectionEdit([value](PageHeaderFooter::Section& section) { section.numbering.start = value; });
    });
    connect(format_, &QComboBox::currentIndexChanged, this, [this] {
        if (updating_) return;
        const auto format = static_cast<PageHeaderFooter::NumberFormat>(format_->currentData().toInt());
        applySectionEdit([format](PageHeaderFooter::Section& section) { section.numbering.format = format; });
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

PageHeaderFooterPanel::Variant PageHeaderFooterPanel::currentVariant() const
{
    return static_cast<Variant>(variant_->currentData().toInt());
}

PageHeaderFooter::Slot* PageHeaderFooterPanel::currentSlot(PageHeaderFooter::Section& section) const
{
    return slotFor(section, currentVariant());
}

const PageHeaderFooter::Slot* PageHeaderFooterPanel::currentSlot(const PageHeaderFooter::Section& section) const
{
    return slotFor(section, currentVariant());
}

bool PageHeaderFooterPanel::variantActive(const PageHeaderFooter::Section& root) const
{
    switch (currentVariant()) {
    case PageHeaderFooter::Variant::First:
        return root.differentFirstPage;
    case PageHeaderFooter::Variant::Even:
        return root.differentOddEven;
    case PageHeaderFooter::Variant::Default:
        return true;
    }
    return true;
}

bool PageHeaderFooterPanel::slotEditable(const PageHeaderFooter::Section& root,
    const PageHeaderFooter::Section& current) const
{
    if (!variantActive(root)) return false;
    const auto* slot = currentSlot(current);
    if (sectionIndex_ > 0 && slot->linkedToPrevious) return false;
    if (currentVariant() != PageHeaderFooter::Variant::Default && slot->linkedToDefault) return false;
    return true;
}

void PageHeaderFooterPanel::refresh()
{
    if (!document_) return;
    sectionIndex_ = PageHeaderFooter::sectionIndexAt(*document_, cursorPosition_);
    const auto root = PageHeaderFooter::section(*document_, 0);
    const auto current = PageHeaderFooter::section(*document_, sectionIndex_);
    updating_ = true;
    sectionInfo_->setText(tr("第 %1 节 / 共 %2 节 · 光标所在节")
        .arg(sectionIndex_ + 1).arg(PageHeaderFooter::sectionCount(*document_)));
    enabled_->setChecked(root.numbering.enabled);
    firstDifferent_->setChecked(root.differentFirstPage);
    oddEvenDifferent_->setChecked(root.differentOddEven);
    const bool restart = current.numbering.start > 0;
    restart_->setChecked(restart);
    startNumber_->setValue(restart ? current.numbering.start : 1);
    startNumber_->setEnabled(restart);
    const int formatIndex = format_->findData(int(current.numbering.format));
    if (formatIndex >= 0) format_->setCurrentIndex(formatIndex);
    const auto* slot = currentSlot(current);
    const bool editable = slotEditable(root, current);
    const auto& content = editable ? slot->content
        : PageHeaderFooter::effectiveFooterContent(*document_, sectionIndex_, currentVariant());
    const int alignId = content.alignment.testFlag(Qt::AlignLeft) ? 0
        : content.alignment.testFlag(Qt::AlignRight) ? 2 : 1;
    if (auto* button = alignment_->button(alignId)) button->setChecked(true);
    updatePreset(content);
    updating_ = false;
    if (auto* button = alignment_->button(alignId)) button->setChecked(true);
    updateLinkControls(root, current, editable);
    refreshContent(true);
}

void PageHeaderFooterPanel::refreshContent(bool force)
{
    if (!document_) return;
    const auto root = PageHeaderFooter::section(*document_, 0);
    const auto current = PageHeaderFooter::section(*document_, sectionIndex_);
    const auto* slot = currentSlot(current);
    const bool editable = slotEditable(root, current);
    const auto& content = editable ? slot->content
        : PageHeaderFooter::effectiveFooterContent(*document_, sectionIndex_, currentVariant());
    const QString wanted = content.templateText();
    const QScopedValueRollback updating(updating_, true);
    content_->setReadOnly(!editable);
    content_->setProperty("linked", !editable);
    content_->style()->unpolish(content_);
    content_->style()->polish(content_);
    insertPage_->setEnabled(editable);
    insertTotal_->setEnabled(editable);
    preset_->setEnabled(editable);
    for (auto* button : alignment_->buttons()) button->setEnabled(editable);
    if (force || !content_->hasFocus() || content_->toPlainText() != wanted) {
        if (content_->toPlainText() != wanted) {
            content_->setPlainText(wanted);
        }
    }
    content_->setToolTip(editable ? tr("可直接编辑；{PAGE} 与 {NUMPAGES} 是自动页码字段")
        : tr("当前内容继承自链接，断开链接后可单独编辑"));
}

void PageHeaderFooterPanel::updateLinkControls(const PageHeaderFooter::Section& root,
    const PageHeaderFooter::Section& current, bool editable)
{
    const auto variant = currentVariant();
    const auto* slot = currentSlot(current);
    bool linked = false;
    QString badge;
    if (sectionIndex_ > 0 && slot->linkedToPrevious) {
        badge = tr("已链接到上一节");
        linked = true;
    } else if (variant != PageHeaderFooter::Variant::Default && slot->linkedToDefault) {
        badge = tr("与默认页脚相同");
        linked = true;
    } else {
        badge = tr("独立设置");
    }
    if (!variantActive(root)) {
        badge += variant == PageHeaderFooter::Variant::First ? tr(" · 未启用首页不同") : tr(" · 未启用奇偶页不同");
    }
    linkBadge_->setText(badge);
    linkBadge_->setProperty("linked", linked);
    linkBadge_->style()->unpolish(linkBadge_);
    linkBadge_->style()->polish(linkBadge_);

    if (sectionIndex_ > 0 && slot->linkedToPrevious) {
        linkAction_->setText(tr("断开链接"));
        linkAction_->setVisible(true);
    } else if (variant != PageHeaderFooter::Variant::Default && slot->linkedToDefault) {
        linkAction_->setText(tr("单独设置"));
        linkAction_->setVisible(true);
    } else if (sectionIndex_ > 0) {
        linkAction_->setText(tr("链接到上一节"));
        linkAction_->setVisible(true);
    } else {
        linkAction_->setVisible(false);
    }
    const bool own = !(sectionIndex_ > 0 && slot->linkedToPrevious)
        && !(variant != PageHeaderFooter::Variant::Default && slot->linkedToDefault);
    linkDefaultAction_->setVisible(own && variant != PageHeaderFooter::Variant::Default && sectionIndex_ >= 0
        && !(sectionIndex_ > 0 && slot->linkedToPrevious));
    linkDefaultAction_->setEnabled(own && variantActive(root));

    QString hint;
    if (!root.numbering.enabled) {
        hint = tr("页脚已关闭，勾选“启用页脚页码”后显示");
    } else if (!editable && variantActive(root)) {
        hint = tr("当前继承链接内容，断开链接后可单独编辑");
    } else if (!variantActive(root)) {
        hint = tr("勾选对应选项后此页脚生效");
    } else {
        hint = tr("编辑会即时显示在页面底部；{PAGE} / {NUMPAGES} 为自动字段");
    }
    hint_->setText(hint);
}

void PageHeaderFooterPanel::updatePreset(const PageHeaderFooter::Content& content)
{
    const QString text = content.templateText();
    for (int index = 1; index < preset_->count(); ++index) {
        if (preset_->itemData(index).toString() == text) {
            preset_->setCurrentIndex(index);
            return;
        }
    }
    preset_->setCurrentIndex(0);
}

void PageHeaderFooterPanel::applySectionEdit(const std::function<void(PageHeaderFooter::Section&)>& edit, bool doRefresh)
{
    if (!document_) return;
    auto current = PageHeaderFooter::section(*document_, sectionIndex_);
    edit(current);
    QTextCursor transaction(document_);
    transaction.beginEditBlock();
    PageHeaderFooter::setSection(*document_, sectionIndex_, current);
    transaction.endEditBlock();
    document_->setModified(true);
    if (doRefresh) refresh();
    emit documentModified();
}

void PageHeaderFooterPanel::applyDocumentEdit(const std::function<void(PageHeaderFooter::Section&)>& edit)
{
    if (!document_) return;
    auto root = PageHeaderFooter::section(*document_, 0);
    edit(root);
    QTextCursor transaction(document_);
    transaction.beginEditBlock();
    PageHeaderFooter::setSection(*document_, 0, root);
    transaction.endEditBlock();
    document_->setModified(true);
    refresh();
    emit documentModified();
}

void PageHeaderFooterPanel::commitContent()
{
    if (!document_) return;
    const auto variant = currentVariant();
    const auto current = PageHeaderFooter::section(*document_, sectionIndex_);
    const auto* slot = currentSlot(current);
    const auto content = parseContent(content_->toPlainText(), slot->content.alignment);
    applySectionEdit([variant, content](PageHeaderFooter::Section& section) {
        slotFor(section, variant)->content = content;
    }, false);
    updatePreset(content);
    const auto root = PageHeaderFooter::section(*document_, 0);
    const auto updated = PageHeaderFooter::section(*document_, sectionIndex_);
    updateLinkControls(root, updated, slotEditable(root, updated));
}

void PageHeaderFooterPanel::insertToken(const QString& token)
{
    if (!document_) return;
    const auto root = PageHeaderFooter::section(*document_, 0);
    const auto current = PageHeaderFooter::section(*document_, sectionIndex_);
    if (!slotEditable(root, current)) return;
    content_->setFocus();
    content_->insertToken(token);
}
