#pragma once

#include "document/page_header_footer.h"

#include <QDialog>

#include <functional>
#include <optional>

class QLabel;
class QPushButton;
class QToolButton;
class FooterExpressionEdit;
class FooterPreviewWidget;
class PageScriptGuideDialog;

class FooterSettingsDialog final : public QDialog
{
    Q_OBJECT

public:
    FooterSettingsDialog(PageHeaderFooter::Slot slot,
        const PageHeaderFooter::FooterScript& script,
        const PageHeaderFooter::PageNumbering& numbering,
        int sectionIndex, int sectionCount, QWidget* parent = nullptr);
    ~FooterSettingsDialog() override;

    PageHeaderFooter::FooterScript script() const;

protected:
    void changeEvent(QEvent* event) override;

private:
    void validate();
    void updatePreview();
    void rebuildPresets();
    void openPresetPicker();
    void applyPresetExpression(const QString& expression);
    void saveCurrentPreset();
    void deletePreset();
    void openGuide();

    FooterExpressionEdit* expression_ = nullptr;
    FooterPreviewWidget* preview_ = nullptr;
    QPushButton* presetButton_ = nullptr;
    QPushButton* savePresetButton_ = nullptr;
    QWidget* presetPopup_ = nullptr;
    QPushButton* deletePresetButton_ = nullptr;
    QLabel* status_ = nullptr;
    QLabel* sectionInfo_ = nullptr;
    PageHeaderFooter::Slot slot_ = PageHeaderFooter::Slot::Footer;
    QString partName_;
    PageHeaderFooter::NumberFormat format_ = PageHeaderFooter::NumberFormat::Arabic;
    int start_ = 0;
    QToolButton* helpToggle_ = nullptr;
    PageScriptGuideDialog* guide_ = nullptr;
    QPushButton* okButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    bool hasError_ = false;
};

std::optional<PageHeaderFooter::FooterScript> editFooterSettings(QWidget* parent,
    const PageHeaderFooter::FooterScript& script,
    const PageHeaderFooter::PageNumbering& numbering,
    int sectionIndex, int sectionCount);
std::optional<PageHeaderFooter::FooterScript> editHeaderSettings(QWidget* parent,
    const PageHeaderFooter::FooterScript& script,
    const PageHeaderFooter::PageNumbering& numbering,
    int sectionIndex, int sectionCount);
