#pragma once

#include <QFrame>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

class QLabel;
class QListWidget;

struct ExpressionCompletionItem {
    QString label;
    QString detail;
    QString insertText;
    int cursorOffset = 0;
    QString color;
    bool isColor = false;
    bool customColor = false;
};

struct ExpressionParameterHint {
    QString functionName;
    QStringList parameters;
    int activeIndex = -1;
    QString description;

    bool isValid() const { return !functionName.isEmpty(); }
};

struct ExpressionCompletionResult {
    bool visible = false;
    bool colorContext = false;
    int replaceStart = 0;
    int replaceEnd = 0;
    QList<ExpressionCompletionItem> items;
    ExpressionParameterHint hint;
};

ExpressionCompletionResult computeExpressionCompletion(const QString& text, int cursorPosition,
    bool allowWordSuggestions = true);

class ExpressionCompletionPopup final : public QFrame
{
public:
    explicit ExpressionCompletionPopup(QWidget* parent = nullptr);

    void setContent(const QList<ExpressionCompletionItem>& items,
        const ExpressionParameterHint& hint);
    void clearContent();

    bool hasItems() const;
    int count() const;
    int currentIndex() const;
    void setCurrentIndex(int index);
    void moveSelection(int delta);
    ExpressionCompletionItem currentItem() const;
    ExpressionCompletionItem itemAt(int index) const;
    void activateItem(int index);

    std::function<void(const ExpressionCompletionItem&)> onActivated;

private:
    QString hintHtml(const ExpressionParameterHint& hint) const;

    QLabel* hintLabel_ = nullptr;
    QListWidget* list_ = nullptr;
    QList<ExpressionCompletionItem> items_;
};
