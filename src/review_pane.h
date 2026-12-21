#pragma once

#include <QWidget>

class QPlainTextEdit;
class QTextDocument;

class ReviewPane final : public QWidget
{
public:
    explicit ReviewPane(const QTextDocument& document, QWidget* parent = nullptr);

    void setActive(bool active);
    void noteChanged();
    void reset();

private:
    const QTextDocument& document_;
    QPlainTextEdit* sourceView_;
    bool active_ = false;
};
