#include "table_tool_bar.h"

#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

namespace {

QPixmap crispPixmap()
{
    QPixmap pixmap(54, 54);
    pixmap.fill(Qt::transparent);
    pixmap.setDevicePixelRatio(3.0);
    return pixmap;
}

QIcon adjustIcon()
{
    QPixmap pixmap = crispPixmap();
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor ink(QStringLiteral("#4f625a"));
    const QColor accent(QStringLiteral("#285c4e"));
    painter.setPen(QPen(ink, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(2.5, 3.5, 13, 11), 1.2, 1.2);
    painter.drawLine(QPointF(2.5, 7.2), QPointF(15.5, 7.2));
    painter.drawLine(QPointF(2.5, 10.8), QPointF(15.5, 10.8));
    painter.drawLine(QPointF(7.2, 3.5), QPointF(7.2, 14.5));
    painter.drawLine(QPointF(10.8, 3.5), QPointF(10.8, 14.5));
    painter.setPen(Qt::NoPen);
    painter.setBrush(accent);
    painter.drawEllipse(QPointF(14.2, 13.8), 3.6, 3.6);
    painter.setPen(QPen(Qt::white, 1.25, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(12.3, 13.8), QPointF(16.1, 13.8));
    painter.drawLine(QPointF(14.2, 11.9), QPointF(14.2, 15.7));
    return QIcon(pixmap);
}

QIcon alignmentIcon(Qt::Alignment alignment)
{
    QPixmap pixmap = crispPixmap();
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(QStringLiteral("#4f625a")), 1.35, Qt::SolidLine, Qt::RoundCap));
    const qreal lines[4][2] = {{3.0, 12.0}, {3.0, 8.0}, {3.0, 12.0}, {3.0, 8.0}};
    const qreal ys[4] = {4.5, 8.0, 11.5, 15.0};
    for (int index = 0; index < 4; ++index) {
        const qreal length = alignment == Qt::AlignJustify ? 12.0 : lines[index][1];
        qreal x = 3.0;
        if (alignment == Qt::AlignHCenter) x = 9.0 - length / 2.0;
        else if (alignment == Qt::AlignRight) x = 15.0 - length;
        painter.drawLine(QPointF(x, ys[index]), QPointF(x + length, ys[index]));
    }
    return QIcon(pixmap);
}

class TableAdjustPopup final : public QWidget
{
public:
    TableAdjustPopup(int rows, int columns, std::function<void(TableOperation)> onOperation)
        : QWidget(nullptr, Qt::Popup | Qt::FramelessWindowHint)
    {
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_DeleteOnClose, true);
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        auto* panel = new QFrame(this);
        panel->setObjectName(QStringLiteral("tableAdjustPanel"));
        panel->setAttribute(Qt::WA_StyledBackground, true);
        Q_UNUSED(rows);
        Q_UNUSED(columns);
        panel->setFixedWidth(184);
        root->addWidget(panel);
        auto* layout = new QVBoxLayout(panel);
        layout->setContentsMargins(4, 4, 4, 4);
        layout->setSpacing(1);
        const QList<QPair<QString, TableOperation>> actions{
            {tr("在上方插入行"), TableOperation::InsertRowAbove},
            {tr("在下方插入行"), TableOperation::InsertRowBelow},
            {tr("在左侧插入列"), TableOperation::InsertColumnLeft},
            {tr("在右侧插入列"), TableOperation::InsertColumnRight},
            {tr("删除当前行"), TableOperation::DeleteRow},
            {tr("删除当前列"), TableOperation::DeleteColumn},
            {tr("合并单元格"), TableOperation::MergeCells},
            {tr("拆分单元格"), TableOperation::SplitCell},
            {tr("段落（上方）"), TableOperation::InsertParagraphAbove},
            {tr("段落（下方）"), TableOperation::InsertParagraphBelow},
        };
        for (int index = 0; index < actions.size(); ++index) {
            if (index == 4 || index == 6 || index == 8) {
                auto* separator = new QFrame(panel);
                separator->setObjectName(QStringLiteral("tableAdjustSeparator"));
                separator->setFixedHeight(1);
                layout->addSpacing(3);
                layout->addWidget(separator);
                layout->addSpacing(3);
            }
            const auto& action = actions.at(index);
            auto* button = new QPushButton(action.first, panel);
            button->setObjectName(QStringLiteral("tableAdjustAction"));
            button->setFixedHeight(29);
            button->setCursor(Qt::PointingHandCursor);
            button->setFocusPolicy(Qt::NoFocus);
            connect(button, &QPushButton::clicked, this, [this, operation = action.second, onOperation] {
                if (onOperation) onOperation(operation);
                close();
            });
            layout->addWidget(button);
        }
        setStyleSheet(QStringLiteral(R"css(
            QFrame#tableAdjustPanel {
                background: #fffefa; border: 1px solid #b8c9c0; border-radius: 7px;
            }
            QFrame#tableAdjustSeparator { background: #e6ece8; border: 0; }
            QPushButton#tableAdjustAction {
                border: 0; border-radius: 4px; background: transparent;
                color: #34443d; font-size: 12px; text-align: left; padding: 0 8px;
            }
            QPushButton#tableAdjustAction:hover { background: #eaf1ec; }
        )css"));
        adjustSize();
    }
};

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
    layout->setSpacing(2);
    adjustButton_ = new QToolButton(this);
    adjustButton_->setObjectName(QStringLiteral("tableToolButton"));
    adjustButton_->setIcon(adjustIcon());
    adjustButton_->setIconSize(QSize(18, 18));
    adjustButton_->setFixedSize(29, 26);
    adjustButton_->setToolTip(tr("调整表格"));
    adjustButton_->setAccessibleName(tr("调整表格"));
    adjustButton_->setFocusPolicy(Qt::NoFocus);
    adjustButton_->setCursor(Qt::PointingHandCursor);
    connect(adjustButton_, &QToolButton::clicked, this, &TableToolBar::showAdjustPanel);
    layout->addWidget(adjustButton_);
    addAlignmentButton(Qt::AlignLeft, tr("左对齐"));
    addAlignmentButton(Qt::AlignHCenter, tr("居中"));
    addAlignmentButton(Qt::AlignRight, tr("右对齐"));
    addAlignmentButton(Qt::AlignJustify, tr("两端对齐"));
    setStyleSheet(QStringLiteral(R"css(
        QWidget#tableToolBar {
            background: #fffefa;
            border: 1px solid #b8c9c0;
            border-radius: 8px;
        }
        QToolButton#tableToolButton {
            border: 1px solid transparent;
            border-radius: 5px;
            background: transparent;
            padding: 0;
        }
        QToolButton#tableToolButton:hover { background: transparent; }
        QToolButton#tableToolButton:pressed { background: #e6eeea; }
        QToolButton#tableAlignButton {
            border: 1px solid transparent;
            border-radius: 5px;
            background: transparent;
            padding: 0;
        }
        QToolButton#tableAlignButton:hover { background: transparent; }
        QToolButton#tableAlignButton:checked {
            background: #e6eeea; border-color: #d5e3db;
        }
    )css"));
    setFixedHeight(32);
    hide();
}

QToolButton* TableToolBar::addAlignmentButton(Qt::Alignment alignment, const QString& tooltip)
{
    auto* button = new QToolButton(this);
    button->setObjectName(QStringLiteral("tableAlignButton"));
    button->setIcon(alignmentIcon(alignment));
    button->setIconSize(QSize(18, 18));
    button->setFixedSize(27, 26);
    button->setCheckable(true);
    button->setToolTip(tooltip);
    button->setAccessibleName(tooltip);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::PointingHandCursor);
    button->setProperty("alignment", int(alignment));
    connect(button, &QToolButton::clicked, this, [this, alignment] {
        emit alignmentRequested(alignment);
    });
    static_cast<QHBoxLayout*>(layout())->addWidget(button);
    alignmentButtons_.append(button);
    return button;
}

void TableToolBar::setTableState(int rows, int columns, Qt::Alignment alignment)
{
    rows_ = rows;
    columns_ = columns;
    for (auto* button : alignmentButtons_) {
        button->setChecked(Qt::Alignment(button->property("alignment").toInt()) == alignment);
    }
}

void TableToolBar::showAdjustPanel()
{
    if (adjustPanel_) {
        adjustPanel_->close();
        return;
    }
    auto* popup = new TableAdjustPopup(rows_, columns_, [this](TableOperation operation) {
        emit operationRequested(operation);
    });
    adjustPanel_ = popup;
    const QPoint buttonTopLeft = adjustButton_->mapToGlobal(QPoint(0, 0));
    const QSize size = popup->sizeHint();
    QPoint position(buttonTopLeft.x(), buttonTopLeft.y() + adjustButton_->height() + 4);
    const QScreen* screen = QGuiApplication::screenAt(buttonTopLeft);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (screen) {
        const QRect available = screen->availableGeometry();
        if (position.y() + size.height() > available.bottom() + 1) {
            position.setY(buttonTopLeft.y() - size.height() - 4);
        }
        position.setX(qBound(available.left(), position.x(),
            qMax(available.left(), available.right() + 1 - size.width())));
        position.setY(qBound(available.top(), position.y(),
            qMax(available.top(), available.bottom() + 1 - size.height())));
    }
    popup->move(position);
    popup->show();
    popup->raise();
}

void TableToolBar::hideEvent(QHideEvent* event)
{
    if (adjustPanel_) adjustPanel_->close();
    QWidget::hideEvent(event);
}
