#pragma once

#include <QTextCursor>

enum class TableOperation {
    InsertRowAbove,
    InsertRowBelow,
    InsertColumnLeft,
    InsertColumnRight,
    DeleteRow,
    DeleteColumn,
    MergeCells,
    SplitCell,
};

namespace TableEdit {

bool canApply(const QTextCursor& cursor, TableOperation operation);
QTextCursor apply(QTextCursor cursor, TableOperation operation);

}
