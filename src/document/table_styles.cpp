#include "table_styles.h"
#include "table_edit.h"

#include <QBrush>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QPair>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextTable>

#include <algorithm>
#include <cmath>

namespace {

constexpr qreal PixelsPerPoint = 4.0 / 3.0;
constexpr int TableStyleIdProperty = QTextFormat::UserProperty + 40;
constexpr int TableStyleLibraryProperty = QTextFormat::UserProperty + 41;
constexpr int TableStyleOrderProperty = QTextFormat::UserProperty + 42;

QJsonArray encodeStyle(const TableStyle& style)
{
    return QJsonArray{
        style.name,
        style.sourceWordId,
        style.outerBorder,
        style.outerColor.isValid() ? style.outerColor.name(QColor::HexRgb) : QString{},
        style.headerBorder,
        style.headerColor.isValid() ? style.headerColor.name(QColor::HexRgb) : QString{},
        style.innerHorizontal,
        style.innerHorizontalColor.isValid() ? style.innerHorizontalColor.name(QColor::HexRgb) : QString{},
        style.innerVertical,
        style.innerVerticalColor.isValid() ? style.innerVerticalColor.name(QColor::HexRgb) : QString{},
        style.padding,
        style.headerBackground.isValid() ? style.headerBackground.name(QColor::HexRgb) : QString{},
        style.bandedBackground.isValid() ? style.bandedBackground.name(QColor::HexRgb) : QString{},
        style.headerParagraphStyleId,
        style.bodyParagraphStyleId,
    };
}

std::optional<TableStyle> decodeStyle(const QJsonArray& values)
{
    if (values.size() != 15) {
        return std::nullopt;
    }
    TableStyle style;
    style.name = values.at(0).toString().trimmed();
    style.sourceWordId = values.at(1).toString();
    style.outerBorder = values.at(2).toDouble(-1);
    style.outerColor = QColor(values.at(3).toString());
    style.headerBorder = values.at(4).toDouble(-1);
    style.headerColor = QColor(values.at(5).toString());
    style.innerHorizontal = values.at(6).toDouble(-1);
    style.innerHorizontalColor = QColor(values.at(7).toString());
    style.innerVertical = values.at(8).toDouble(-1);
    style.innerVerticalColor = QColor(values.at(9).toString());
    style.padding = values.at(10).toDouble(-1);
    style.headerBackground = QColor(values.at(11).toString());
    style.bandedBackground = QColor(values.at(12).toString());
    style.headerParagraphStyleId = values.at(13).toInt(-1);
    style.bodyParagraphStyleId = values.at(14).toInt(-1);
    if (style.name.isEmpty() || style.name.size() > 253 || style.sourceWordId.size() > 253
        || style.outerBorder < 0 || style.outerBorder > 12 || style.headerBorder < 0 || style.headerBorder > 12
        || style.innerHorizontal < 0 || style.innerHorizontal > 12 || style.innerVertical < 0 || style.innerVertical > 12
        || style.padding < 0 || style.padding > 36
        || (style.outerBorder > 0 && !style.outerColor.isValid())
        || (style.headerBorder > 0 && !style.headerColor.isValid())
        || (style.innerHorizontal > 0 && !style.innerHorizontalColor.isValid())
        || (style.innerVertical > 0 && !style.innerVerticalColor.isValid())
        || style.headerParagraphStyleId < -1 || style.bodyParagraphStyleId < -1) {
        return std::nullopt;
    }
    return style;
}

QByteArray encodeLibrary(const QMap<int, TableStyle>& styles)
{
    QJsonArray entries;
    for (auto it = styles.cbegin(); it != styles.cend(); ++it) {
        entries.append(QJsonArray{it.key(), encodeStyle(it.value())});
    }
    return QJsonDocument(entries).toJson(QJsonDocument::Compact);
}

std::optional<QMap<int, TableStyle>> decodeLibrary(const QByteArray& bytes)
{
    if (bytes.isEmpty()) {
        return {};
    }
    const auto document = QJsonDocument::fromJson(bytes);
    if (!document.isArray() || document.array().size() > 256) {
        return std::nullopt;
    }
    QMap<int, TableStyle> result;
    for (const auto& value : document.array()) {
        const auto entry = value.toArray();
        if (entry.size() != 2) {
            return std::nullopt;
        }
        const int id = entry.at(0).toInt(-1);
        const auto style = decodeStyle(entry.at(1).toArray());
        if (id <= 0 || id > TableStyles::CustomStyleStart + 255 || !style || result.contains(id)) {
            return std::nullopt;
        }
        result.insert(id, *style);
    }
    return result;
}

void storeLibrary(QTextDocument& document, const QMap<int, TableStyle>& styles)
{
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    if (styles.isEmpty()) {
        format.clearProperty(TableStyleLibraryProperty);
    } else {
        format.setProperty(TableStyleLibraryProperty, encodeLibrary(styles));
    }
    root->setFrameFormat(format);
}

void storeOrder(QTextDocument& document, const QList<int>& order)
{
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    if (format.property(TableStyleOrderProperty).value<QList<int>>() == order) {
        return;
    }
    if (order.isEmpty()) {
        format.clearProperty(TableStyleOrderProperty);
    } else {
        format.setProperty(TableStyleOrderProperty, QVariant::fromValue(order));
    }
    root->setFrameFormat(format);
}

QList<int> storedOrder(const QTextDocument& document)
{
    return document.rootFrame()->frameFormat().property(TableStyleOrderProperty).value<QList<int>>();
}

TableStyle neutralStyle()
{
    TableStyle style;
    style.name = QStringLiteral("无样式");
    style.outerBorder = 0;
    style.headerBorder = 0;
    style.innerHorizontal = 0;
    style.innerVertical = 0;
    style.padding = 4;
    style.headerParagraphStyleId = int(NoteStyles::Style::TableBody);
    style.bodyParagraphStyleId = int(NoteStyles::Style::TableBody);
    return style;
}

void ensureParagraphStyle(QTextDocument& document, int styleId)
{
    if (styleId != int(NoteStyles::Style::TableBody) && styleId != int(NoteStyles::Style::TableHeader)) {
        return;
    }
    NoteStyles::ensureStyle(document, styleId);
}

QList<QTextLength> percentageLengths(const QList<qreal>& weights, int columns)
{
    QList<qreal> values = weights;
    if (values.size() != columns) {
        values = QList<qreal>(columns, 1.0);
    }
    qreal total = 0;
    for (qreal& value : values) {
        if (!(value > 0) || !std::isfinite(value)) {
            value = 0;
        }
        total += value;
    }
    if (total <= 0) {
        values = QList<qreal>(columns, 1.0);
        total = columns;
    }
    QList<QTextLength> lengths;
    lengths.reserve(columns);
    for (qreal value : values) {
        lengths.append(QTextLength(QTextLength::PercentageLength, value * 100.0 / total));
    }
    return lengths;
}

QList<qreal> widthWeights(const QTextTableFormat& format, int columns)
{
    QList<qreal> weights;
    const auto constraints = format.columnWidthConstraints();
    if (constraints.size() != columns) {
        return QList<qreal>(columns, 1.0);
    }
    for (const auto& constraint : constraints) {
        qreal value = constraint.rawValue();
        if (constraint.type() == QTextLength::VariableLength || !(value > 0)) {
            value = 1.0;
        }
        weights.append(value);
    }
    return weights;
}

QTextTableCellFormat cellFormatFor(const TableStyle& style, int row, int column, int rowSpan, int columnSpan,
                              int rows, int columns, int headerRows, const QTextTableCell& cell)
{
    QTextTableCellFormat format = cell.format().toTableCellFormat();
    const qreal padding = style.padding * PixelsPerPoint;
    format.setPadding(padding);
    format.clearBackground();

    const qreal outer = style.outerBorder * PixelsPerPoint;
    const qreal header = style.headerBorder * PixelsPerPoint;
    const qreal innerH = style.innerHorizontal * PixelsPerPoint;
    const qreal innerV = style.innerVertical * PixelsPerPoint;

    const qreal top = row == 0 ? outer : 0;
    const QColor topColor = style.outerColor;
    qreal bottom = 0;
    QColor bottomColor = style.innerHorizontalColor;
    if (row + rowSpan >= rows && outer > 0) {
        bottom = outer;
        bottomColor = style.outerColor;
    } else if (headerRows > 0 && row < headerRows && row + rowSpan >= headerRows && header > 0) {
        bottom = header;
        bottomColor = style.headerColor;
    } else if (innerH > 0) {
        bottom = innerH;
        bottomColor = style.innerHorizontalColor;
    }
    const bool hasVerticalOuter = style.innerVertical > 0;
    const qreal left = column == 0 && hasVerticalOuter ? outer : 0;
    const QColor leftColor = style.outerColor;
    qreal right = 0;
    QColor rightColor = style.innerVerticalColor;
    if (column + columnSpan >= columns) {
        if (hasVerticalOuter && outer > 0) {
            right = outer;
            rightColor = style.outerColor;
        }
    } else if (innerV > 0) {
        right = innerV;
        rightColor = style.innerVerticalColor;
    }

    const auto applyBorder = [](QTextTableCellFormat& f, qreal width, const QColor& color,
                                const auto& setWidth, const auto& setStyle, const auto& setBrush) {
        (f.*setWidth)(width);
        (f.*setStyle)(width > 0 ? QTextFrameFormat::BorderStyle_Solid : QTextFrameFormat::BorderStyle_None);
        (f.*setBrush)(width > 0 ? QBrush(color) : QBrush());
    };
    applyBorder(format, top, topColor, &QTextTableCellFormat::setTopBorder,
                &QTextTableCellFormat::setTopBorderStyle, &QTextTableCellFormat::setTopBorderBrush);
    applyBorder(format, bottom, bottomColor, &QTextTableCellFormat::setBottomBorder,
                &QTextTableCellFormat::setBottomBorderStyle, &QTextTableCellFormat::setBottomBorderBrush);
    applyBorder(format, left, leftColor, &QTextTableCellFormat::setLeftBorder,
                &QTextTableCellFormat::setLeftBorderStyle, &QTextTableCellFormat::setLeftBorderBrush);
    applyBorder(format, right, rightColor, &QTextTableCellFormat::setRightBorder,
                &QTextTableCellFormat::setRightBorderStyle, &QTextTableCellFormat::setRightBorderBrush);

    if (row < headerRows && style.headerBackground.isValid()) {
        format.setBackground(QBrush(style.headerBackground));
    } else if (row >= headerRows && style.bandedBackground.isValid()
               && ((row - headerRows) % 2 == 1)) {
        format.setBackground(QBrush(style.bandedBackground));
    }
    return format;
}

TableStyle styleFor(const QTextDocument& document, int styleId)
{
    if (styleId <= 0) {
        return neutralStyle();
    }
    const auto styles = TableStyles::library(document);
    if (styles.contains(styleId)) {
        return styles.value(styleId);
    }
    return TableStyles::factoryLibrary().value(TableStyles::GridPreset);
}

}

QMap<int, TableStyle> TableStyles::factoryLibrary()
{
    TableStyle threeLine;
    threeLine.name = QStringLiteral("三线表");
    threeLine.outerBorder = 1.0;
    threeLine.headerBorder = 0.5;
    threeLine.innerHorizontal = 0;
    threeLine.innerVertical = 0;
    threeLine.padding = 4;

    TableStyle noBorder;
    noBorder.name = QStringLiteral("无边框");
    noBorder.outerBorder = 0;
    noBorder.headerBorder = 0;
    noBorder.innerHorizontal = 0;
    noBorder.innerVertical = 0;
    noBorder.padding = 4;

    TableStyle grid;
    grid.name = QStringLiteral("网格线");
    grid.outerBorder = 0.75;
    grid.headerBorder = 0.75;
    grid.innerHorizontal = 0.5;
    grid.innerVertical = 0.5;
    grid.padding = 4;

    return {{ThreeLinePreset, threeLine}, {NoBorderPreset, noBorder}, {GridPreset, grid}};
}

QMap<int, TableStyle> TableStyles::library(const QTextDocument& document)
{
    const auto stored = decodeLibrary(document.rootFrame()->frameFormat().property(TableStyleLibraryProperty).toByteArray());
    return stored && !stored->isEmpty() ? *stored : factoryLibrary();
}

QList<int> TableStyles::order(const QTextDocument& document)
{
    const auto styles = library(document);
    const auto stored = storedOrder(document);
    QList<int> result;
    for (const int id : stored) {
        if (styles.contains(id) && !result.contains(id)) {
            result.append(id);
        }
    }
    if (result.isEmpty()) {
        for (int id : {GridPreset, ThreeLinePreset, NoBorderPreset}) {
            if (styles.contains(id)) result.append(id);
        }
    }
    for (auto it = styles.cbegin(); it != styles.cend(); ++it) {
        if (!result.contains(it.key())) result.append(it.key());
    }
    return result;
}

void TableStyles::setOrder(QTextDocument& document, const QList<int>& ids)
{
    const auto styles = library(document);
    QList<int> valid;
    for (const int id : ids) {
        if (styles.contains(id) && !valid.contains(id)) valid.append(id);
    }
    if (valid.isEmpty()) return;
    storeOrder(document, valid);
    document.setModified(true);
}

int TableStyles::defaultStyleId(const QTextDocument& document)
{
    const auto ids = order(document);
    return ids.isEmpty() ? ThreeLinePreset : ids.first();
}

TableStyle TableStyles::style(const QTextDocument& document, int id)
{
    const auto styles = library(document);
    if (styles.contains(id)) return styles.value(id);
    return styles.value(defaultStyleId(document));
}

QJsonObject TableStyles::snapshot(const QTextDocument& document)
{
    QJsonArray styles;
    const auto lib = library(document);
    for (auto it = lib.cbegin(); it != lib.cend(); ++it) {
        styles.append(QJsonArray{it.key(), encodeStyle(it.value())});
    }
    QJsonArray orderValues;
    for (const int id : order(document)) orderValues.append(id);
    return QJsonObject{{QStringLiteral("styles"), styles}, {QStringLiteral("order"), orderValues}};
}

bool TableStyles::hasCustomStyles(const QTextDocument& document)
{
    return library(document) != factoryLibrary() || order(document) != QList<int>{GridPreset, ThreeLinePreset, NoBorderPreset};
}

void TableStyles::restore(QTextDocument& document, const QJsonObject& data)
{
    if (data.isEmpty()) return;
    QMap<int, TableStyle> styles;
    for (const auto& value : data.value(QStringLiteral("styles")).toArray()) {
        const auto entry = value.toArray();
        if (entry.size() != 2) continue;
        const int id = entry.at(0).toInt(-1);
        const auto style = decodeStyle(entry.at(1).toArray());
        if (id > 0 && id <= CustomStyleStart + 255 && style) styles.insert(id, *style);
    }
    if (styles.isEmpty()) return;
    storeLibrary(document, styles);
    QList<int> orderValues;
    for (const auto& value : data.value(QStringLiteral("order")).toArray()) {
        const int id = value.toInt(-1);
        if (styles.contains(id) && !orderValues.contains(id)) orderValues.append(id);
    }
    if (!orderValues.isEmpty()) storeOrder(document, orderValues);
}

void TableStyles::reset(QTextDocument& document)
{
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    format.clearProperty(TableStyleLibraryProperty);
    format.clearProperty(TableStyleOrderProperty);
    root->setFrameFormat(format);
}

int TableStyles::save(QTextDocument& document, int id, const TableStyle& style)
{
    auto styles = library(document);
    if (id < 0) {
        id = CustomStyleStart;
        while (styles.contains(id) && id < CustomStyleStart + 256) ++id;
        if (id >= CustomStyleStart + 256) return 0;
    } else if (!styles.contains(id) && (id < 100 || id >= CustomStyleStart + 256)) {
        return 0;
    }
    if (styles.contains(id) && styles.value(id) == style) {
        return id;
    }
    styles.insert(id, style);
    storeLibrary(document, styles);
    if (!storedOrder(document).contains(id)) {
        auto currentOrder = order(document);
        if (!currentOrder.contains(id)) currentOrder.append(id);
        storeOrder(document, currentOrder);
    }
    for (auto* frame : document.rootFrame()->childFrames()) {
        if (auto* table = qobject_cast<QTextTable*>(frame)) {
            if (styleIdOf(*table) == id) applyStyle(*table, style, id);
        }
    }
    document.setModified(true);
    return id;
}

int TableStyles::styleIdOf(const QTextTable& table)
{
    return table.format().intProperty(TableStyleIdProperty);
}

void TableStyles::applyStyle(QTextTable& table, const TableStyle& style, int styleId)
{
    auto* document = table.document();
    if (!document) return;
    QTextCursor transaction(document);
    transaction.beginEditBlock();

    ensureParagraphStyle(*document, int(NoteStyles::Style::TableBody));
    ensureParagraphStyle(*document, int(NoteStyles::Style::TableHeader));
    if (style.headerParagraphStyleId != int(NoteStyles::Style::TableBody)
        && style.headerParagraphStyleId != int(NoteStyles::Style::TableHeader)) {
        ensureParagraphStyle(*document, style.headerParagraphStyleId);
    }
    if (style.bodyParagraphStyleId != int(NoteStyles::Style::TableBody)
        && style.bodyParagraphStyleId != int(NoteStyles::Style::TableHeader)) {
        ensureParagraphStyle(*document, style.bodyParagraphStyleId);
    }

    QTextTableFormat format = table.format();
    format.setBorder(0);
    format.setBorderStyle(QTextFrameFormat::BorderStyle_None);
    format.setCellSpacing(0);
    format.setCellPadding(0);
    format.setBorderCollapse(true);
    format.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    auto constraints = format.columnWidthConstraints();
    if (constraints.size() != table.columns() || constraints.isEmpty()) {
        constraints = percentageLengths(QList<qreal>(table.columns(), 1.0), table.columns());
    }
    format.setColumnWidthConstraints(constraints);
    format.setProperty(TableStyleIdProperty, styleId);
    const int rows = table.rows();
    const int columns = table.columns();
    const int headerRows = qBound(0, format.headerRowCount(), rows);
    format.setHeaderRowCount(headerRows);
    struct SpanInfo { int row; int column; int rowSpan; int columnSpan; };
    struct CellInfo { int row; int column; int first; int last; int paragraphStyle; };
    QList<SpanInfo> spans;
    QList<CellInfo> cells;
    const int headerParagraph = style.headerParagraphStyleId >= 0
        ? style.headerParagraphStyleId : int(NoteStyles::Style::TableHeader);
    const int bodyParagraph = style.bodyParagraphStyleId >= 0
        ? style.bodyParagraphStyleId : int(NoteStyles::Style::TableBody);
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            auto cell = table.cellAt(row, column);
            if (!cell.isValid() || cell.row() != row || cell.column() != column) continue;
            const int rowSpan = cell.rowSpan();
            const int columnSpan = cell.columnSpan();
            if (rowSpan > 1 || columnSpan > 1) {
                spans.append({row, column, rowSpan, columnSpan});
            }
            cells.append({row, column, cell.firstPosition(), cell.lastPosition(),
                row < headerRows ? headerParagraph : bodyParagraph});
        }
    }
    const auto restoreSpans = [&] {
        for (const auto& span : spans) {
            const auto cell = table.cellAt(span.row, span.column);
            if (!cell.isValid() || cell.row() != span.row || cell.column() != span.column) continue;
            if (cell.rowSpan() != span.rowSpan || cell.columnSpan() != span.columnSpan) {
                table.mergeCells(span.row, span.column, span.rowSpan, span.columnSpan);
            }
        }
    };
    table.setFormat(format);
    restoreSpans();
    for (const auto& info : cells) {
        const auto settings = NoteStyles::styleSettings(*document, info.paragraphStyle);
        QTextBlock first = document->findBlock(info.first);
        for (auto block = first; block.isValid() && block.position() <= info.last; block = block.next()) {
            NoteStyles::applyStyle(QTextCursor(block), settings.base, {}, info.paragraphStyle);
        }
    }
    restoreSpans();
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            auto cell = table.cellAt(row, column);
            if (!cell.isValid() || cell.row() != row || cell.column() != column) continue;
            const auto cellFormat = cellFormatFor(style, row, column, cell.rowSpan(), cell.columnSpan(),
                rows, columns, headerRows, cell);
            cell.setFormat(cellFormat);
            const auto savedFormat = cell.format().toTableCellFormat();
            if (savedFormat.hasProperty(TableEdit::CellAlignmentProperty)) {
                const auto alignment = Qt::Alignment(savedFormat.intProperty(TableEdit::CellAlignmentProperty));
                QTextBlock first = document->findBlock(cell.firstPosition());
                for (auto block = first; block.isValid() && block.position() <= cell.lastPosition(); block = block.next()) {
                    auto blockFormat = block.blockFormat();
                    blockFormat.setAlignment(alignment);
                    QTextCursor(block).setBlockFormat(blockFormat);
                }
            }
        }
    }
    transaction.endEditBlock();
}

void TableStyles::applyStyle(QTextTable& table, int styleId)
{
    if (styleId < 0) {
        styleId = styleIdOf(table);
    }
    if (styleId < 0) styleId = defaultStyleId(*table.document());
    applyStyle(table, styleFor(*table.document(), styleId), styleId);
}

void TableStyles::assignStyle(QTextTable& table, int styleId)
{
    applyStyle(table, styleFor(*table.document(), styleId), styleId);
}

void TableStyles::clearStyle(QTextCursor cursor)
{
    auto* table = cursor.currentTable();
    if (!table) return;
    applyStyle(*table, neutralStyle(), 0);
}

QTextCursor TableStyles::cursorAfterTable(QTextDocument& document, QTextTable* table)
{
    QTextCursor cursor(&document);
    if (!table) {
        cursor.movePosition(QTextCursor::End);
        return cursor;
    }
    const int end = qMax(0, document.characterCount() - 1);
    const int after = qBound(0, table->lastPosition() + 1, end);
    cursor.setPosition(after);
    int guard = 0;
    while (cursor.currentTable() == table && guard++ < 8) {
        if (!cursor.movePosition(QTextCursor::NextCharacter)) break;
    }
    if (cursor.currentTable() == table) {
        cursor.movePosition(QTextCursor::End);
    }
    return cursor;
}

QTextCursor TableStyles::insert(QTextDocument& document, QTextCursor cursor, int rows, int columns, bool headerRow,
                                int styleId)
{
    rows = qBound(1, rows, 200);
    columns = qBound(1, columns, 100);
    TableData data;
    data.rows = rows;
    data.columns = columns;
    data.headerRows = headerRow ? 1 : 0;
    data.styleId = styleId;
    return insertData(document, cursor, data, styleId);
}

QTextCursor TableStyles::insertData(QTextDocument& document, QTextCursor cursor, const TableData& data,
                                    int styleId, QTextTable** tableOut)
{
    if (tableOut) *tableOut = nullptr;
    if (data.rows <= 0 || data.columns <= 0) {
        return cursor;
    }
    if (cursor.document() != &document) {
        cursor = QTextCursor(&document);
    }
    if (auto* current = cursor.currentTable()) {
        cursor = cursorAfterTable(document, current);
    }
    const int rows = qBound(1, data.rows, 200);
    const int columns = qBound(1, data.columns, 100);
    int resolvedStyleId = styleId > 0 ? styleId : (data.styleId > 0 ? data.styleId : defaultStyleId(document));
    const auto style = styleFor(document, resolvedStyleId);
    QTextTableFormat format;
    format.setColumns(columns);
    format.setCellSpacing(0);
    format.setCellPadding(0);
    format.setBorder(0);
    format.setBorderStyle(QTextFrameFormat::BorderStyle_None);
    format.setBorderCollapse(true);
    format.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    format.setAlignment(Qt::AlignHCenter);
    format.setHeaderRowCount(qBound(0, data.headerRows, rows));
    format.setColumnWidthConstraints(percentageLengths(data.columnWidths, columns));
    format.setProperty(TableStyleIdProperty, resolvedStyleId);

    cursor.beginEditBlock();
    QTextTable* table = cursor.insertTable(rows, columns, format);
    if (!table) {
        cursor.endEditBlock();
        return cursor;
    }
    QSet<QPair<int, int>> merged;
    for (const auto& cell : data.cells) {
        if (cell.rowSpan <= 1 && cell.columnSpan <= 1) continue;
        if (cell.row < 0 || cell.column < 0 || cell.row >= rows || cell.column >= columns) continue;
        const int rowSpan = qBound(1, cell.rowSpan, rows - cell.row);
        const int columnSpan = qBound(1, cell.columnSpan, columns - cell.column);
        if (rowSpan > 1 || columnSpan > 1) {
            table->mergeCells(cell.row, cell.column, rowSpan, columnSpan);
            merged.insert({cell.row, cell.column});
        }
    }
    applyStyle(*table, style, resolvedStyleId);

    const int headerRows = qBound(0, format.headerRowCount(), rows);
    for (const auto& cellData : data.cells) {
        if (cellData.row < 0 || cellData.column < 0 || cellData.row >= rows || cellData.column >= columns) continue;
        auto cell = table->cellAt(cellData.row, cellData.column);
        if (!cell.isValid() || cell.row() != cellData.row || cell.column() != cellData.column) continue;
        if (cellData.paragraphs.isEmpty()) continue;
        const int defaultParagraph = cellData.row < headerRows
            ? style.headerParagraphStyleId : style.bodyParagraphStyleId;
        QTextCursor cellCursor = cell.firstCursorPosition();
        for (int index = 0; index < cellData.paragraphs.size(); ++index) {
            const auto& paragraph = cellData.paragraphs.at(index);
            const int paragraphStyleId = paragraph.paragraphStyleId >= 0
                ? paragraph.paragraphStyleId : defaultParagraph;
            auto block = cellCursor.block();
            if (index > 0) {
                cellCursor.movePosition(QTextCursor::EndOfBlock);
                cellCursor.insertBlock();
                block = cellCursor.block();
            }
            const auto settings = NoteStyles::styleSettings(document, paragraphStyleId);
            NoteStyles::applyStyle(cellCursor, settings.base, {}, paragraphStyleId);
            const auto base = NoteStyles::baseCharacterFormat(block);
            for (const auto& run : paragraph.runs) {
                const auto runFormat = InlineFormat::apply(base, run.inlineFormat);
                cellCursor.insertText(run.text, runFormat);
            }
        }
    }
    for (const auto& cellData : data.cells) {
        if (cellData.rowSpan <= 1 && cellData.columnSpan <= 1) continue;
        if (cellData.row < 0 || cellData.column < 0 || cellData.row >= rows || cellData.column >= columns) continue;
        const int rowSpan = qBound(1, cellData.rowSpan, rows - cellData.row);
        const int columnSpan = qBound(1, cellData.columnSpan, columns - cellData.column);
        const auto cell = table->cellAt(cellData.row, cellData.column);
        if (!cell.isValid() || cell.row() != cellData.row || cell.column() != cellData.column) continue;
        if (cell.rowSpan() != rowSpan || cell.columnSpan() != columnSpan) {
            table->mergeCells(cellData.row, cellData.column, rowSpan, columnSpan);
        }
    }
    for (const auto& cellData : data.cells) {
        if (cellData.alignment == 0) continue;
        if (cellData.row < 0 || cellData.column < 0 || cellData.row >= rows || cellData.column >= columns) continue;
        auto cell = table->cellAt(cellData.row, cellData.column);
        if (!cell.isValid() || cell.row() != cellData.row || cell.column() != cellData.column) continue;
        auto cellFormat = cell.format().toTableCellFormat();
        cellFormat.setProperty(TableEdit::CellAlignmentProperty, cellData.alignment);
        cell.setFormat(cellFormat);
    }
    applyStyle(*table, style, resolvedStyleId);
    cursor.endEditBlock();
    if (tableOut) *tableOut = table;
    return table->cellAt(0, 0).firstCursorPosition();
}

TableData TableStyles::content(const QTextTable& table)
{
    TableData data;
    data.rows = table.rows();
    data.columns = table.columns();
    data.headerRows = qBound(0, table.format().headerRowCount(), data.rows);
    data.styleId = styleIdOf(table);
    data.columnWidths = widthWeights(table.format(), data.columns);
    const auto* document = table.document();
    if (!document) return data;
    for (int row = 0; row < data.rows; ++row) {
        for (int column = 0; column < data.columns; ++column) {
            const auto cell = table.cellAt(row, column);
            if (!cell.isValid() || cell.row() != row || cell.column() != column) continue;
            TableCellData cellData;
            cellData.row = row;
            cellData.column = column;
            cellData.rowSpan = cell.rowSpan();
            cellData.columnSpan = cell.columnSpan();
            const auto cellFormat = cell.format().toTableCellFormat();
            if (cellFormat.hasProperty(TableEdit::CellAlignmentProperty)) {
                cellData.alignment = cellFormat.intProperty(TableEdit::CellAlignmentProperty);
            }
            QTextBlock first = document->findBlock(cell.firstPosition());
            for (auto block = first; block.isValid() && block.position() <= cell.lastPosition(); block = block.next()) {
                TableParagraph paragraph;
                paragraph.paragraphStyleId = NoteStyles::styleIdOf(block);
                for (const auto& run : NoteStyles::runsOf(block)) {
                    if (run.image) continue;
                    paragraph.runs.append({run.text, run.inlineFormat});
                }
                cellData.paragraphs.append(paragraph);
            }
            if (cellData.paragraphs.isEmpty()) {
                TableParagraph paragraph;
                paragraph.paragraphStyleId = row < data.headerRows
                    ? int(NoteStyles::Style::TableHeader) : int(NoteStyles::Style::TableBody);
                cellData.paragraphs.append(paragraph);
            }
            data.cells.append(cellData);
        }
    }
    return data;
}
