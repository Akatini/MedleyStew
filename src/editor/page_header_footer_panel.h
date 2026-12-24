#pragma once

#include "document/page_header_footer.h"

#include <QWidget>

#include <functional>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTextDocument;
class PageContentEdit;

class PageHeaderFooterPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit PageHeaderFooterPanel(QWidget* parent = nullptr);

    void setDocument(QTextDocument* document);
    void setCursorPosition(int position);
    void refresh();

signals:
    void documentModified();

private:
    using Variant = PageHeaderFooter::Variant;

    Variant currentVariant() const;
    PageHeaderFooter::Slot* currentSlot(PageHeaderFooter::Section& section) const;
    const PageHeaderFooter::Slot* currentSlot(const PageHeaderFooter::Section& section) const;
    bool variantActive(const PageHeaderFooter::Section& root) const;
    bool slotEditable(const PageHeaderFooter::Section& root, const PageHeaderFooter::Section& current) const;
    void refreshContent(bool force);
    void updateLinkControls(const PageHeaderFooter::Section& root, const PageHeaderFooter::Section& current, bool editable);
    void updatePreset(const PageHeaderFooter::Content& content);
    void applySectionEdit(const std::function<void(PageHeaderFooter::Section&)>& edit, bool doRefresh = true);
    void applyDocumentEdit(const std::function<void(PageHeaderFooter::Section&)>& edit);
    void commitContent();
    void insertToken(const QString& token);

    QTextDocument* document_ = nullptr;
    int cursorPosition_ = 0;
    int sectionIndex_ = 0;
    bool updating_ = false;

    QLabel* sectionInfo_ = nullptr;
    QCheckBox* enabled_ = nullptr;
    QComboBox* variant_ = nullptr;
    QCheckBox* firstDifferent_ = nullptr;
    QCheckBox* oddEvenDifferent_ = nullptr;
    QButtonGroup* alignment_ = nullptr;
    QComboBox* preset_ = nullptr;
    PageContentEdit* content_ = nullptr;
    QPushButton* insertPage_ = nullptr;
    QPushButton* insertTotal_ = nullptr;
    QLabel* linkBadge_ = nullptr;
    QPushButton* linkAction_ = nullptr;
    QPushButton* linkDefaultAction_ = nullptr;
    QCheckBox* restart_ = nullptr;
    QSpinBox* startNumber_ = nullptr;
    QComboBox* format_ = nullptr;
    QLabel* hint_ = nullptr;
};
