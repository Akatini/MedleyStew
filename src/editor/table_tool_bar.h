#pragma once

#include "document/table_edit.h"

#include <QList>
#include <QPointer>
#include <QWidget>

class QHideEvent;
class QToolButton;

class TableToolBar final : public QWidget
{
    Q_OBJECT

public:
    explicit TableToolBar(QWidget* parent = nullptr);

    void setTableState(int rows, int columns, Qt::Alignment alignment);

signals:
    void operationRequested(TableOperation operation);
    void alignmentRequested(Qt::Alignment alignment);

protected:
    void hideEvent(QHideEvent* event) override;

private:
    void showAdjustPanel();
    QToolButton* addAlignmentButton(Qt::Alignment alignment, const QString& tooltip);

    int rows_ = 0;
    int columns_ = 0;
    QToolButton* adjustButton_ = nullptr;
    QList<QToolButton*> alignmentButtons_;
    QPointer<QWidget> adjustPanel_;
};
