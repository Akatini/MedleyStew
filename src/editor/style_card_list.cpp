#include "style_card_list.h"

#include <QAbstractButton>
#include <QApplication>
#include <QGridLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QScrollBar>

StyleCardList::StyleCardList(QWidget* parent)
    : QScrollArea(parent),
      grid_(new QGridLayout(new QWidget)),
      preview_(new QLabel(viewport())),
      insertionMark_(new QWidget(viewport()))
{
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setMaximumHeight(360);
    setMinimumWidth(Columns * 96 + (Columns - 1) * Spacing + verticalScrollBar()->sizeHint().width());
    grid_->setContentsMargins(0, 0, 0, 0);
    grid_->setSpacing(Spacing);
    grid_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    setWidget(grid_->parentWidget());
    widget()->setObjectName("styleGridContent");

    preview_->setAttribute(Qt::WA_TransparentForMouseEvents);
    preview_->hide();
    insertionMark_->setAttribute(Qt::WA_TransparentForMouseEvents);
    insertionMark_->setStyleSheet(QStringLiteral("background: #528475; border-radius: 1px;"));
    insertionMark_->hide();

    scrollTimer_.setInterval(35);
    connect(&scrollTimer_, &QTimer::timeout, this, [this] {
        auto* bar = verticalScrollBar();
        bar->setValue(bar->value() + scrollDirection() * 12);
        updateDrag();
    });
}

void StyleCardList::setCards(const QList<QAbstractButton*>& cards)
{
    cancelDrag();
    while (auto* item = grid_->takeAt(0)) delete item;
    cards_ = cards;
    for (int index = 0; index < cards_.size(); ++index) {
        auto* card = cards_.at(index);
        card->installEventFilter(this);
        grid_->addWidget(card, index / Columns, index % Columns);
        card->show();
    }
}

bool StyleCardList::cancelDrag()
{
    const bool wasDragging = dragging_;
    dragging_ = false;
    if (pressedCard_) pressedCard_->setDown(false);
    pressedCard_.clear();
    preview_->hide();
    insertionMark_->hide();
    scrollTimer_.stop();
    return wasDragging;
}

bool StyleCardList::eventFilter(QObject* watched, QEvent* event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton) {
            pressedCard_ = qobject_cast<QAbstractButton*>(watched);
            pressPosition_ = mouse->position().toPoint();
        }
        break;
    }
    case QEvent::MouseMove: {
        if (!pressedCard_ || watched != pressedCard_) break;
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (!(mouse->buttons() & Qt::LeftButton)) break;
        if (!dragging_) {
            if ((mouse->position().toPoint() - pressPosition_).manhattanLength() < QApplication::startDragDistance()) break;
            dragging_ = true;
            pressedCard_->setDown(false);
            preview_->setPixmap(pressedCard_->grab());
            preview_->resize(pressedCard_->size());
        }
        dragPosition_ = viewport()->mapFromGlobal(mouse->globalPosition().toPoint());
        updateDrag();
        return true;
    }
    case QEvent::MouseButtonRelease: {
        if (!pressedCard_ || watched != pressedCard_) break;
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() != Qt::LeftButton) break;
        if (!dragging_) {
            pressedCard_.clear();
            break;
        }
        dragPosition_ = viewport()->mapFromGlobal(mouse->globalPosition().toPoint());
        const int from = cards_.indexOf(pressedCard_);
        const int to = dropIndex();
        cancelDrag();
        if (from >= 0 && to >= 0 && from != to) emit cardMoved(from, to);
        return true;
    }
    case QEvent::UngrabMouse:
        if (watched == pressedCard_) cancelDrag();
        break;
    default:
        break;
    }
    return QScrollArea::eventFilter(watched, event);
}

void StyleCardList::hideEvent(QHideEvent* event)
{
    cancelDrag();
    QScrollArea::hideEvent(event);
}

int StyleCardList::dropIndex() const
{
    if (cards_.isEmpty() || !viewport()->rect().contains(dragPosition_)) return -1;

    const auto first = cards_.first()->geometry();
    const auto point = widget()->mapFrom(viewport(), dragPosition_) - first.topLeft() + QPoint(Spacing / 2, Spacing / 2);
    const int column = qBound(0, point.x() / (first.width() + Spacing), Columns - 1);
    const int row = qMax(0, point.y() / (first.height() + Spacing));
    return qMin(row * Columns + column, int(cards_.size()) - 1);
}

int StyleCardList::scrollDirection() const
{
    if (!viewport()->rect().contains(dragPosition_)) return 0;
    const auto* bar = verticalScrollBar();
    constexpr int edge = 18;
    if (dragPosition_.y() < edge && bar->value() > bar->minimum()) return -1;
    if (dragPosition_.y() >= viewport()->height() - edge && bar->value() < bar->maximum()) return 1;
    return 0;
}

void StyleCardList::updateDrag()
{
    const int from = cards_.indexOf(pressedCard_);
    const int to = dropIndex();
    preview_->setVisible(to >= 0);
    if (to >= 0) {
        preview_->move(dragPosition_ - pressPosition_);
        preview_->raise();
    }
    insertionMark_->setVisible(to >= 0 && to != from);
    if (insertionMark_->isVisible()) {
        const auto card = cards_.at(to)->geometry();
        const auto position = widget()->mapTo(viewport(), card.topLeft());
        const int edge = position.x() + (from < to ? card.width() : -Spacing);
        insertionMark_->setGeometry(qBound(0, edge + 1, viewport()->width() - 2), position.y(), 2, card.height());
        insertionMark_->raise();
    }
    if (scrollDirection() == 0) scrollTimer_.stop();
    else if (!scrollTimer_.isActive()) scrollTimer_.start();
}
