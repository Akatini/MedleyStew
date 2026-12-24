#pragma once

#include "document/page_header_footer.h"

#include <QDialog>

#include <functional>
#include <optional>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QPushButton;
class QSpinBox;
class QToolButton;
class FooterExpressionEdit;
class FooterPreviewWidget;

class FooterSettingsDialog final : public QDialog
{
    Q_OBJECT

public:
    FooterSettingsDialog(const PageHeaderFooter::FooterScript& script,
        const PageHeaderFooter::PageNumbering& numbering,
        int sectionIndex, int sectionCount, QWidget* parent = nullptr);

    PageHeaderFooter::FooterScript script() const;
    PageHeaderFooter::PageNumbering numbering() const;

private:
    void validate();
    void updatePreview();
    void rebuildPresetCombo();
    void applyPresetExpression(const QString& expression);
    void saveCurrentPreset();
    void deletePreset();

    FooterExpressionEdit* expression_ = nullptr;
    FooterPreviewWidget* preview_ = nullptr;
    QComboBox* presetCombo_ = nullptr;
    QPushButton* savePresetButton_ = nullptr;
    QPushButton* deletePresetButton_ = nullptr;
    QLabel* status_ = nullptr;
    QLabel* sectionInfo_ = nullptr;
    QCheckBox* restart_ = nullptr;
    QSpinBox* startNumber_ = nullptr;
    PageHeaderFooter::NumberFormat format_ = PageHeaderFooter::NumberFormat::Arabic;
    QToolButton* helpToggle_ = nullptr;
    QFrame* helpPanel_ = nullptr;
    QLabel* helpLabel_ = nullptr;
    QPushButton* okButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    bool hasError_ = false;
};

struct FooterSettingsResult {
    PageHeaderFooter::FooterScript script;
    PageHeaderFooter::PageNumbering numbering;
};

std::optional<FooterSettingsResult> editFooterSettings(QWidget* parent,
    const PageHeaderFooter::FooterScript& script,
    const PageHeaderFooter::PageNumbering& numbering,
    int sectionIndex, int sectionCount);
