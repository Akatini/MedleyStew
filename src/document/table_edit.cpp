#include "table_edit.h"
#include "table_styles.h"
#include "note_styles.h"

#include <QTextBlock>
#include <QTextDocument>
#include <QTextTable>

#include <algorithm>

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

void applyLayoutSpacerFormat(QTextCursor& cursor, QTextBlock block)
{
    cursor.setPosition(block.position());
    auto blockFormat = block.blockFormat();
    blockFormat.setTopMargin(0);
    blockFormat.setBottomMargin(0);
    blockFormat.setLeftMargin(0);
    blockFormat.setRightMargin(0);
    blockFormat.setTextIndent(0);
    blockFormat.setLineHeight(0, QTextBlockFormat::FixedHeight);
    blockFormat.setProperty(TableEdit::LayoutSpacerProperty, true);
    cursor.setBlockFormat(blockFormat);
    QTextCharFormat charFormat;
    charFormat.setFontPointSize(0.5);
    cursor.setBlockCharFormat(charFormat);
}

}

bool TableEdit::isLayoutSpacer(const QTextBlock& block)
{
    return block.isValid() && block.text().isEmpty()
        && block.blockFormat().boolProperty(LayoutSpacerProperty);
}

namespace {

bool blockNeighborsTable(const QTextBlock& target, bool before)
{
    auto* document = target.document();
    if (!document || !target.isValid()) return false;
    struct Item {
        QTextBlock block;
        bool table = false;
    };
    QList<Item> items;
    for (auto it = document->rootFrame()->begin(); !it.atEnd(); ++it) {
        if (auto* frame = it.currentFrame()) {
            items.append({QTextBlock(), qobject_cast<QTextTable*>(frame) != nullptr});
        } else if (auto block = it.currentBlock(); block.isValid()) {
            items.append({block, false});
        }
    }
    for (int index = 0; index < items.size(); ++index) {
        if (items.at(index).table || !items.at(index).block.isValid()) continue;
        if (items.at(index).block.position() != target.position()) continue;
        const int other = index + (before ? -1 : 1);
        return other >= 0 && other < items.size() && items.at(other).table;
    }
    return false;
}

}

void TableEdit::hideLayoutSpacers(QTextDocument& document)
{
    auto* root = document.rootFrame();
    if (!root) return;
    struct Item {
        QTextBlock block;
        bool table = false;
    };
    QList<Item> items;
    for (auto it = root->begin(); !it.atEnd(); ++it) {
        if (auto* frame = it.currentFrame()) {
            items.append({QTextBlock(), qobject_cast<QTextTable*>(frame) != nullptr});
        } else if (auto block = it.currentBlock(); block.isValid()) {
            items.append({block, false});
        }
    }
    struct Change {
        QTextBlock block;
        bool makeSpacer = false;
    };
    QList<Change> changes;
    for (int index = 0; index < items.size(); ++index) {
        const auto& item = items.at(index);
        if (item.table || !item.block.isValid()) continue;
        const bool adjacent = (index > 0 && items.at(index - 1).table)
            || (index + 1 < items.size() && items.at(index + 1).table);
        if (adjacent && item.block.text().isEmpty()) {
            if (!isLayoutSpacer(item.block)) changes.append({item.block, true});
        } else if (isLayoutSpacer(item.block)) {
            changes.append({item.block, false});
        }
    }
    if (changes.isEmpty()) return;
    QTextCursor transaction(&document);
    transaction.joinPreviousEditBlock();
    for (const auto& change : changes) {
        if (!change.block.isValid()) continue;
        if (change.makeSpacer) {
            applyLayoutSpacerFormat(transaction, change.block);
        } else {
            transaction.setPosition(change.block.position());
            const int styleId = NoteStyles::defaultStyleId(document);
            const auto settings = NoteStyles::styleSettings(document, styleId);
            NoteStyles::applyStyle(transaction, settings.base, {}, styleId);
        }
    }
    transaction.endEditBlock();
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
    if (operation == TableOperation::InsertParagraphAbove || operation == TableOperation::InsertParagraphBelow) {
        auto* document = table->document();
        if (!document) return cursor;
        cursor.beginEditBlock();
        QTextCursor target(document);
        if (operation == TableOperation::InsertParagraphAbove) {
            const int previousPosition = qBound(0, table->firstPosition() - 1, document->characterCount() - 1);
            QTextCursor before(document);
            before.setPosition(previousPosition);
            before.movePosition(QTextCursor::EndOfBlock);
            const auto previousBlock = before.block();
            int paragraphPosition = previousBlock.position();
            if (!previousBlock.text().isEmpty()) {
                before.insertBlock(QTextBlockFormat{}, QTextCharFormat{});
                paragraphPosition = before.block().position();
            }
            QTextCursor spacer(document);
            spacer.setPosition(paragraphPosition);
            spacer.insertBlock(QTextBlockFormat{}, QTextCharFormat{});
            target = QTextCursor(spacer.block().previous());
        } else {
            QTextCursor after = TableStyles::cursorAfterTable(*document, table);
            if (after.currentTable() == table) {
                after.movePosition(QTextCursor::End);
            }
            const auto trailingBlock = after.block();
            const bool trailingEmpty = trailingBlock.text().isEmpty();
            QTextCursor split(document);
            split.setPosition(trailingBlock.position());
            split.insertBlock(trailingBlock.blockFormat());
            if (trailingEmpty) {
                target = split;
            } else {
                QTextCursor content(document);
                content.setPosition(split.position());
                content.insertBlock(content.block().blockFormat());
                target = QTextCursor(content.block().previous());
            }
        }
        if (blockNeighborsTable(target.block(), true)) {
            QTextCursor inserted(document);
            inserted.setPosition(target.block().position());
            inserted.insertBlock(QTextBlockFormat{}, QTextCharFormat{});
            target = inserted;
        }
        if (blockNeighborsTable(target.block(), false)) {
            QTextCursor inserted(document);
            inserted.setPosition(target.block().position());
            inserted.insertBlock(QTextBlockFormat{}, QTextCharFormat{});
            target = QTextCursor(inserted.block().previous());
        }
        target.movePosition(QTextCursor::EndOfBlock);
        const int paragraphStyleId = NoteStyles::styleFromPrecedingText(target.block());
        const auto settings = NoteStyles::styleSettings(*document, paragraphStyleId);
        NoteStyles::applyStyle(target, settings.base, {}, paragraphStyleId);
        target.setPosition(target.block().position());
        cursor.endEditBlock();
        hideLayoutSpacers(*document);
        if (TableEdit::isLayoutSpacer(target.block())) {
            target.setPosition(target.block().position());
            NoteStyles::applyStyle(target, settings.base, {}, paragraphStyleId);
        }
        return target;
    }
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
        {
            auto alignments = columnAlignments(*table);
            alignments.resize(table->columns());
            table->insertColumns(column, 1);
            adjustInsertedColumn(table, column);
            alignments.insert(qBound(0, column, alignments.size()), 0);
            alignments.resize(table->columns());
            setColumnAlignments(*table, alignments);
        }
        targetColumn = column;
        break;
    case TableOperation::InsertColumnRight:
        targetColumn = column + cell.columnSpan();
        {
            auto alignments = columnAlignments(*table);
            alignments.resize(table->columns());
            table->insertColumns(targetColumn, 1);
            adjustInsertedColumn(table, targetColumn);
            alignments.insert(qBound(0, targetColumn, alignments.size()), 0);
            alignments.resize(table->columns());
            setColumnAlignments(*table, alignments);
        }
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
        {
            auto alignments = columnAlignments(*table);
            alignments.resize(table->columns());
            table->removeColumns(column, 1);
            adjustRemovedColumn(table, column);
            if (column >= 0 && column < alignments.size()) alignments.removeAt(column);
            alignments.resize(table->columns());
            setColumnAlignments(*table, alignments);
        }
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

QList<int> TableEdit::columnAlignments(const QTextTable& table)
{
    const auto format = table.format();
    if (!format.hasProperty(ColumnAlignmentsProperty)) return {};
    auto alignments = format.property(ColumnAlignmentsProperty).value<QList<int>>();
    if (alignments.size() != table.columns()) alignments.resize(table.columns());
    return alignments;
}

void TableEdit::setColumnAlignments(QTextTable& table, const QList<int>& alignments)
{
    auto format = table.format();
    if (alignments.isEmpty() || std::ranges::all_of(alignments, [](int value) { return value == 0; })) {
        format.clearProperty(ColumnAlignmentsProperty);
    } else {
        format.setProperty(ColumnAlignmentsProperty, QVariant::fromValue(alignments));
    }
    table.setFormat(format);
}

Qt::Alignment TableEdit::alignmentOf(const QTextCursor& cursor)
{
    auto* table = cursor.currentTable();
    if (!table) return {};
    const auto cell = table->cellAt(cursor);
    if (!cell.isValid()) return {};
    const auto alignments = columnAlignments(*table);
    const int alignment = alignments.value(cell.column(), 0);
    if (alignment != 0) return Qt::Alignment(alignment);
    const auto block = cursor.document()->findBlock(cell.firstPosition());
    return block.isValid() ? block.blockFormat().alignment() : Qt::Alignment{};
}

void TableEdit::setAlignment(QTextCursor cursor, Qt::Alignment alignment)
{
    auto* table = cursor.currentTable();
    if (!table || alignment == Qt::Alignment{}) return;
    const auto current = table->cellAt(cursor);
    if (!current.isValid()) return;
    int firstColumn = current.column();
    int lastColumn = current.column() + current.columnSpan() - 1;
    if (cursor.hasSelection()) {
        const int selectionStart = cursor.selectionStart();
        const int selectionEnd = cursor.selectionEnd();
        int minColumn = table->columns();
        int maxColumn = -1;
        for (int row = 0; row < table->rows(); ++row) {
            for (int column = 0; column < table->columns(); ++column) {
                const auto cell = table->cellAt(row, column);
                if (!cell.isValid() || cell.row() != row || cell.column() != column) continue;
                if (cell.firstPosition() > selectionEnd || cell.lastPosition() < selectionStart) continue;
                minColumn = qMin(minColumn, column);
                maxColumn = qMax(maxColumn, column + cell.columnSpan() - 1);
            }
        }
        if (maxColumn >= minColumn) {
            firstColumn = minColumn;
            lastColumn = maxColumn;
        }
    }
    auto alignments = columnAlignments(*table);
    alignments.resize(table->columns());
    for (int column = qBound(0, firstColumn, table->columns() - 1);
         column <= qBound(0, lastColumn, table->columns() - 1); ++column) {
        alignments[column] = int(alignment);
    }
    setColumnAlignments(*table, alignments);
    TableStyles::applyStyle(*table, TableStyles::styleIdOf(*table));
}
