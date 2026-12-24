#pragma once

#include "document/page_header_footer.h"

#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QPushButton;
class QSpinBox;
class QTextDocument;
class QToolButton;

class FooterExpressionEdit;

class PageHeaderFooterPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit PageHeaderFooterPanel(QWidget* parent = nullptr);
    ~PageHeaderFooterPanel() override;

    void setDocument(QTextDocument* document);
    void setCursorPosition(int position);
    void refresh();

signals:
    void documentModified();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void commitScript();
    void updateStatus();
    void updateSummary();
    void applyNumbering(const std::function<void(PageHeaderFooter::PageNumbering&)>& edit);
    void toggleSettingsPopup();
    void hideSettingsPopup();
    void positionSettingsPopup();
    void rebuildPresetCombo();
    void applyPresetExpression(const QString& expression);
    void saveCurrentPreset();
    void deletePreset();
    void toggleHelp();

    QTextDocument* document_ = nullptr;
    int cursorPosition_ = 0;
    int sectionIndex_ = 0;
    bool updating_ = false;

    QLabel* sectionInfo_ = nullptr;
    QLabel* summary_ = nullptr;
    QToolButton* settingsButton_ = nullptr;
    QFrame* popup_ = nullptr;
    QToolButton* helpToggle_ = nullptr;
    QFrame* helpPanel_ = nullptr;
    QComboBox* presetCombo_ = nullptr;
    QPushButton* savePresetButton_ = nullptr;
    QPushButton* deletePresetButton_ = nullptr;
    FooterExpressionEdit* expression_ = nullptr;
    QLabel* status_ = nullptr;
    QCheckBox* restart_ = nullptr;
    QSpinBox* startNumber_ = nullptr;
    QComboBox* format_ = nullptr;
};
