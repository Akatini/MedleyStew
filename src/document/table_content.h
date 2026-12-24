#pragma once

#include "inline_format.h"

#include <QList>
#include <QString>

struct TableRun {
    QString text;
    InlineOverride inlineFormat;
    bool operator==(const TableRun&) const = default;
};

struct TableParagraph {
    QList<TableRun> runs;
    int paragraphStyleId = -1;
    bool operator==(const TableParagraph&) const = default;
};

struct TableCellData {
    int row = 0;
    int column = 0;
    int rowSpan = 1;
    int columnSpan = 1;
    QList<TableParagraph> paragraphs;
    bool operator==(const TableCellData&) const = default;
};

struct TableData {
    int rows = 0;
    int columns = 0;
    int headerRows = 0;
    int styleId = -1;
    QList<qreal> columnWidths;
    QList<int> columnAlignments;
    QList<TableCellData> cells;
};
