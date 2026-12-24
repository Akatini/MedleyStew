#pragma once

#include <QDialog>

class QListWidget;
class QTextBrowser;

class PageScriptGuideDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit PageScriptGuideDialog(QWidget* parent = nullptr);

private:
    QListWidget* navigation_ = nullptr;
    QTextBrowser* document_ = nullptr;
};
