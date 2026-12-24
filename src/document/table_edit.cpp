#include "table_edit.h"
#include "table_styles.h"

#include <QTextTable>

namespace {

void adjustInsertedColumn(QTextTable* table, int at)
{
    auto format = table->format();
    const auto constraints = format.columnWidthConstraints();
    if (constraints.size() == table->columns()) return;
    if (constraints.size() != table->columns() - 1) return;
    QList<qreal> weights;
    for (const auto& constraint : constraints) {
        weights.append(constraint.type() == QTextLength::VariableLength ? 1.0 : qMax(0.01, constraint.rawValue()));
    }
    weights.insert(qBound(0, at, weights.size()), 1.0);
    qreal total = 0;
    for (qreal weight : weights) total += weight;
    QList<QTextLength> updated;
    for (qreal weight : weights) {
        updated.append(QTextLength(QTextLength::PercentageLength, weight * 100.0 / total));
    }
    format.setColumnWidthConstraints(updated);
    table->setFormat(format);
}

void adjustRemovedColumn(QTextTable* table, int at)
{
    auto format = table->format();
    const auto constraints = format.columnWidthConstraints();
    if (constraints.size() != table->columns() + 1 || at < 0 || at >= constraints.size()) return;
    QList<qreal> weights;
    for (int index = 0; index < constraints.size(); ++index) {
        if (index == at) continue;
        const auto& constraint = constraints.at(index);
        weights.append(constraint.type() == QTextLength::VariableLength ? 1.0 : qMax(0.01, constraint.rawValue()));
    }
    qreal total = 0;
    for (qreal weight : weights) total += weight;
    QList<QTextLength> updated;
    for (qreal weight : weights) {
        updated.append(QTextLength(QTextLength::PercentageLength, weight * 100.0 / total));
    }
    format.setColumnWidthConstraints(updated);
    table->setFormat(format);
}

}

bool TableEdit::canApply(const QTextCursor& cursor, TableOperation operation)
{
    auto* table = cursor.currentTable();
    if (!table) return false;
    const auto cell = table->cellAt(cursor);
    if (!cell.isValid()) return false;
    switch (operation) {
    case TableOperation::DeleteRow:
        return table->rows() > 1;
    case TableOperation::DeleteColumn:
        return table->columns() > 1;
    case TableOperation::MergeCells: {
        if (!cursor.hasSelection()) return false;
        const auto start = table->cellAt(cursor.selectionStart());
        const auto end = table->cellAt(qMax(cursor.selectionStart(), cursor.selectionEnd() - 1));
        return start.isValid() && end.isValid()
            && (start.row() != end.row() || start.column() != end.column());
    }
    case TableOperation::SplitCell:
        return cell.rowSpan() > 1 || cell.columnSpan() > 1;
    default:
        return true;
    }
}

QTextCursor TableEdit::apply(QTextCursor cursor, TableOperation operation)
{
    auto* table = cursor.currentTable();
    if (!table) return cursor;
    auto cell = table->cellAt(cursor);
    if (!cell.isValid()) return cursor;
    const int row = cell.row();
    const int column = cell.column();
    const int styleId = TableStyles::styleIdOf(*table);
    cursor.beginEditBlock();
    int targetRow = row;
    int targetColumn = column;
    switch (operation) {
    case TableOperation::InsertRowAbove:
        table->insertRows(row, 1);
        targetRow = row;
        break;
    case TableOperation::InsertRowBelow:
        targetRow = row + cell.rowSpan();
        table->insertRows(targetRow, 1);
        break;
    case TableOperation::InsertColumnLeft:
        table->insertColumns(column, 1);
        adjustInsertedColumn(table, column);
        targetColumn = column;
        break;
    case TableOperation::InsertColumnRight:
        targetColumn = column + cell.columnSpan();
        table->insertColumns(targetColumn, 1);
        adjustInsertedColumn(table, targetColumn);
        break;
    case TableOperation::DeleteRow:
        if (table->rows() <= 1) {
            cursor.endEditBlock();
            return cursor;
        }
        table->removeRows(row, 1);
        targetRow = qMin(row, table->rows() - 1);
        break;
    case TableOperation::DeleteColumn:
        if (table->columns() <= 1) {
            cursor.endEditBlock();
            return cursor;
        }
        table->removeColumns(column, 1);
        adjustRemovedColumn(table, column);
        targetColumn = qMin(column, table->columns() - 1);
        break;
    case TableOperation::MergeCells: {
        if (!cursor.hasSelection()) {
            cursor.endEditBlock();
            return cursor;
        }
        const auto startCell = table->cellAt(cursor.selectionStart());
        const auto endCell = table->cellAt(qMax(cursor.selectionStart(), cursor.selectionEnd() - 1));
        if (!startCell.isValid() || !endCell.isValid()) {
            cursor.endEditBlock();
            return cursor;
        }
        const int firstRow = qMin(startCell.row(), endCell.row());
        const int lastRow = qMax(startCell.row() + startCell.rowSpan() - 1, endCell.row() + endCell.rowSpan() - 1);
        const int firstColumn = qMin(startCell.column(), endCell.column());
        const int lastColumn = qMax(startCell.column() + startCell.columnSpan() - 1, endCell.column() + endCell.columnSpan() - 1);
        if (firstRow == lastRow && firstColumn == lastColumn) {
            cursor.endEditBlock();
            return cursor;
        }
        table->mergeCells(firstRow, firstColumn, lastRow - firstRow + 1, lastColumn - firstColumn + 1);
        targetRow = firstRow;
        targetColumn = firstColumn;
        break;
    }
    case TableOperation::SplitCell:
        if (cell.rowSpan() <= 1 && cell.columnSpan() <= 1) {
            cursor.endEditBlock();
            return cursor;
        }
        table->splitCell(row, column, 1, 1);
        targetRow = row;
        targetColumn = column;
        break;
    }
    TableStyles::applyStyle(*table, styleId);
    cursor.endEditBlock();
    const auto target = table->cellAt(qBound(0, targetRow, table->rows() - 1),
        qBound(0, targetColumn, table->columns() - 1));
    if (target.isValid()) {
        return target.firstCursorPosition();
    }
    return cursor;
}
