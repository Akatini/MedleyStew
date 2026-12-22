#pragma once

#include <QRectF>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>

class QMouseEvent;
class QPainter;
class QTextEdit;

class ImageSelection final
{
public:
    explicit ImageSelection(QTextEdit& editor);

    bool mouseEvent(QMouseEvent& event);
    bool cancel();
    void paint(QPainter& painter) const;

private:
    struct Boundary {
        QTextBlock block;
        bool after = false;
    };

    QTextCursor imageAt(const QPointF& point) const;
    QRectF bounds(const QTextCursor& image) const;
    Qt::Edges handleAt(const QRectF& rect, const QPointF& point) const;
    Boundary insertionBoundary() const;
    QSizeF resizeSize(QSizeF size, qreal spacing) const;
    void resize();
    void moveInline(QTextCursor target);
    void move(const Boundary& destination);
    void scrollWhileDragging();

    QTextEdit& editor_;
    QTimer scrollTimer_;
    QTextCursor image_;
    QRectF startBounds_;
    QPointF start_;
    QPointF pointer_;
    Qt::Edges handle_;
    bool dragging_ = false;
};
