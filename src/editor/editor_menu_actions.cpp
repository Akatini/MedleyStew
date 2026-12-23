#include "editor_menu_actions.h"

#include <QCoreApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace {

QPixmap drawMenuIcon(EditorMenuAction action, const QColor& color)
{
    QPixmap pixmap(18, 18);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    switch (action) {
    case EditorMenuAction::Undo: {
        painter.drawLine(QPointF(6.2, 5.2), QPointF(3.0, 8.4));
        painter.drawLine(QPointF(3.0, 8.4), QPointF(6.2, 11.6));
        QPainterPath path(QPointF(3.2, 8.4));
        path.lineTo(10.2, 8.4);
        path.cubicTo(14.6, 8.4, 14.6, 15.8, 10.2, 15.8);
        path.lineTo(8.2, 15.8);
        painter.drawPath(path);
        break;
    }
    case EditorMenuAction::Redo: {
        painter.drawLine(QPointF(11.8, 5.2), QPointF(15.0, 8.4));
        painter.drawLine(QPointF(15.0, 8.4), QPointF(11.8, 11.6));
        QPainterPath path(QPointF(14.8, 8.4));
        path.lineTo(7.8, 8.4);
        path.cubicTo(3.4, 8.4, 3.4, 15.8, 7.8, 15.8);
        path.lineTo(9.8, 15.8);
        painter.drawPath(path);
        break;
    }
    case EditorMenuAction::Cut: {
        painter.drawEllipse(QPointF(5.2, 13.2), 2.2, 2.2);
        painter.drawEllipse(QPointF(12.8, 13.2), 2.2, 2.2);
        painter.drawLine(QPointF(6.8, 11.6), QPointF(12.2, 3.8));
        painter.drawLine(QPointF(11.2, 11.6), QPointF(6.8, 5.5));
        break;
    }
    case EditorMenuAction::Copy: {
        painter.drawRoundedRect(QRectF(6.2, 6.2, 8.6, 8.6), 1.5, 1.5);
        QPainterPath path(QPointF(4.2, 11.2));
        path.lineTo(3.8, 11.2);
        path.cubicTo(3.0, 11.2, 2.4, 10.6, 2.4, 9.8);
        path.lineTo(2.4, 3.9);
        path.cubicTo(2.4, 3.1, 3.0, 2.4, 3.9, 2.4);
        path.lineTo(9.1, 2.4);
        path.cubicTo(9.9, 2.4, 10.5, 3.0, 10.5, 3.8);
        path.lineTo(10.5, 4.2);
        painter.drawPath(path);
        break;
    }
    case EditorMenuAction::Paste: {
        painter.drawRoundedRect(QRectF(6.4, 5.2, 8.2, 11.2), 1.4, 1.4);
        QPainterPath path(QPointF(4.6, 12.6));
        path.lineTo(3.8, 12.6);
        path.cubicTo(3.0, 12.6, 2.4, 12.0, 2.4, 11.2);
        path.lineTo(2.4, 4.2);
        path.cubicTo(2.4, 3.4, 3.0, 2.8, 3.8, 2.8);
        path.lineTo(11.2, 2.8);
        path.cubicTo(12.0, 2.8, 12.6, 3.4, 12.6, 4.2);
        path.lineTo(12.6, 5.1);
        painter.drawPath(path);
        break;
    }
    case EditorMenuAction::Delete: {
        painter.drawLine(QPointF(3.4, 5.2), QPointF(14.6, 5.2));
        painter.drawLine(QPointF(7.0, 5.2), QPointF(7.0, 3.8));
        painter.drawLine(QPointF(7.0, 3.8), QPointF(11.0, 3.8));
        painter.drawLine(QPointF(11.0, 3.8), QPointF(11.0, 5.2));
        QPainterPath path(QPointF(4.8, 5.2));
        path.lineTo(5.4, 14.2);
        path.cubicTo(5.4, 14.9, 6.0, 15.4, 6.7, 15.4);
        path.lineTo(11.3, 15.4);
        path.cubicTo(12.0, 15.4, 12.6, 14.9, 12.6, 14.2);
        path.lineTo(13.2, 5.2);
        painter.drawPath(path);
        painter.drawLine(QPointF(7.5, 8.0), QPointF(7.5, 12.6));
        painter.drawLine(QPointF(10.5, 8.0), QPointF(10.5, 12.6));
        break;
    }
    case EditorMenuAction::SelectAll: {
        QPen dashed = painter.pen();
        dashed.setDashPattern({2.4, 2.2});
        painter.setPen(dashed);
        painter.drawRoundedRect(QRectF(2.8, 2.8, 12.4, 12.4), 2, 2);
        painter.setPen(QPen(color, 1.2));
        painter.drawRect(QRectF(6, 6, 6, 6));
        break;
    }
    }
    return pixmap;
}

QString translate(const char* text)
{
    return QCoreApplication::translate("EditorMenuActions", text);
}

}

QString editorMenuActionLabel(EditorMenuAction action)
{
    switch (action) {
    case EditorMenuAction::Undo: return translate("撤销");
    case EditorMenuAction::Redo: return translate("重做");
    case EditorMenuAction::Cut: return translate("剪切");
    case EditorMenuAction::Copy: return translate("复制");
    case EditorMenuAction::Paste: return translate("粘贴");
    case EditorMenuAction::Delete: return translate("删除");
    case EditorMenuAction::SelectAll: return translate("全选");
    }
    return {};
}

QString editorMenuActionShortcut(EditorMenuAction action)
{
    switch (action) {
    case EditorMenuAction::Undo: return QStringLiteral("Ctrl+Z");
    case EditorMenuAction::Redo: return QStringLiteral("Ctrl+Y");
    case EditorMenuAction::Cut: return QStringLiteral("Ctrl+X");
    case EditorMenuAction::Copy: return QStringLiteral("Ctrl+C");
    case EditorMenuAction::Paste: return QStringLiteral("Ctrl+V");
    case EditorMenuAction::Delete: return QStringLiteral("Delete");
    case EditorMenuAction::SelectAll: return QStringLiteral("Ctrl+A");
    }
    return {};
}

EditorMenuActionRow::EditorMenuActionRow(EditorMenuAction action, QWidget* parent)
    : QPushButton(parent),
      icon_(drawMenuIcon(action, QColor(QStringLiteral("#60736a")))),
      label_(editorMenuActionLabel(action)),
      shortcut_(editorMenuActionShortcut(action))
{
    setObjectName(QStringLiteral("menuAction"));
    setFixedHeight(32);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::ArrowCursor);
    setAttribute(Qt::WA_Hover, true);
}

void EditorMenuActionRow::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    if (underMouse() && isEnabled()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(QStringLiteral("#eaf1ec")));
        painter.drawRoundedRect(QRectF(rect()), 5, 5);
    }
    painter.setOpacity(isEnabled() ? 1.0 : 0.42);
    painter.drawPixmap(8, (height() - icon_.height()) / 2, icon_);
    QFont labelFont = font();
    labelFont.setPixelSize(13);
    painter.setFont(labelFont);
    painter.setPen(QColor(isEnabled() ? QStringLiteral("#253431") : QStringLiteral("#a8b4ad")));
    painter.drawText(QRect(35, 0, width() - 35 - 64, height()), Qt::AlignVCenter | Qt::AlignLeft, label_);
    QFont shortcutFont = font();
    shortcutFont.setPixelSize(11);
    painter.setFont(shortcutFont);
    painter.setPen(QColor(isEnabled() ? QStringLiteral("#7b8d83") : QStringLiteral("#b7c2bc")));
    painter.drawText(QRect(0, 0, width() - 10, height()), Qt::AlignVCenter | Qt::AlignRight, shortcut_);
}

void EditorMenuActionRow::enterEvent(QEnterEvent* event)
{
    QPushButton::enterEvent(event);
    update();
}

void EditorMenuActionRow::leaveEvent(QEvent* event)
{
    QPushButton::leaveEvent(event);
    update();
}
