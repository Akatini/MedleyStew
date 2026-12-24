#pragma once

#include <QTextCursor>
#include <QTextFormat>

class QTextTable;

enum class TableOperation {
    InsertRowAbove,
    InsertRowBelow,
    InsertColumnLeft,
    InsertColumnRight,
    DeleteRow,
    DeleteColumn,
    MergeCells,
    SplitCell,
    InsertParagraphAbove,
    InsertParagraphBelow,
};

namespace TableEdit {

constexpr int ColumnAlignmentsProperty = QTextFormat::UserProperty + 44;

bool canApply(const QTextCursor& cursor, TableOperation operation);
QTextCursor apply(QTextCursor cursor, TableOperation operation);
QList<int> columnAlignments(const QTextTable& table);
void setColumnAlignments(QTextTable& table, const QList<int>& alignments);
Qt::Alignment alignmentOf(const QTextCursor& cursor);
void setAlignment(QTextCursor cursor, Qt::Alignment alignment);

}
