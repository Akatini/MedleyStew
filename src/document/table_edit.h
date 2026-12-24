#pragma once

#include <QTextCursor>
#include <QTextFormat>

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

constexpr int CellAlignmentProperty = QTextFormat::UserProperty + 43;

bool canApply(const QTextCursor& cursor, TableOperation operation);
QTextCursor apply(QTextCursor cursor, TableOperation operation);
Qt::Alignment alignmentOf(const QTextCursor& cursor);
void setAlignment(QTextCursor cursor, Qt::Alignment alignment);

}
