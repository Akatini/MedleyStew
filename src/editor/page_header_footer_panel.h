#pragma once

#include <QWidget>

class QTextDocument;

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
    void openSettings(bool header);

    QTextDocument* document_ = nullptr;
    int cursorPosition_ = 0;
    bool dialogOpen_ = false;
};
