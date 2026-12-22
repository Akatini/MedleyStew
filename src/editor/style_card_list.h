#pragma once

#include <QPointer>
#include <QScrollArea>
#include <QTimer>

class QAbstractButton;
class QGridLayout;
class QLabel;

class StyleCardList final : public QScrollArea
{
    Q_OBJECT

public:
    static constexpr int Columns = 4;
    static constexpr int Spacing = 4;

    explicit StyleCardList(QWidget* parent);
    void setCards(const QList<QAbstractButton*>& cards);
    bool cancelDrag();

signals:
    void cardMoved(int from, int to);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    int dropIndex() const;
    int scrollDirection() const;
    void updateDrag();

    QGridLayout* grid_;
    QLabel* preview_;
    QWidget* insertionMark_;
    QTimer scrollTimer_;
    QList<QAbstractButton*> cards_;
    QPointer<QAbstractButton> pressedCard_;
    QPoint pressPosition_;
    QPoint dragPosition_;
    bool dragging_ = false;
};
