#pragma once

#include "paragraph_layout.h"
#include "document_image.h"
#include "inline_format.h"
#include "project_files.h"

#include <QByteArray>
#include <QColor>
#include <QList>
#include <QMap>
#include <QString>
#include <QTextCursor>

#include <functional>
#include <optional>

class QTextBlock;
class QTextBlockFormat;
class QTextCharFormat;
class QTextDocument;

namespace NoteStyles {

enum class Style {
    Body, Title, Subtitle, Heading, Note, Checklist, NoSpacing, Heading2, Heading3, Heading4, Heading5,
    Heading6, Heading7, Heading8, Heading9, Quote, IntenseQuote, ListParagraph,
    TableBody, TableHeader
};

struct Run {
    QString text;
    InlineOverride inlineFormat;
    std::optional<DocumentImage> image;
    bool operator==(const Run&) const = default;
};

struct Paragraph {
    Style style = Style::Body;
    QList<Run> runs;
    bool pageBreak = false;
    QString wordStyleId;
    int styleId = -1;
    bool legacyImage = false;
    bool sectionBreak = false;
    QByteArray sectionSettings;
};

struct StyleSettings {
    static constexpr int AutomaticNextStyle = -1;
    static constexpr int SameNextStyle = -2;
    static constexpr int FirstNextStyle = -3;
    QString name;
    Style base = Style::Body;
    QString chineseFont = QStringLiteral("SimSun");
    QString latinFont = QStringLiteral("Times New Roman");
    QColor color = Qt::black;
    qreal size = 11;
    ParagraphLayout paragraph;
    Qt::Alignment alignment = Qt::AlignJustify;
    bool bold = false;
    bool italic = false;
    bool underline = false;
    int outlineLevel = 0;
    QString sourceWordId;
    int nextStyleId = AutomaticNextStyle;
    bool operator==(const StyleSettings&) const = default;
};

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
int styleIdOf(const QTextBlock& block);
QMap<int, StyleSettings> documentStyles(const QTextDocument& document);
const QMap<int, StyleSettings>& journalStyles();
bool usesJournalStyles(const QMap<int, StyleSettings>& styles);
QList<int> styleOrder(const QMap<int, StyleSettings>& styles);
QList<int> styleOrder(const QTextDocument& document, const QMap<int, StyleSettings>& styles);
QList<int> preferredStyleOrder(const QTextDocument& document);
void setStyleOrder(QTextDocument& document, const QList<int>& ids);
QMap<int, QColor> paragraphHoverColorOverrides(const QTextDocument& document);
void setParagraphHoverColorOverrides(QTextDocument& document, const QMap<int, QColor>& colors);
QColor defaultParagraphHoverColor(int index);
bool hasCustomStyleOrder(const QTextDocument& document);
int defaultStyleId(const QTextDocument& document);
QString styleDisplayName(int id, const StyleSettings& setting, bool journal);
void loadJournal(QTextDocument& document, const QString& text = {});
StyleSettings styleSettings(const QTextDocument& document, int id);
int followingStyleId(int id, const StyleSettings& settings, const QMap<int, StyleSettings>& styles, int firstStyleId);
int styleFromPrecedingText(const QTextBlock& block);
int styleAfterPicture(const QTextBlock& picture);
QTextCharFormat characterFormat(const StyleSettings& settings);
bool isParagraphLayoutValid(const StyleSettings& settings);
void ensureStyle(QTextDocument& document, int id);
bool isStyleFontName(const QString& name);
QString styleLatex(int id, const StyleSettings& settings);
void saveStyle(QTextDocument& document, int id, const StyleSettings& settings);
void clearStyle(QTextCursor cursor, const QString& wordStyleId = {});
QString wordStyle(Style style);
QString builtInWordStyle(Style style);
QString wordStyleOf(const QTextBlock& block);
std::optional<Style> fromWordStyle(QStringView id);
QString wordListNumbering();
QList<Run> runsOf(const QTextBlock& block);
QTextCharFormat baseCharacterFormat(const QTextBlock& block);
InlineFormatState inlineFormatState(const QTextCursor& cursor);
QTextCursor transformInlineOverrides(QTextCursor cursor, const std::function<void(InlineOverride&)>& transform);
QTextCursor clearInlineOverrides(QTextCursor cursor);
void loadParagraphs(QTextDocument& document, const QList<Paragraph>& paragraphs,
                    const QMap<int, StyleSettings>& styles = {}, const QMap<QString, QImage>& images = {});
HeadingStyle headingStyle(const QTextDocument& document);
PageLayout pageLayout();
void updateParagraphTopMargin(const QTextBlock& block, QTextBlockFormat& format);
void updatePictureParagraph(const QTextBlock& block);
QTextCharFormat previewFormat(Style style, const HeadingStyle& heading);
void applyStyle(QTextCursor cursor, Style style, const QString& wordStyleId = {}, int styleId = -1);
void loadPlainText(QTextDocument& document, const QString& text);
bool loadExample(QTextDocument& document);
QString toLatex(const QTextDocument& document, QList<int>* paragraphLines = nullptr);
bool fromLatex(QTextDocument& document, QString source, bool keepHistory = false, QString* upgradedSource = nullptr,
               const ProjectFiles& resources = {});
bool hasImages(const QTextDocument& document);
bool hasTables(const QTextDocument& document);

}
