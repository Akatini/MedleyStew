#include "table_tool_bar.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QToolButton>

namespace {

QIcon tableOperationIcon(TableOperation operation)
{
    QPixmap pixmap(18, 18);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor ink(QStringLiteral("#4f625a"));
    const QColor accent(QStringLiteral("#285c4e"));
    const QColor danger(QStringLiteral("#b44a42"));
    painter.setPen(QPen(ink, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    if (operation == TableOperation::MergeCells) {
        painter.drawRect(QRectF(2.5, 4.5, 13, 9));
        painter.drawLine(QPointF(9, 4.5), QPointF(9, 6.2));
        painter.drawLine(QPointF(9, 11.8), QPointF(9, 13.5));
        painter.drawLine(QPointF(2.5, 9), QPointF(4.8, 9));
        painter.drawLine(QPointF(13.2, 9), QPointF(15.5, 9));
        painter.setPen(QPen(accent, 1.4, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(6, 9), QPointF(12, 9));
        painter.drawLine(QPointF(7.3, 7.8), QPointF(6, 9));
        painter.drawLine(QPointF(7.3, 10.2), QPointF(6, 9));
        painter.drawLine(QPointF(10.7, 7.8), QPointF(12, 9));
        painter.drawLine(QPointF(10.7, 10.2), QPointF(12, 9));
        return QIcon(pixmap);
    }
    if (operation == TableOperation::SplitCell) {
        painter.drawRect(QRectF(2.5, 4.5, 13, 9));
        QPen dashed = painter.pen();
        dashed.setDashPattern({2.0, 1.6});
        dashed.setColor(accent);
        painter.setPen(dashed);
        painter.drawLine(QPointF(9, 4.5), QPointF(9, 13.5));
        painter.setPen(QPen(accent, 1.4, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(4.5, 9), QPointF(7, 9));
        painter.drawLine(QPointF(11, 9), QPointF(13.5, 9));
        return QIcon(pixmap);
    }
    painter.drawRect(QRectF(2.5, 4.5, 13, 9));
    painter.drawLine(QPointF(2.5, 7.5), QPointF(15.5, 7.5));
    painter.drawLine(QPointF(2.5, 10.5), QPointF(15.5, 10.5));
    painter.drawLine(QPointF(6.8, 4.5), QPointF(6.8, 13.5));
    painter.drawLine(QPointF(11.2, 4.5), QPointF(11.2, 13.5));

    QColor badge = accent;
    bool plus = true;
    QPointF center;
    switch (operation) {
    case TableOperation::InsertRowAbove: center = QPointF(9, 3.1); break;
    case TableOperation::InsertRowBelow: center = QPointF(9, 14.9); break;
    case TableOperation::InsertColumnLeft: center = QPointF(2.3, 9); break;
    case TableOperation::InsertColumnRight: center = QPointF(15.7, 9); break;
    case TableOperation::DeleteRow: center = QPointF(9, 14.9); badge = danger; plus = false; break;
    case TableOperation::DeleteColumn: center = QPointF(15.7, 9); badge = danger; plus = false; break;
    default: break;
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(badge);
    painter.drawEllipse(center, 4.0, 4.0);
    painter.setPen(QPen(Qt::white, 1.3, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(center - QPointF(2.0, 0), center + QPointF(2.0, 0));
    if (plus) painter.drawLine(center - QPointF(0, 2.0), center + QPointF(0, 2.0));
    return QIcon(pixmap);
}

}

TableToolBar::TableToolBar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("tableToolBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setFocusPolicy(Qt::NoFocus);
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 2, 4, 2);
    layout->setSpacing(1);
    addButton(TableOperation::InsertRowAbove, tr("在上方插入行"));
    addButton(TableOperation::InsertRowBelow, tr("在下方插入行"));
    addButton(TableOperation::InsertColumnLeft, tr("在左侧插入列"));
    addButton(TableOperation::InsertColumnRight, tr("在右侧插入列"));
    addButton(TableOperation::DeleteRow, tr("删除当前行"));
    addButton(TableOperation::DeleteColumn, tr("删除当前列"));
    addButton(TableOperation::MergeCells, tr("合并单元格"));
    addButton(TableOperation::SplitCell, tr("拆分单元格"));
    setStyleSheet(QStringLiteral(R"css(
        QWidget#tableToolBar {
            background: #fffefa;
            border: 1px solid #b8c9c0;
            border-radius: 7px;
        }
        QToolButton#tableToolButton {
            border: 0;
            border-radius: 5px;
            background: transparent;
            padding: 0;
        }
        QToolButton#tableToolButton:hover { background: #eaf1ec; }
        QToolButton#tableToolButton:pressed { background: #dce9e0; }
    )css"));
    setFixedHeight(32);
    hide();
}

QToolButton* TableToolBar::addButton(TableOperation operation, const QString& tooltip)
{
    auto* button = new QToolButton(this);
    button->setObjectName(QStringLiteral("tableToolButton"));
    button->setIcon(tableOperationIcon(operation));
    button->setIconSize(QSize(18, 18));
    button->setFixedSize(27, 26);
    button->setToolTip(tooltip);
    button->setAccessibleName(tooltip);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::PointingHandCursor);
    connect(button, &QToolButton::clicked, this, [this, operation] {
        emit operationRequested(operation);
    });
    static_cast<QHBoxLayout*>(layout())->addWidget(button);
    return button;
}
