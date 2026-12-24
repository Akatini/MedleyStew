#pragma once

#include "document/page_header_footer.h"

#include <QWidget>

#include <functional>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QMenu;
class QSpinBox;
class QTextDocument;

class FooterExpressionEdit;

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
    Qt::Alignment currentAlignment() const;
    void commitScript();
    void updateStatus();
    void applyNumbering(const std::function<void(PageHeaderFooter::PageNumbering&)>& edit);

    QTextDocument* document_ = nullptr;
    int cursorPosition_ = 0;
    int sectionIndex_ = 0;
    bool updating_ = false;

    QLabel* sectionInfo_ = nullptr;
    FooterExpressionEdit* expression_ = nullptr;
    QButtonGroup* alignment_ = nullptr;
    QMenu* helpMenu_ = nullptr;
    QLabel* status_ = nullptr;
    QLabel* wordStatus_ = nullptr;
    QCheckBox* restart_ = nullptr;
    QSpinBox* startNumber_ = nullptr;
    QComboBox* format_ = nullptr;
};
