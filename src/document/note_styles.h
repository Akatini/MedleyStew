#pragma once

#include <QList>
#include <QString>
#include <QTextCursor>

#include <optional>

class QTextBlock;
class QTextCharFormat;
class QTextDocument;

namespace NoteStyles {

enum class Style { Body, Title, Subtitle, Heading, Note, Checklist };

struct HeadingStyle {
    QString font = QStringLiteral("SimHei");
    int size = 14;
};

struct PageLayout {
    qreal width = 595.3;
    qreal height = 841.9;
    qreal margin = 72;
    qreal firstBaseline = 22.5;
};

Style styleOf(const QTextBlock& block);
HeadingStyle headingStyle(const QTextDocument& document);
PageLayout pageLayout();
bool hasPageBreak(const QTextBlock& block);
void setPageBreak(QTextCursor cursor, bool enabled);
QTextCursor insertPageBreak(QTextCursor cursor);
QTextCharFormat previewFormat(Style style, const HeadingStyle& heading);
void applyStyle(QTextCursor cursor, Style style);
void updateHeadingStyle(QTextDocument& document, const HeadingStyle& style);
void loadPlainText(QTextDocument& document, const QString& text);
bool loadExample(QTextDocument& document);
QString toLatex(const QTextDocument& document, QList<int>* paragraphLines = nullptr);
bool fromLatex(QTextDocument& document, QString source, bool keepHistory = false);

}
