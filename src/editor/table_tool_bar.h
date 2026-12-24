#pragma once

#include "document/table_edit.h"

#include <QWidget>

class QToolButton;

class TableToolBar final : public QWidget
{
    Q_OBJECT

public:
    explicit TableToolBar(QWidget* parent = nullptr);

signals:
    void operationRequested(TableOperation operation);

private:
    QToolButton* addButton(TableOperation operation, const QString& tooltip);
};
