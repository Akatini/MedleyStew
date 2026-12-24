#include "table_clipboard.h"

#include <QBrush>
#include <QFont>
#include <QJsonValue>
#include <QMimeData>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextTable>

#include <algorithm>

namespace {

QTextTable* firstTable(QTextFrame* frame)
{
    if (!frame) return nullptr;
    for (auto* child : frame->childFrames()) {
        if (auto* table = qobject_cast<QTextTable*>(child)) {
            return table;
        }
        if (auto* nested = firstTable(child)) {
            return nested;
        }
    }
    return nullptr;
}

InlineOverride inlineOverrideOf(const QTextCharFormat& format)
{
    InlineOverride overrides;
    if (format.fontWeight() >= QFont::Bold) {
        overrides.bold = true;
    }
    if (format.fontItalic()) {
        overrides.italic = true;
    }
    if (format.fontUnderline()) {
        overrides.underline = true;
    }
    if (format.fontStrikeOut()) {
        overrides.strike = true;
    }
    if (format.verticalAlignment() == QTextCharFormat::AlignSuperScript) {
        overrides.vertical = InlineOverride::Vertical::Superscript;
    } else if (format.verticalAlignment() == QTextCharFormat::AlignSubScript) {
        overrides.vertical = InlineOverride::Vertical::Subscript;
    }
    const QColor color = format.foreground().color();
    if (format.foreground().style() != Qt::NoBrush && color.isValid()
        && color.rgb() != QColor(Qt::black).rgb()) {
        overrides.color = color;
    }
    const QColor background = format.background().color();
    if (format.background().style() != Qt::NoBrush && background.isValid()
        && background.alpha() > 0 && background.rgb() != QColor(Qt::white).rgb()) {
        overrides.background = background;
    }
    return overrides;
}

QList<TableParagraph> paragraphsOf(const QTextTableCell& cell, const QTextDocument& document)
{
    QList<TableParagraph> result;
    QTextBlock first = document.findBlock(cell.firstPosition());
    for (auto block = first; block.isValid() && block.position() <= cell.lastPosition(); block = block.next()) {
        TableParagraph paragraph;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto format = fragment.charFormat();
            if (format.isImageFormat()) continue;
            auto text = fragment.text();
            text.remove(QChar::ObjectReplacementCharacter);
            if (text.isEmpty()) continue;
            TableRun run;
            run.text = text;
            run.inlineFormat = inlineOverrideOf(format);
            if (!paragraph.runs.isEmpty() && paragraph.runs.last().inlineFormat == run.inlineFormat) {
                paragraph.runs.last().text += run.text;
            } else {
                paragraph.runs.append(run);
            }
        }
        result.append(paragraph);
    }
    return result;
}

QList<qreal> columnWidthsOf(const QTextTableFormat& format, int columns)
{
    QList<qreal> widths;
    const auto constraints = format.columnWidthConstraints();
    if (constraints.size() != columns) {
        return QList<qreal>(columns, 1.0);
    }
    for (const auto& constraint : constraints) {
        qreal value = constraint.rawValue();
        if (constraint.type() == QTextLength::VariableLength || !(value > 0)) value = 1.0;
        widths.append(value);
    }
    return widths;
}

QStringList parseDelimited(const QString& text, QChar delimiter, bool& ok)
{
    ok = false;
    QStringList fields;
    QString current;
    bool quoted = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (quoted) {
            if (ch == u'"') {
                if (i + 1 < text.size() && text.at(i + 1) == u'"') {
                    current += u'"';
                    ++i;
                } else {
                    quoted = false;
                }
            } else {
                current += ch;
            }
        } else if (ch == u'"' && current.isEmpty()) {
            quoted = true;
        } else if (ch == delimiter) {
            fields.append(current);
            current.clear();
        } else if (ch == u'\n') {
            fields.append(current);
            current.clear();
            fields.append(QStringLiteral("\n"));
        } else if (ch != u'\r') {
            current += ch;
        }
    }
    if (quoted) {
        return {};
    }
    fields.append(current);
    ok = true;
    return fields;
}

}

std::optional<TableData> TableClipboard::read(const QMimeData& data)
{
    if (data.hasHtml()) {
        if (auto table = fromHtml(data.html())) {
            return table;
        }
    }
    if (data.hasText()) {
        if (auto table = fromTsv(data.text())) {
            return table;
        }
    }
    return std::nullopt;
}

std::optional<TableData> TableClipboard::fromHtml(const QString& html)
{
    if (!html.contains(QStringLiteral("<table"), Qt::CaseInsensitive)) {
        return std::nullopt;
    }
    QTextDocument parsed;
    parsed.setHtml(html);
    QTextTable* table = firstTable(parsed.rootFrame());
    if (!table || table->rows() <= 0 || table->columns() <= 0) {
        return std::nullopt;
    }
    TableData result;
    result.rows = table->rows();
    result.columns = table->columns();
    result.headerRows = qBound(0, table->format().headerRowCount(), result.rows);
    if (result.headerRows == 0 && html.contains(QStringLiteral("<th"), Qt::CaseInsensitive)) {
        result.headerRows = 1;
    }
    result.columnWidths = columnWidthsOf(table->format(), result.columns);
    QSet<int> visited;
    for (int row = 0; row < result.rows; ++row) {
        for (int column = 0; column < result.columns; ++column) {
            const auto cell = table->cellAt(row, column);
            if (!cell.isValid() || cell.row() != row || cell.column() != column) continue;
            if (visited.contains(cell.firstPosition())) continue;
            visited.insert(cell.firstPosition());
            TableCellData cellData;
            cellData.row = row;
            cellData.column = column;
            cellData.rowSpan = cell.rowSpan();
            cellData.columnSpan = cell.columnSpan();
            cellData.paragraphs = paragraphsOf(cell, parsed);
            if (cellData.paragraphs.isEmpty()) {
                cellData.paragraphs.append(TableParagraph{});
            }
            result.cells.append(cellData);
        }
    }
    return result;
}

std::optional<TableData> TableClipboard::fromTsv(const QString& text)
{
    if (!text.contains(u'\t')) {
        return std::nullopt;
    }
    QString normalized = text;
    while (normalized.endsWith(u'\n') || normalized.endsWith(u'\r')) {
        normalized.chop(1);
    }
    bool ok = false;
    const auto fields = parseDelimited(normalized, u'\t', ok);
    if (!ok || fields.isEmpty()) {
        return std::nullopt;
    }
    QList<QStringList> rows;
    QStringList current;
    for (const auto& field : fields) {
        if (field == QStringLiteral("\n")) {
            rows.append(current);
            current.clear();
        } else {
            current.append(field);
        }
    }
    rows.append(current);
    while (!rows.isEmpty() && std::ranges::all_of(rows.last(), [](const QString& field) { return field.isEmpty(); })) {
        rows.removeLast();
    }
    if (rows.isEmpty()) {
        return std::nullopt;
    }
    int columns = 0;
    for (const auto& row : rows) columns = qMax(columns, int(row.size()));
    if (columns < 2) {
        return std::nullopt;
    }
    TableData result;
    result.rows = rows.size();
    result.columns = columns;
    result.columnWidths = QList<qreal>(columns, 1.0);
    for (int row = 0; row < rows.size(); ++row) {
        const auto& values = rows.at(row);
        for (int column = 0; column < columns; ++column) {
            TableCellData cell;
            cell.row = row;
            cell.column = column;
            TableParagraph paragraph;
            if (column < values.size() && !values.at(column).isEmpty()) {
                paragraph.runs.append({values.at(column), InlineOverride{}});
            }
            cell.paragraphs.append(paragraph);
            result.cells.append(cell);
        }
    }
    return result;
}
