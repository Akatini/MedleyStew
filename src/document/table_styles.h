#pragma once

#include "table_content.h"
#include "note_styles.h"

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QTextCursor>

class QTextDocument;
class QTextTable;

struct TableStyle {
    QString name;
    QString sourceWordId;
    qreal outerBorder = 0.75;
    QColor outerColor = Qt::black;
    qreal headerBorder = 0.5;
    QColor headerColor = Qt::black;
    qreal innerHorizontal = 0;
    QColor innerHorizontalColor = Qt::black;
    qreal innerVertical = 0;
    QColor innerVerticalColor = Qt::black;
    qreal padding = 4;
    QColor headerBackground;
    QColor bandedBackground;
    int headerParagraphStyleId = int(NoteStyles::Style::TableHeader);
    int bodyParagraphStyleId = int(NoteStyles::Style::TableBody);

    bool operator==(const TableStyle&) const = default;
};

namespace TableStyles {

constexpr int ThreeLinePreset = 1;
constexpr int NoBorderPreset = 2;
constexpr int GridPreset = 3;
constexpr int CustomStyleStart = 100;

QMap<int, TableStyle> factoryLibrary();
QMap<int, TableStyle> library(const QTextDocument& document);
QList<int> order(const QTextDocument& document);
void setOrder(QTextDocument& document, const QList<int>& ids);
int defaultStyleId(const QTextDocument& document);
TableStyle style(const QTextDocument& document, int id);
int save(QTextDocument& document, int id, const TableStyle& style);
QJsonObject snapshot(const QTextDocument& document);
void restore(QTextDocument& document, const QJsonObject& data);
void reset(QTextDocument& document);
bool hasCustomStyles(const QTextDocument& document);

int styleIdOf(const QTextTable& table);
void applyStyle(QTextTable& table, const TableStyle& style, int styleId);
void applyStyle(QTextTable& table, int styleId = -1);
void assignStyle(QTextTable& table, int styleId);
void clearStyle(QTextCursor cursor);

QTextCursor insert(QTextDocument& document, QTextCursor cursor, int rows, int columns, bool headerRow,
                   int styleId = -1);
QTextCursor insertData(QTextDocument& document, QTextCursor cursor, const TableData& data,
                       int styleId = -1, QTextTable** tableOut = nullptr);
TableData content(const QTextTable& table);
QTextCursor cursorAfterTable(QTextDocument& document, QTextTable* table);

}
