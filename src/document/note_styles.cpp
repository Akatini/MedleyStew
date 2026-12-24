#include "note_styles.h"
#include "document_break.h"
#include "image_styles.h"
#include "page_header_footer.h"
#include "style_order.h"
#include "table_edit.h"
#include "table_styles.h"

#include <QColor>
#include <QFile>
#include <QFont>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>
#include <QUrl>

#include <algorithm>
#include <array>
#include <utility>

namespace NoteStyles {
namespace {

constexpr int ParagraphStyle = QTextFormat::UserProperty;
constexpr int Highlight = QTextFormat::UserProperty + 1;
constexpr int HeadingFont = QTextFormat::UserProperty + 2;
constexpr int HeadingSize = QTextFormat::UserProperty + 3;
constexpr int WordStyle = QTextFormat::UserProperty + 4;
constexpr int StyleId = QTextFormat::UserProperty + 5;
constexpr int StyleLibrary = QTextFormat::UserProperty + 6;
constexpr int PictureAlignment = QTextFormat::UserProperty + 9;
constexpr int StyleOrderProperty = QTextFormat::UserProperty + 10;
constexpr int ParagraphHoverColorsProperty = QTextFormat::UserProperty + 11;
constexpr int CustomStyleStart = 100;
const auto StyleMarker = QStringLiteral("% MedleyStew styles ");
const auto StyleOrderMarker = QStringLiteral("% MedleyStew paragraph style order ");
const auto ParagraphHoverColorsMarker = QStringLiteral("% MedleyStew paragraph hover colors ");
const auto TableStylesMarker = QStringLiteral("% MedleyStew table styles ");
const auto PageSetupMarker = QStringLiteral("% MedleyStew page setup ");
const auto SectionBreakMarker = QStringLiteral("% MedleyStew section break ");
const auto FooterLatexBegin = QStringLiteral("% MedleyStew footer begin");
const auto FooterLatexEnd = QStringLiteral("% MedleyStew footer end");
const auto LegacyHighlightColor = QStringLiteral("#245678");

InlineOverride inlineOverrideOfFormat(const QTextCharFormat& format)
{
    auto overrides = InlineFormat::read(format);
    if (format.hasProperty(Highlight) && format.boolProperty(Highlight) && !overrides.color.isValid()) {
        overrides.color = QColor(LegacyHighlightColor);
    }
    return overrides;
}

QString htmlColor(const QColor& color)
{
    return color.name(QColor::HexRgb).mid(1).toUpper();
}

const QString& inlineDefinitions()
{
    static const auto definitions = QStringLiteral(
        "\\usepackage{xeCJKfntef}\n"
        "\\providecommand\\MedleyNoUnderline[1]{{#1}}\n"
        "\\providecommand\\MedleyNoStrike[1]{{#1}}\n"
        "\\providecommand\\MedleyNormalVertical[1]{{#1}}\n");
    return definitions;
}

const QString& tableDefinitions()
{
    static const auto definitions = QStringLiteral(
        "\\providecommand\\MedleyCell[2]{#2}\n"
        "\\DeclareMathSizes{10}{10}{10}{10}\n"
        "\\newenvironment{MedleyTable}[6]{\\par\\noindent\\begingroup\\fontsize{10pt}{13pt}\\selectfont\\setlength{\\tabcolsep}{0pt}\\begin{tabular}{#6}}{\\end{tabular}\\endgroup\\par}\n");
    return definitions;
}

bool documentHasTables(const QTextDocument& document)
{
    for (auto* frame : document.rootFrame()->childFrames()) {
        if (qobject_cast<QTextTable*>(frame)) return true;
    }
    return false;
}

bool needsInlineDefinitions(const QTextDocument& document)
{
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto format = it.fragment().charFormat();
            if (format.isImageFormat()) continue;
            const auto overrides = InlineFormat::read(format);
            if (overrides.underline.has_value() || overrides.strike.has_value()
                || overrides.vertical == InlineOverride::Vertical::Normal) {
                return true;
            }
        }
    }
    return false;
}

struct Definition {
    Style style;
    const char* id;
    const char* cjkFont;
    int size;
    int lineHeight;
    int spaceBefore;
    int spaceAfter;
    Qt::Alignment alignment;
    const char* color;
};

const std::array definitions{
    Definition{Style::Body, "body", "SimSun", 11, 17, 0, 5, Qt::AlignJustify, "#000000"},
    Definition{Style::Title, "title", "SimHei", 21, 28, 0, 8, Qt::AlignHCenter, "#000000"},
    Definition{Style::Subtitle, "subtitle", "SimSun", 10, 16, 0, 9, Qt::AlignHCenter, "#526476"},
    Definition{Style::Heading, "heading.level1", "SimHei", 14, 21, 11, 3, Qt::AlignLeft, "#245678"},
    Definition{Style::Note, "note", "SimSun", 10, 16, 10, 0, Qt::AlignRight, "#526476"},
    Definition{Style::Checklist, "list.numbered", "SimSun", 11, 17, 0, 2, Qt::AlignLeft, "#000000"},
    Definition{Style::NoSpacing, "body.noSpacing", "SimSun", 11, 15, 0, 0, Qt::AlignLeft, "#000000"},
    Definition{Style::Heading2, "heading.level2", "SimHei", 13, 18, 8, 3, Qt::AlignLeft, "#245678"},
    Definition{Style::Heading3, "heading.level3", "SimHei", 12, 17, 7, 3, Qt::AlignLeft, "#245678"},
    Definition{Style::Heading4, "heading.level4", "SimHei", 11, 16, 6, 2, Qt::AlignLeft, "#245678"},
    Definition{Style::Heading5, "heading.level5", "SimHei", 11, 16, 6, 2, Qt::AlignLeft, "#245678"},
    Definition{Style::Heading6, "heading.level6", "SimHei", 11, 16, 6, 2, Qt::AlignLeft, "#245678"},
    Definition{Style::Heading7, "heading.level7", "SimHei", 11, 16, 5, 2, Qt::AlignLeft, "#526476"},
    Definition{Style::Heading8, "heading.level8", "SimHei", 11, 16, 5, 2, Qt::AlignLeft, "#526476"},
    Definition{Style::Heading9, "heading.level9", "SimHei", 11, 16, 5, 2, Qt::AlignLeft, "#526476"},
    Definition{Style::Quote, "quote", "SimSun", 11, 17, 8, 6, Qt::AlignLeft, "#526476"},
    Definition{Style::IntenseQuote, "quote.intense", "SimSun", 11, 17, 9, 8, Qt::AlignLeft, "#245678"},
    Definition{Style::ListParagraph, "list.paragraph", "SimSun", 11, 17, 0, 5, Qt::AlignLeft, "#000000"},
    Definition{Style::TableBody, "table.body", "SimSun", 10, 14, 0, 0, Qt::AlignLeft, "#000000"},
    Definition{Style::TableHeader, "table.header", "SimHei", 10, 14, 0, 0, Qt::AlignHCenter, "#000000"},
};

struct Escape {
    QChar character;
    QLatin1StringView command;
};

const std::array escapes{
    Escape{u'\\', QLatin1StringView("\\textbackslash{}")},
    Escape{u'{', QLatin1StringView("\\{")}, Escape{u'}', QLatin1StringView("\\}")},
    Escape{u'%', QLatin1StringView("\\%")}, Escape{u'$', QLatin1StringView("\\$")},
    Escape{u'&', QLatin1StringView("\\&")}, Escape{u'#', QLatin1StringView("\\#")},
    Escape{u'_', QLatin1StringView("\\_")}, Escape{u'~', QLatin1StringView("\\textasciitilde{}")},
    Escape{u'^', QLatin1StringView("\\textasciicircum{}")},
    Escape{QChar::LineSeparator, QLatin1StringView("\\newline{}")},
};

const Definition& definition(Style style)
{
    return definitions.at(static_cast<std::size_t>(style));
}

QByteArray encodeStyles(const QMap<int, StyleSettings>& styles)
{
    QJsonArray entries;
    for (auto it = styles.cbegin(); it != styles.cend(); ++it) {
        const auto& s = it.value();
        const auto& p = s.paragraph;
        QJsonArray entry{it.key(), s.name, int(s.base), s.chineseFont, s.latinFont, s.color.name(),
            s.size, p.line.value, p.indent.value, p.before.value, p.after.value, int(s.alignment), s.bold, s.italic, s.underline};
        const bool hasNext = s.nextStyleId != StyleSettings::AutomaticNextStyle;
        if (!p.usesLegacyFormat() || s.outlineLevel != 0 || !s.sourceWordId.isEmpty() || hasNext) {
            QJsonArray options{int(p.line.rule), int(p.indentKind), int(p.indent.unit), int(p.before.unit),
                int(p.after.unit), p.left.value, int(p.left.unit), p.right.value, int(p.right.unit)};
            if (s.outlineLevel != 0 || !s.sourceWordId.isEmpty() || hasNext) {
                options.append(s.outlineLevel);
            }
            if (!s.sourceWordId.isEmpty() || hasNext) {
                options.append(s.sourceWordId);
            }
            if (hasNext) {
                options.append(s.nextStyleId);
            }
            entry.append(options);
        }
        entries.append(entry);
    }
    return QJsonDocument(entries).toJson(QJsonDocument::Compact);
}

std::optional<QMap<int, StyleSettings>> decodeStyles(const QByteArray& bytes)
{
    if (bytes.isEmpty()) {
        return QMap<int, StyleSettings>{};
    }
    const auto json = QJsonDocument::fromJson(bytes);
    if (!json.isArray() || json.array().size() > 256) {
        return {};
    }
    QMap<int, StyleSettings> result;
    for (const auto value : json.array()) {
        const auto a = value.toArray();
        const auto units = a.size() == 16 ? a[15].toArray() : QJsonArray{};
        if (a.size() != 15 && (units.size() < 9 || units.size() > 12)) {
            return {};
        }
        const int id = a[0].toInt(-1);
        const int base = a[2].toInt(-1);
        ParagraphLayout p;
        p.line.value = a[7].toDouble(-1);
        p.indent.value = a[8].toDouble(-1);
        p.indentKind = p.indent.value == 0 ? IndentKind::None : IndentKind::FirstLine;
        p.before.value = a[9].toDouble(-1);
        p.after.value = a[10].toDouble(-1);
        if (a.size() == 16) {
            p.line.rule = LineRule(units[0].toInt(-1));
            p.indentKind = IndentKind(units[1].toInt(-1));
            p.indent.unit = LengthUnit(units[2].toInt(-1));
            p.before.unit = LengthUnit(units[3].toInt(-1));
            p.after.unit = LengthUnit(units[4].toInt(-1));
            p.left = {units[5].toDouble(-1), LengthUnit(units[6].toInt(-1))};
            p.right = {units[7].toDouble(-1), LengthUnit(units[8].toInt(-1))};
        }
        const StyleSettings s{a[1].toString(), static_cast<Style>(base), a[3].toString(), a[4].toString(),
            QColor(a[5].toString()), a[6].toDouble(), p, Qt::Alignment(a[11].toInt()),
            a[12].toBool(), a[13].toBool(), a[14].toBool(), units.size() >= 10 ? units[9].toInt(-1) : 0,
            units.size() >= 11 ? units[10].toString() : QString{},
            units.size() == 12 ? units[11].toInt(StyleSettings::AutomaticNextStyle) : StyleSettings::AutomaticNextStyle};
        const bool fonts = isStyleFontName(s.chineseFont) && isStyleFontName(s.latinFont);
        const bool alignment = s.alignment == Qt::AlignLeft || s.alignment == Qt::AlignRight
            || s.alignment == Qt::AlignHCenter || s.alignment == Qt::AlignJustify;
        if (base < 0 || base >= int(definitions.size()) || id < 0 || id > CustomStyleStart + 255
            || (id < CustomStyleStart && id != base && id != int(Style::Body)) || result.contains(id)
            || s.name.trimmed().isEmpty() || s.name.size() > 253 || !fonts || !alignment || !s.color.isValid()
            || s.size < 4 || s.size > 96 || s.outlineLevel < 0 || s.outlineLevel > 9 || s.sourceWordId.size() > 253
            || !isParagraphLayoutValid(s)) {
            return {};
        }
        result.insert(id, s);
    }
    return result;
}

void setStyleLibrary(QTextDocument& document, const QMap<int, StyleSettings>& styles)
{
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    if (styles.isEmpty()) {
        format.clearProperty(StyleLibrary);
    } else {
        format.setProperty(StyleLibrary, encodeStyles(styles));
    }
    root->setFrameFormat(format);
}

QByteArray encodeParagraphHoverColors(const QMap<int, QColor>& colors)
{
    QJsonArray entries;
    for (auto it = colors.cbegin(); it != colors.cend(); ++it) {
        if (it.key() >= 0 && it.key() <= CustomStyleStart + 255 && it.value().isValid()) {
            entries.append(QJsonArray{it.key(), it.value().name(QColor::HexRgb)});
        }
    }
    return QJsonDocument(entries).toJson(QJsonDocument::Compact);
}

std::optional<QMap<int, QColor>> decodeParagraphHoverColors(const QJsonArray& entries)
{
    if (entries.size() > 256) return {};
    QMap<int, QColor> colors;
    for (const auto& entry : entries) {
        const auto pair = entry.toArray();
        const int id = pair.size() == 2 ? pair.at(0).toInt(-1) : -1;
        const QColor color(pair.size() == 2 ? pair.at(1).toString() : QString{});
        if (id < 0 || id > CustomStyleStart + 255 || !color.isValid() || colors.contains(id)) return {};
        colors.insert(id, color);
    }
    return colors;
}

void storeParagraphHoverColors(QTextDocument& document, const QMap<int, QColor>& colors)
{
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    const auto current = format.property(ParagraphHoverColorsProperty).toByteArray();
    if (colors.isEmpty()) {
        if (current.isEmpty()) return;
        format.clearProperty(ParagraphHoverColorsProperty);
    } else {
        const auto encoded = encodeParagraphHoverColors(colors);
        if (encoded == current) return;
        format.setProperty(ParagraphHoverColorsProperty, encoded);
    }
    root->setFrameFormat(format);
}

QString styleLatex(int id, const StyleSettings& settings, bool deferImportedFonts);

QString stylesPreamble(const QMap<int, StyleSettings>& styles, bool deferImportedFonts = true)
{
    QString generated;
    if (std::any_of(styles.cbegin(), styles.cend(), [](const StyleSettings& s) { return s.underline; })) {
        generated += QStringLiteral("\\usepackage{xeCJKfntef}\n");
    }
    generated += QStringLiteral("\\newcommand\\MedleyStyled[2]{\\csname MedleyFormat#1\\endcsname{#2}}\n");
    for (auto it = styles.cbegin(); it != styles.cend(); ++it) {
        generated += styleLatex(it.key(), it.value(), deferImportedFonts);
    }
    return generated;
}

QString resourceText(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

const QJsonObject& profile()
{
    static const auto data = QJsonDocument::fromJson(resourceText(QStringLiteral(":/styles/archive.json")).toUtf8()).object();
    return data;
}

QString styleMapping(Style style, QLatin1StringView format)
{
    return profile().value(QLatin1StringView("styles")).toObject()
        .value(QLatin1StringView(definition(style).id)).toObject().value(format).toString();
}

QString listBoundary(QLatin1StringView command)
{
    return command + u'{' + profile().value(QLatin1StringView("latexList")).toString() + u'}';
}

const QString& builtInLatexStyles()
{
    static const auto text = [] {
        QString result;
        for (const auto& spec : definitions) {
            if (spec.style <= Style::Checklist) {
                const auto alias = styleMapping(spec.style, QLatin1StringView("builtInLatex"));
                if (!alias.isEmpty()) {
                    result += QStringLiteral("\\let%1%2\n").arg(alias, styleMapping(spec.style, QLatin1StringView("latex")));
                }
                continue;
            }
            const auto command = styleMapping(spec.style, QLatin1StringView("latex"));
            const QString options = (spec.style == Style::ListParagraph ? QStringLiteral("\\leftskip=18bp") : QString{})
                + (QLatin1StringView(spec.cjkFont) == QLatin1StringView("SimHei") ? QStringLiteral("\\SampleHei") : QString{})
                + QStringLiteral("\\raggedright\\color[HTML]{%1}").arg(QString::fromLatin1(spec.color + 1).toUpper());
            result += QStringLiteral("\\NewDocumentCommand%1{+m}{\\SampleBlock{%2bp}{%3bp}{%4bp}{%5}{\\strut #1}}\n")
                .arg(command).arg(spec.lineHeight + spec.spaceBefore + spec.spaceAfter)
                .arg(spec.lineHeight).arg(spec.size).arg(options);
        }
        return result;
    }();
    return text;
}

const QString& latexPreamble()
{
    static const QString value = [] {
        QString templateSource = resourceText(QStringLiteral(":/sample-style.sty"));
        // Include the package body so every saved note compiles as a single file.
        for (int line = 0; line < 2; ++line) {
            templateSource.remove(0, templateSource.indexOf(u'\n') + 1);
        }
        return QStringLiteral("\\documentclass{article}\n") + templateSource.trimmed() + u'\n';
    }();
    return value;
}

QTextCharFormat regularFormat(Style style, const HeadingStyle& heading)
{
    const auto& spec = definition(style);
    QTextCharFormat format;
    format.setFontFamilies({QStringLiteral("Times New Roman"),
                            style == Style::Heading ? heading.font : QString::fromLatin1(spec.cjkFont)});
    format.setFontPointSize(style == Style::Heading ? heading.size : spec.size);
    format.setFontHintingPreference(QFont::PreferNoHinting);
    if (style == Style::Body) {
        // Account for Qt's whole-pixel font size and the shrinkable glue in the TeX body style.
        const qreal bodyPixels = spec.size * 4.0 / 3.0;
        format.setFontLetterSpacingType(QFont::PercentageSpacing);
        format.setFontLetterSpacing(100.0 * (bodyPixels - 0.1) / qRound(bodyPixels));
    }
    if (style == Style::TableHeader) {
        format.setFontWeight(QFont::Bold);
    }
    format.setForeground(QColor(QString::fromLatin1(spec.color)));
    return format;
}

qreal paragraphLineHeight(Style style, const QTextCharFormat& text)
{
    const qreal headingHeight = style == Style::Heading ? text.fontPointSize() + 4.0 : 0.0;
    return qMax(qreal(definition(style).lineHeight), headingHeight) * 4.0 / 3.0;
}

struct ParagraphMetrics {
    qreal baseline;
    qreal left;
    qreal right;
    qreal firstLine;
    qreal before;
    qreal after;
};

ParagraphMetrics paragraphMetrics(const StyleSettings& settings)
{
    const auto& p = settings.paragraph;
    qreal baseline = p.line.value;
    if (p.line.rule != LineRule::Exact) {
        constexpr int designSize = 1000;
        auto font = characterFormat(settings).font();
        font.setPixelSize(designSize);
        font.setFamilies({settings.latinFont});
        const QFontMetricsF latin(font);
        font.setFamilies({settings.chineseFont});
        const QFontMetricsF chinese(font);
        const qreal single = std::max(latin.lineSpacing(), chinese.lineSpacing()) * settings.size / designSize;
        baseline = p.line.baseline(single);
    }
    const auto horizontal = [&](ParagraphLength length) { return length.points(0, settings.size); };
    const qreal indent = p.indentKind == IndentKind::None ? 0.0 : horizontal(p.indent);
    const bool hanging = p.indentKind == IndentKind::Hanging;
    const qreal listMargin = settings.base == Style::ListParagraph ? 18 : 0;
    return {baseline, horizontal(p.left) + listMargin + (hanging ? indent : 0), horizontal(p.right),
        hanging ? -indent : indent, p.before.points(baseline, settings.size), p.after.points(baseline, settings.size)};
}

void setParagraphTopMargin(QTextBlockFormat& format, qreal before, qreal leading, const QTextCharFormat& text)
{
    const bool beginsPaper = format.pageBreakPolicy().testFlag(QTextFormat::PageBreak_AlwaysBefore);
    if (beginsPaper) {
        const QFontMetricsF metrics(text.font());
        const qreal baseline = qMax(leading, metrics.height()) - metrics.descent();
        format.setTopMargin(qMax(0.0, pageLayout().firstBaseline * 4.0 / 3.0 - baseline));
    } else {
        format.setTopMargin(before * 4.0 / 3.0);
    }
}

struct TableSpan {
    int row;
    int column;
    int rowSpan;
    int columnSpan;
};

QList<TableSpan> tableSpans(QTextTable* table)
{
    QList<TableSpan> spans;
    if (!table) return spans;
    for (int row = 0; row < table->rows(); ++row) {
        for (int column = 0; column < table->columns(); ++column) {
            const auto cell = table->cellAt(row, column);
            if (!cell.isValid() || cell.row() != row || cell.column() != column) continue;
            if (cell.rowSpan() > 1 || cell.columnSpan() > 1) {
                spans.append({row, column, cell.rowSpan(), cell.columnSpan()});
            }
        }
    }
    return spans;
}

void copyTableCellProperties(QTextTableCellFormat& target, const QTextTableCellFormat& source)
{
    target.setTopPadding(source.topPadding());
    target.setBottomPadding(source.bottomPadding());
    target.setLeftPadding(source.leftPadding());
    target.setRightPadding(source.rightPadding());
    target.setTopBorder(source.topBorder());
    target.setTopBorderStyle(source.topBorderStyle());
    target.setTopBorderBrush(source.topBorderBrush());
    target.setBottomBorder(source.bottomBorder());
    target.setBottomBorderStyle(source.bottomBorderStyle());
    target.setBottomBorderBrush(source.bottomBorderBrush());
    target.setLeftBorder(source.leftBorder());
    target.setLeftBorderStyle(source.leftBorderStyle());
    target.setLeftBorderBrush(source.leftBorderBrush());
    target.setRightBorder(source.rightBorder());
    target.setRightBorderStyle(source.rightBorderStyle());
    target.setRightBorderBrush(source.rightBorderBrush());
    if (source.hasProperty(QTextFormat::BackgroundBrush)) {
        target.setProperty(QTextFormat::BackgroundBrush, source.property(QTextFormat::BackgroundBrush));
    } else {
        target.clearProperty(QTextFormat::BackgroundBrush);
    }
}

void restoreTableSpans(QTextTable* table, const QList<TableSpan>& spans)
{
    if (!table) return;
    for (const auto& span : spans) {
        const auto cell = table->cellAt(span.row, span.column);
        if (!cell.isValid() || cell.row() != span.row || cell.column() != span.column) continue;
        if (cell.rowSpan() != span.rowSpan || cell.columnSpan() != span.columnSpan) {
            table->mergeCells(span.row, span.column, span.rowSpan, span.columnSpan);
        }
    }
}

void setStyle(QTextBlock block, Style style, const HeadingStyle& heading,
              int id = -1, const StyleSettings* settings = nullptr)
{
    QTextTable* table = nullptr;
    if (block.document()) {
        for (auto* frame : block.document()->rootFrame()->childFrames()) {
            auto* candidate = qobject_cast<QTextTable*>(frame);
            if (candidate && block.position() >= candidate->firstPosition()
                && block.position() <= candidate->lastPosition()) {
                table = candidate;
                break;
            }
        }
    }
    const auto spans = tableSpans(table);
    QTextTableCellFormat savedCellFormat;
    bool hasTableCellFormat = false;
    if (table) {
        const auto tableCell = table->cellAt(block.position());
        if (tableCell.isValid()) {
            savedCellFormat = tableCell.format().toTableCellFormat();
            hasTableCellFormat = true;
        }
    }
    struct RunFormat { int position; int length; InlineOverride overrides; };
    struct ImageFormat { int position; int length; QTextImageFormat format; };
    QList<RunFormat> runs;
    QList<ImageFormat> images;
    bool hasInlineImage = false;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const auto fragment = it.fragment();
        const auto f = fragment.charFormat();
        if (f.isImageFormat()) {
            images.append({fragment.position(), fragment.length(), f.toImageFormat()});
            const auto image = DocumentImage::fromFormat(f);
            hasInlineImage |= !image || !image->wrapped;
            continue;
        }
        runs.append({fragment.position(), fragment.length(), inlineOverrideOfFormat(f)});
    }
    QTextCursor cursor(block);
    auto* list = cursor.currentList();
    if (style != Style::Checklist && list) {
        list->remove(block);
    } else if (style == Style::Checklist && !list) {
        auto* previousList = block.previous().textList();
        if (previousList) {
            previousList->add(block);
        } else {
            QTextListFormat listFormat;
            listFormat.setStyle(QTextListFormat::ListDecimal);
            listFormat.setIndent(1);
            cursor.createList(listFormat);
        }
    }

    const auto& spec = definition(style);
    auto charFormat = settings ? characterFormat(*settings) : regularFormat(style, heading);
    InlineFormat::clearProperties(charFormat);
    QTextBlockFormat format = block.blockFormat();
    format.clearProperty(DocumentImage::LegacyLayout);
    format.clearProperty(TableEdit::LayoutSpacerProperty);
    format.setProperty(ParagraphStyle, static_cast<int>(style));
    format.setProperty(StyleId, id < 0 ? int(style) : id);
    format.setAlignment(settings ? settings->alignment : spec.alignment);
    format.clearProperty(PictureAlignment);
    const auto standalone = DocumentImage::standalone(block);
    if (standalone && standalone->independent) {
        format.setAlignment(standalone->alignment);
    } else if (const auto alignment = DocumentImage::paragraphAlignment(block)) {
        format.setAlignment(alignment);
        format.setProperty(PictureAlignment, true);
    }
    format.setHeadingLevel(settings ? settings->outlineLevel : 0);
    const auto metrics = settings ? paragraphMetrics(*settings)
        : ParagraphMetrics{paragraphLineHeight(style, charFormat) * 0.75, style == Style::ListParagraph ? 18.0 : 0.0,
            0, style == Style::Body ? 22.0 : 0.0, qreal(spec.spaceBefore), qreal(spec.spaceAfter)};
    const bool exact = !hasInlineImage && settings && settings->paragraph.line.rule == LineRule::Exact;
    const qreal leading = metrics.baseline * 4.0 / 3.0;
    setParagraphTopMargin(format, metrics.before, leading, charFormat);
    format.setBottomMargin(metrics.after * 4.0 / 3.0);
    if (standalone && standalone->independent && standalone->spacing > 0) {
        const auto gap = standalone->spacing * 4.0 / 3.0;
        format.setTopMargin(format.topMargin() + gap);
        format.setBottomMargin(format.bottomMargin() + gap);
    }
    format.setTextIndent(standalone && standalone->independent ? 0 : metrics.firstLine * 4.0 / 3.0);
    format.setLeftMargin(metrics.left * 4.0 / 3.0);
    format.setRightMargin(metrics.right * 4.0 / 3.0);
    format.setLineHeight(leading, exact ? QTextBlockFormat::FixedHeight : QTextBlockFormat::MinimumHeight);
    cursor.setBlockFormat(format);
    cursor.setBlockCharFormat(charFormat);

    for (const auto& [position, length, current] : images) {
        const auto image = DocumentImage::fromFormat(current);
        if (!image) {
            continue;
        }
        const auto preview = image->preview(*cursor.document());
        if (!preview.isNull()) {
            auto sized = image->format(preview, format, cursor.document());
            ImageStyles::carryBinding(current, sized);
            if (sized != current) {
                cursor.setPosition(position);
                cursor.setPosition(position + length, QTextCursor::KeepAnchor);
                DocumentImage::replace(cursor, sized);
            }
        }
    }

    for (const auto& run : runs) {
        const auto runFormat = InlineFormat::apply(charFormat, run.overrides);
        cursor.setPosition(run.position);
        cursor.setPosition(run.position + run.length, QTextCursor::KeepAnchor);
        cursor.setCharFormat(runFormat);
    }
    if (hasTableCellFormat) {
        auto tableCell = table->cellAt(block.position());
        if (tableCell.isValid()) {
            auto current = tableCell.format().toTableCellFormat();
            copyTableCellProperties(current, savedCellFormat);
            tableCell.setFormat(current);
        }
    }
    restoreTableSpans(table, spans);
}

void setHeadingOptions(QTextDocument& document, const HeadingStyle& style)
{
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    format.setProperty(HeadingFont, style.font);
    format.setProperty(HeadingSize, style.size);
    root->setFrameFormat(format);
}

struct BodyItem {
    std::optional<Paragraph> paragraph;
    std::optional<TableData> table;
};

void populateItems(QTextDocument& document, const QList<BodyItem>& items, const HeadingStyle& heading,
                   bool keepHistory = false, const QMap<int, StyleSettings>& styles = {},
                   const QMap<QString, QImage>& images = {}, const QList<int>& order = {},
                   const QMap<int, QColor>& hoverColors = {}, const QJsonObject& tableStyles = {},
                   const std::optional<PageHeaderFooter::Section>& rootSection = std::nullopt)
{
    if (!keepHistory) {
        document.clear();
    }
    QTextCursor cursor(&document);
    cursor.beginEditBlock();
    cursor.select(QTextCursor::Document);
    cursor.removeSelectedText();
    cursor.movePosition(QTextCursor::Start);
    cursor.setBlockFormat(QTextBlockFormat{});
    setHeadingOptions(document, heading);
    setStyleLibrary(document, styles);
    setStyleOrder(document, order);
    storeParagraphHoverColors(document, hoverColors);
    TableStyles::reset(document);
    if (!tableStyles.isEmpty()) {
        TableStyles::restore(document, tableStyles);
    }
    PageHeaderFooter::setInitialSection(document, rootSection.value_or(PageHeaderFooter::defaultSection()));
    bool freshBlock = true;
    bool wroteAny = false;
    for (const auto& item : items) {
        if (item.table) {
            if (freshBlock) {
                cursor.movePosition(QTextCursor::StartOfBlock);
            } else {
                cursor.movePosition(QTextCursor::EndOfBlock);
            }
            QTextTable* table = nullptr;
            TableStyles::insertData(document, cursor, *item.table, item.table->styleId, &table);
            if (table) {
                cursor = TableStyles::cursorAfterTable(document, table);
                freshBlock = true;
                wroteAny = true;
            }
            continue;
        }
        if (!item.paragraph) continue;
        const auto& paragraph = *item.paragraph;
        if (!freshBlock) {
            cursor.movePosition(QTextCursor::End);
            cursor.insertBlock(QTextBlockFormat{}, QTextCharFormat{});
        }
        cursor.movePosition(QTextCursor::StartOfBlock);
        auto baseFormat = regularFormat(paragraph.style, heading);
        for (const auto& run : paragraph.runs) {
            if (run.image) {
                run.image->insert(cursor, images.value(run.image->path));
                continue;
            }
            const auto format = InlineFormat::apply(baseFormat, run.inlineFormat);
            auto text = run.text;
            text.remove(QChar::ObjectReplacementCharacter);
            cursor.insertText(text, format);
        }
        const int id = paragraph.styleId < 0 ? int(paragraph.style) : paragraph.styleId;
        const auto settings = styles.constFind(id);
        if (paragraph.legacyImage && !paragraph.runs.isEmpty() && paragraph.runs.first().image) {
            paragraph.runs.first().image->alignBlock(cursor);
        } else {
            setStyle(cursor.block(), paragraph.style, heading, id,
                settings == styles.cend() ? nullptr : &settings.value());
        }
        if (!paragraph.wordStyleId.isEmpty()) {
            auto format = cursor.blockFormat();
            format.setProperty(WordStyle, paragraph.wordStyleId);
            cursor.setBlockFormat(format);
        }
        if (paragraph.pageBreak) {
            PageBreak::instance().setBefore(cursor, true);
        }
        if (paragraph.sectionBreak) {
            auto format = cursor.blockFormat();
            format.setProperty(PageHeaderFooter::SectionBreakProperty, true);
            format.setProperty(PageHeaderFooter::SectionSettingsProperty,
                paragraph.sectionSettings.isEmpty()
                    ? PageHeaderFooter::encodeSection(PageHeaderFooter::newSectionAfter(PageHeaderFooter::defaultSection()))
                    : paragraph.sectionSettings);
            auto policy = format.pageBreakPolicy();
            policy.setFlag(QTextFormat::PageBreak_AlwaysBefore, true);
            format.setPageBreakPolicy(policy);
            updateParagraphTopMargin(cursor.block(), format);
            cursor.setBlockFormat(format);
        }
        freshBlock = false;
        wroteAny = true;
    }
    if (!wroteAny) {
        const int id = defaultStyleId(document);
        const auto style = styles.constFind(id);
        setStyle(cursor.block(), style == styles.cend() ? Style(id) : style->base, heading, id,
            style == styles.cend() ? nullptr : &style.value());
    }
    cursor.endEditBlock();
    TableEdit::hideLayoutSpacers(document);
    if (!keepHistory) {
        document.clearUndoRedoStacks();
    }
}

void populate(QTextDocument& document, const QList<Paragraph>& paragraphs, const HeadingStyle& heading,
              bool keepHistory = false, const QMap<int, StyleSettings>& styles = {},
              const QMap<QString, QImage>& images = {}, const QList<int>& order = {},
              const QMap<int, QColor>& hoverColors = {})
{
    QList<BodyItem> items;
    items.reserve(paragraphs.size());
    for (const auto& paragraph : paragraphs) {
        items.append(BodyItem{paragraph, std::nullopt});
    }
    populateItems(document, items, heading, keepHistory, styles, images, order, hoverColors, {});
}

QString escapedText(const QString& text)
{
    QString result;
    for (auto character : text) {
        const auto it = std::find_if(escapes.begin(), escapes.end(), [character](const Escape& escape) {
            return character == escape.character;
        });
        if (it == escapes.end()) {
            result += character;
        } else {
            result += it->command;
        }
    }
    return result;
}

QString runLatex(const Run& run)
{
    QString text = escapedText(run.text);
    const auto& overrides = run.inlineFormat;
    if (overrides.background.isValid()) {
        text = QStringLiteral("\\colorbox[HTML]{%1}{%2}").arg(htmlColor(overrides.background), text);
    }
    if (overrides.color.isValid()) {
        if (overrides.color.rgb() == QColor(LegacyHighlightColor).rgb()) {
            text = QStringLiteral("\\ArchiveHighlight{") + text + u'}';
        } else {
            text = QStringLiteral("\\textcolor[HTML]{%1}{%2}").arg(htmlColor(overrides.color), text);
        }
    }
    if (overrides.vertical == InlineOverride::Vertical::Superscript) {
        text = QStringLiteral("\\textsuperscript{") + text + u'}';
    } else if (overrides.vertical == InlineOverride::Vertical::Subscript) {
        text = QStringLiteral("\\textsubscript{") + text + u'}';
    } else if (overrides.vertical == InlineOverride::Vertical::Normal) {
        text = QStringLiteral("\\MedleyNormalVertical{") + text + u'}';
    }
    if (overrides.strike) {
        text = (*overrides.strike ? QStringLiteral("\\CJKsout{") : QStringLiteral("\\MedleyNoStrike{")) + text + u'}';
    }
    if (overrides.underline) {
        text = (*overrides.underline ? QStringLiteral("\\CJKunderline{") : QStringLiteral("\\MedleyNoUnderline{")) + text + u'}';
    }
    if (overrides.italic) {
        text = (*overrides.italic ? QStringLiteral("\\textit{") : QStringLiteral("\\textup{")) + text + u'}';
    }
    if (overrides.bold) {
        text = (*overrides.bold ? QStringLiteral("\\textbf{") : QStringLiteral("\\textmd{")) + text + u'}';
    }
    return text;
}

QString runsContent(const QList<Run>& runs)
{
    QString result;
    for (const auto& run : runs) {
        if (run.image) {
            if (!run.image->wrapped) result += run.image->latex(false);
            continue;
        }
        result += runLatex(run);
    }
    return result;
}

QString blockContent(const QTextBlock& block)
{
    return runsContent(runsOf(block));
}

QString tableLatex(const QTextTable& table)
{
    auto* document = table.document();
    if (!document) return {};
    const TableData data = TableStyles::content(table);
    if (data.rows <= 0 || data.columns <= 0) return {};
    const int styleId = data.styleId > 0 ? data.styleId : 0;
    const auto style = TableStyles::style(*document,
        styleId > 0 ? styleId : TableStyles::defaultStyleId(*document));
    QList<qreal> weights = data.columnWidths;
    if (weights.size() != data.columns) weights = QList<qreal>(data.columns, 1.0);
    qreal total = 0;
    for (qreal& weight : weights) {
        if (!(weight > 0)) weight = 0.01;
        total += weight;
    }
    QStringList widthStrings;
    QStringList columnSpecs;
    for (int column = 0; column < data.columns; ++column) {
        const qreal fraction = weights.at(column) / total;
        widthStrings.append(QString::number(fraction, 'f', 4));
        columnSpecs.append(QStringLiteral("p{%1\\textwidth}").arg(QString::number(fraction, 'f', 4)));
    }
    QString columnSpec = style.innerVertical > 0
        ? QStringLiteral("|") + columnSpecs.join(QStringLiteral("|")) + QStringLiteral("|")
        : columnSpecs.join(QString{});
    QMap<QPair<int, int>, const TableCellData*> topLeft;
    QStringList spanStrings;
    QStringList alignStrings;
    for (const auto& cell : data.cells) {
        topLeft.insert({cell.row, cell.column}, &cell);
        if (cell.rowSpan > 1 || cell.columnSpan > 1) {
            spanStrings.append(QStringLiteral("%1,%2,%3,%4")
                .arg(cell.row).arg(cell.column).arg(cell.rowSpan).arg(cell.columnSpan));
        }
    }
    for (int column = 0; column < data.columnAlignments.size(); ++column) {
        if (data.columnAlignments.at(column) != 0) {
            alignStrings.append(QStringLiteral("%1,%2")
                .arg(column).arg(data.columnAlignments.at(column)));
        }
    }
    const int headerParagraph = style.headerParagraphStyleId >= 0
        ? style.headerParagraphStyleId : int(Style::TableHeader);
    const int bodyParagraph = style.bodyParagraphStyleId >= 0
        ? style.bodyParagraphStyleId : int(Style::TableBody);
    QString result = QStringLiteral("\\begin{MedleyTable}{%1}{%2}{%3}{%4}{%5}{%6}\n")
        .arg(styleId)
        .arg(widthStrings.join(u','))
        .arg(data.headerRows)
        .arg(spanStrings.isEmpty() ? QStringLiteral("-") : spanStrings.join(u';'))
        .arg(alignStrings.isEmpty() ? QStringLiteral("-") : alignStrings.join(u';'))
        .arg(columnSpec);
    if (style.outerBorder > 0) {
        result += QStringLiteral("\\hline\n");
    }
    for (int row = 0; row < data.rows; ++row) {
        QStringList cells;
        for (int column = 0; column < data.columns; ++column) {
            const int defaultStyle = row < data.headerRows ? headerParagraph : bodyParagraph;
            QString cellText;
            const auto found = topLeft.constFind({row, column});
            if (found != topLeft.cend()) {
                for (const auto& paragraph : found.value()->paragraphs) {
                    QList<Run> runs;
                    for (const auto& run : paragraph.runs) {
                        runs.append(Run{run.text, run.inlineFormat, std::nullopt});
                    }
                    const int paragraphStyle = paragraph.paragraphStyleId >= 0
                        ? paragraph.paragraphStyleId : defaultStyle;
                    cellText += QStringLiteral("\\MedleyCell{%1}{%2}")
                        .arg(paragraphStyle).arg(runsContent(runs));
                }
            }
            if (cellText.isEmpty()) {
                cellText = QStringLiteral("\\MedleyCell{%1}{}").arg(defaultStyle);
            }
            cells.append(cellText);
        }
        result += cells.join(QStringLiteral(" & ")) + QStringLiteral(" ") + QChar(92) + QChar(92) + QChar(10);
        const bool lastRow = row + 1 == data.rows;
        const bool headerBoundary = data.headerRows > 0 && row + 1 == data.headerRows;
        const bool rule = (lastRow && style.outerBorder > 0)
            || (headerBoundary && style.headerBorder > 0)
            || (!lastRow && !headerBoundary && style.innerHorizontal > 0);
        if (rule) {
            result += QStringLiteral("\\hline\n");
        }
    }
    result += QStringLiteral("\\end{MedleyTable}\n");
    return result;
}

bool readRuns(QStringView& input, QList<Run>& runs, Run format = {}, int depth = 0)
{
    QString text;
    auto flush = [&] {
        if (!text.isEmpty()) {
            format.text = text;
            runs.append(format);
            text.clear();
        }
    };
    while (!input.isEmpty()) {
        if (input.front() == u'}') {
            input = input.sliced(1);
            flush();
            return true;
        }
        if (input.front() != u'\\') {
            if (QStringView(u"{%$&#_~^").contains(input.front())) {
                return false;
            }
            text += input.front();
            input = input.sliced(1);
            continue;
        }
        const auto escaped = std::find_if(escapes.begin(), escapes.end(), [input](const Escape& escape) {
            return input.startsWith(escape.command);
        });
        if (escaped != escapes.end()) {
            text += escaped->character;
            input = input.sliced(escaped->command.size());
            continue;
        }
        if (depth >= 10) {
            return false;
        }
        flush();
        if (input.startsWith(u"\\MedleyPicture{") || input.startsWith(u"\\MedleySizedPicture{")
            || input.startsWith(u"\\MedleyPictureSpacing{") || input.startsWith(u"\\MedleyAlignedPicture{")
            || input.startsWith(u"\\MedleyInlineAligned{")) {
            auto image = DocumentImage::readLatex(input, false);
            if (!image) {
                return false;
            }
            runs.append(Run{{}, {}, std::move(image)});
            continue;
        }
        Run nested = format;
        const auto consume = [&](QStringView command) {
            input = input.sliced(command.size());
        };
        if (input.startsWith(u"\\textbf{")) {
            nested.inlineFormat.bold = true;
            consume(u"\\textbf{");
        } else if (input.startsWith(u"\\textmd{")) {
            nested.inlineFormat.bold = false;
            consume(u"\\textmd{");
        } else if (input.startsWith(u"\\textit{")) {
            nested.inlineFormat.italic = true;
            consume(u"\\textit{");
        } else if (input.startsWith(u"\\textup{")) {
            nested.inlineFormat.italic = false;
            consume(u"\\textup{");
        } else if (input.startsWith(u"\\underline{")) {
            nested.inlineFormat.underline = true;
            consume(u"\\underline{");
        } else if (input.startsWith(u"\\CJKunderline{")) {
            nested.inlineFormat.underline = true;
            consume(u"\\CJKunderline{");
        } else if (input.startsWith(u"\\MedleyNoUnderline{")) {
            nested.inlineFormat.underline = false;
            consume(u"\\MedleyNoUnderline{");
        } else if (input.startsWith(u"\\sout{")) {
            nested.inlineFormat.strike = true;
            consume(u"\\sout{");
        } else if (input.startsWith(u"\\CJKsout{")) {
            nested.inlineFormat.strike = true;
            consume(u"\\CJKsout{");
        } else if (input.startsWith(u"\\MedleyNoStrike{")) {
            nested.inlineFormat.strike = false;
            consume(u"\\MedleyNoStrike{");
        } else if (input.startsWith(u"\\textsuperscript{")) {
            nested.inlineFormat.vertical = InlineOverride::Vertical::Superscript;
            consume(u"\\textsuperscript{");
        } else if (input.startsWith(u"\\textsubscript{")) {
            nested.inlineFormat.vertical = InlineOverride::Vertical::Subscript;
            consume(u"\\textsubscript{");
        } else if (input.startsWith(u"\\MedleyNormalVertical{")) {
            nested.inlineFormat.vertical = InlineOverride::Vertical::Normal;
            consume(u"\\MedleyNormalVertical{");
        } else if (input.startsWith(u"\\ArchiveHighlight{")) {
            nested.inlineFormat.color = QColor(LegacyHighlightColor);
            consume(u"\\ArchiveHighlight{");
        } else if (input.startsWith(u"\\textcolor[HTML]{") || input.startsWith(u"\\colorbox[HTML]{")) {
            const bool background = input.startsWith(u"\\colorbox[HTML]{");
            const QStringView prefix = background ? QStringView(u"\\colorbox[HTML]{") : QStringView(u"\\textcolor[HTML]{");
            const qsizetype prefixSize = prefix.size();
            if (input.size() <= prefixSize + 8) {
                return false;
            }
            const QString hex = input.sliced(prefixSize, 6).toString();
            const QColor color(QStringLiteral("#") + hex);
            if (!color.isValid() || input.at(prefixSize + 6) != u'}' || input.at(prefixSize + 7) != u'{') {
                return false;
            }
            if (background) {
                nested.inlineFormat.background = color;
            } else {
                nested.inlineFormat.color = color;
            }
            input = input.sliced(prefixSize + 8);
        } else {
            return false;
        }
        if (!readRuns(input, runs, nested, depth + 1)) {
            return false;
        }
    }
    return false;
}

bool readBraced(QStringView& input, QString& output)
{
    if (input.isEmpty() || input.front() != u'{') return false;
    input = input.sliced(1);
    QString value;
    int depth = 1;
    while (!input.isEmpty()) {
        const QChar ch = input.front();
        input = input.sliced(1);
        if (ch == u'\\') {
            value += ch;
            if (!input.isEmpty()) {
                value += input.front();
                input = input.sliced(1);
            }
            continue;
        }
        if (ch == u'{') {
            ++depth;
            value += ch;
        } else if (ch == u'}') {
            --depth;
            if (depth == 0) {
                output = value;
                return true;
            }
            value += ch;
        } else {
            value += ch;
        }
    }
    return false;
}

bool isEscapedAt(QStringView view, qsizetype index)
{
    int backslashes = 0;
    for (qsizetype i = index - 1; i >= 0 && view.at(i) == u'\\'; --i) {
        ++backslashes;
    }
    return backslashes % 2 == 1;
}

QStringList splitTableCells(QStringView line)
{
    QStringList cells;
    QString current;
    for (qsizetype i = 0; i < line.size(); ++i) {
        const QChar ch = line.at(i);
        if (ch == u'&' && !isEscapedAt(line, i)) {
            cells.append(current.trimmed());
            current.clear();
        } else {
            current += ch;
        }
    }
    cells.append(current.trimmed());
    return cells;
}

std::optional<QList<TableParagraph>> readTableCell(QStringView cell)
{
    QList<TableParagraph> paragraphs;
    cell = cell.trimmed();
    if (cell.isEmpty()) {
        paragraphs.append(TableParagraph{});
        return paragraphs;
    }
    constexpr auto prefix = QStringView(u"\\MedleyCell");
    while (!cell.isEmpty()) {
        cell = cell.trimmed();
        if (!cell.startsWith(prefix)) return std::nullopt;
        cell = cell.sliced(prefix.size());
        QString styleText;
        QString content;
        if (!readBraced(cell, styleText) || !readBraced(cell, content)) return std::nullopt;
        bool valid = false;
        const int styleId = styleText.toInt(&valid);
        if (!valid) return std::nullopt;
        QString parseInput = content + QLatin1Char('}');
        QStringView view(parseInput);
        QList<Run> runs;
        if (!readRuns(view, runs) || !view.isEmpty()) return std::nullopt;
        TableParagraph paragraph;
        paragraph.paragraphStyleId = styleId >= 0 ? styleId : -1;
        for (const auto& run : runs) {
            if (run.image) return std::nullopt;
            paragraph.runs.append(TableRun{run.text, run.inlineFormat});
        }
        paragraphs.append(paragraph);
    }
    return paragraphs;
}

std::optional<TableData> parseTableBlock(QStringView beginLine, const QStringList& rowLines)
{
    constexpr auto prefix = QStringView(u"\\begin{MedleyTable}");
    if (!beginLine.startsWith(prefix)) return std::nullopt;
    QStringView input = beginLine.sliced(prefix.size());
    QString styleText, widthText, headerText, spanText, alignText, columnSpec;
    if (!readBraced(input, styleText) || !readBraced(input, widthText) || !readBraced(input, headerText)
        || !readBraced(input, spanText) || !readBraced(input, alignText) || !readBraced(input, columnSpec)) {
        return std::nullopt;
    }
    Q_UNUSED(columnSpec);
    bool valid = false;
    const int styleId = styleText.toInt(&valid);
    if (!valid) return std::nullopt;
    const int headerRows = headerText.toInt(&valid);
    if (!valid) return std::nullopt;
    QList<qreal> widths;
    for (const auto& part : widthText.split(u',')) {
        bool ok = false;
        const qreal value = part.toDouble(&ok);
        if (!ok || value <= 0) return std::nullopt;
        widths.append(value);
    }
    if (widths.isEmpty()) return std::nullopt;
    const int columns = widths.size();
    QList<int> columnAlignments;
    columnAlignments.resize(columns);
    if (alignText != QStringLiteral("-")) {
        for (const auto& entry : alignText.split(u';')) {
            const auto parts = entry.split(u',');
            if (parts.size() != 2) return std::nullopt;
            bool ok = false;
            const int column = parts.at(0).toInt(&ok); if (!ok) return std::nullopt;
            const int alignment = parts.at(1).toInt(&ok); if (!ok) return std::nullopt;
            if (column < 0 || column >= columns || columnAlignments.at(column) != 0) return std::nullopt;
            columnAlignments[column] = alignment;
        }
    }
    QMap<QPair<int, int>, QPair<int, int>> spans;
    if (spanText != QStringLiteral("-")) {
        for (const auto& entry : spanText.split(u';')) {
            const auto parts = entry.split(u',');
            if (parts.size() != 4) return std::nullopt;
            bool ok = false;
            const int row = parts.at(0).toInt(&ok); if (!ok) return std::nullopt;
            const int col = parts.at(1).toInt(&ok); if (!ok) return std::nullopt;
            const int rowSpan = parts.at(2).toInt(&ok); if (!ok || rowSpan <= 0) return std::nullopt;
            const int colSpan = parts.at(3).toInt(&ok); if (!ok || colSpan <= 0) return std::nullopt;
            if (row < 0 || col < 0 || col >= columns || spans.contains({row, col})) return std::nullopt;
            spans.insert({row, col}, {rowSpan, colSpan});
        }
    }
    struct GridRow { QStringList cells; };
    QList<GridRow> rows;
    for (auto line : rowLines) {
        line = line.trimmed();
        if (line.isEmpty() || line == QStringLiteral("\\hline")) continue;
        if (line.endsWith(QStringLiteral("\\\\"))) {
            line.chop(2);
            line = line.trimmed();
        }
        const auto cells = splitTableCells(line);
        if (cells.size() != columns) return std::nullopt;
        rows.append({cells});
    }
    if (rows.isEmpty()) return std::nullopt;
    const int rowCount = rows.size();
    if (headerRows < 0 || headerRows > rowCount) return std::nullopt;
    QList<QList<QList<TableParagraph>>> grid;
    for (const auto& row : rows) {
        QList<QList<TableParagraph>> parsedRow;
        for (const auto& cellText : row.cells) {
            auto parsed = readTableCell(cellText);
            if (!parsed) return std::nullopt;
            parsedRow.append(*parsed);
        }
        grid.append(parsedRow);
    }
    QList<QList<bool>> covered;
    for (int row = 0; row < rowCount; ++row) covered.append(QList<bool>(columns, false));
    TableData data;
    data.rows = rowCount;
    data.columns = columns;
    data.headerRows = headerRows;
    data.styleId = styleId;
    data.columnWidths = widths;
    data.columnAlignments = columnAlignments;
    for (int row = 0; row < rowCount; ++row) {
        for (int column = 0; column < columns; ++column) {
            if (covered.at(row).at(column)) continue;
            int rowSpan = 1;
            int columnSpan = 1;
            const auto span = spans.constFind({row, column});
            if (span != spans.cend()) {
                rowSpan = qBound(1, span->first, rowCount - row);
                columnSpan = qBound(1, span->second, columns - column);
            }
            if (row + rowSpan > rowCount || column + columnSpan > columns) return std::nullopt;
            for (int r = row; r < row + rowSpan; ++r) {
                for (int c = column; c < column + columnSpan; ++c) {
                    if (covered.at(r).at(c)) return std::nullopt;
                    covered[r][c] = true;
                }
            }
            TableCellData cell;
            cell.row = row;
            cell.column = column;
            cell.rowSpan = rowSpan;
            cell.columnSpan = columnSpan;
            cell.paragraphs = grid.at(row).at(column);
            data.cells.append(cell);
        }
    }
    return data;
}

std::optional<QList<BodyItem>> readBody(QStringView body, const QMap<int, StyleSettings>& styles = {})
{
    QList<BodyItem> items;
    QList<Run> wrapping;
    QByteArray pendingSection;
    const auto append = [&](Paragraph paragraph) {
        if (!pendingSection.isEmpty()) {
            paragraph.sectionBreak = true;
            paragraph.sectionSettings = std::exchange(pendingSection, {});
        }
        if (!wrapping.isEmpty()) {
            wrapping.append(paragraph.runs);
            paragraph.runs = std::exchange(wrapping, {});
        }
        items.append(BodyItem{std::move(paragraph), std::nullopt});
    };
    const QString listStart = listBoundary(QLatin1StringView("\\begin"));
    const QString listEnd = listBoundary(QLatin1StringView("\\end"));
    bool inList = false;
    bool pendingBreak = false;
    const auto lines = body.toString().split(u'\n');
    for (qsizetype lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
        QStringView line = QStringView(lines.at(lineIndex)).trimmed();
        if (line.startsWith(SectionBreakMarker)) {
            if (!pendingSection.isEmpty()) return std::nullopt;
            const auto data = QByteArray::fromBase64(line.sliced(SectionBreakMarker.size()).toLatin1());
            if (!PageHeaderFooter::decodeSection(data)) return std::nullopt;
            pendingSection = data;
            continue;
        }
        if (line.isEmpty() || line.startsWith(u'%')) {
            continue;
        }
        const auto isMedleyGeneratedCommand = [&](QStringView prefix) {
            if (!line.startsWith(prefix)) return false;
            bool suffix = line.size() > prefix.size();
            for (qsizetype index = prefix.size(); suffix && index < line.size(); ++index) {
                suffix = line.at(index).isLetter();
            }
            return suffix;
        };
        if (isMedleyGeneratedCommand(u"\\MedleySection")) continue;
        if (line == u"\\MedleyFinishSectionA" || line.startsWith(u"\\MedleyFinishSectionAtEnd")
            || line.startsWith(u"\\MedleyFinishSection{") || line.startsWith(u"\\MedleyFinishSectionAtEnd{")) {
            continue;
        }
        if (line == PageHeaderFooter::lastPageLabelLatex().trimmed()) {
            continue;
        }
        if (line.startsWith(u"\\begin{MedleyTable}")) {
            if (inList || !wrapping.isEmpty() || pendingBreak || !pendingSection.isEmpty()) return std::nullopt;
            QStringList rowLines;
            bool closed = false;
            for (++lineIndex; lineIndex < lines.size(); ++lineIndex) {
                const QString tableLine = lines.at(lineIndex).trimmed();
                if (tableLine == QStringLiteral("\\end{MedleyTable}")) {
                    closed = true;
                    break;
                }
                rowLines.append(tableLine);
            }
            if (!closed) return std::nullopt;
            auto table = parseTableBlock(line, rowLines);
            if (!table) return std::nullopt;
            items.append(BodyItem{std::nullopt, *table});
            continue;
        }
        if (line.startsWith(u"\\MedleyWrap{")) {
            auto image = DocumentImage::readWrappedLatex(line);
            if (!image) return std::nullopt;
            wrapping.append(Run{{}, {}, std::move(image)});
            continue;
        }
        if (line == PageBreak::instance().latexCommand() && !pendingBreak
            && (!items.isEmpty() || !pendingSection.isEmpty())) {
            pendingBreak = true;
            continue;
        }
        if (line == listStart && !inList) {
            inList = true;
            continue;
        }
        if (line == listEnd && inList) {
            inList = false;
            continue;
        }
        if (line == u"\\ArchiveBlank{}" && !inList) {
            append(Paragraph{Style::Body, {}, std::exchange(pendingBreak, false)});
            continue;
        }
        if ((line.startsWith(u"\\MedleyImage{") || line.startsWith(u"\\MedleySizedImage{")
            || line.startsWith(u"\\MedleyImageSpacing{")) && !inList) {
            auto image = DocumentImage::readLatex(line, true);
            if (!image || !line.isEmpty() || !wrapping.isEmpty()) {
                return std::nullopt;
            }
            append(Paragraph{Style::Body, {Run{{}, {}, std::move(image)}},
                std::exchange(pendingBreak, false), {}, -1, true});
            continue;
        }
        if (line.startsWith(u"\\MedleyStyled{")) {
            line = line.sliced(14);
            const auto close = line.indexOf(u'}');
            bool validId = false;
            const int id = close > 0 ? line.first(close).toInt(&validId) : -1;
            const auto settings = styles.constFind(id);
            if (!validId || settings == styles.cend() || close + 1 >= line.size() ||
                line.at(close + 1) != u'{' || inList != (settings->base == Style::Checklist)) {
                return std::nullopt;
            }
            Paragraph paragraph{settings->base, {}, std::exchange(pendingBreak, false), settings->sourceWordId, id};
            line = line.sliced(close + 2);
            if (!readRuns(line, paragraph.runs) || !line.isEmpty()) {
                return std::nullopt;
            }
            append(std::move(paragraph));
            continue;
        }
        const auto matches = [line](const QString& command) {
            return !command.isEmpty() && line.startsWith(command) && line.size() > command.size() && line[command.size()] == u'{';
        };
        const auto spec = std::find_if(definitions.begin(), definitions.end(), [&](const Definition& item) {
            const auto command = styleMapping(item.style, QLatin1StringView("latex"));
            return matches(command) || matches(styleMapping(item.style, QLatin1StringView("builtInLatex")));
        });
        if (spec == definitions.end() || inList != (spec->style == Style::Checklist)) {
            return std::nullopt;
        }
        Paragraph paragraph{spec->style, {}, std::exchange(pendingBreak, false)};
        const auto builtIn = styleMapping(spec->style, QLatin1StringView("builtInLatex"));
        if (matches(builtIn)) {
            paragraph.wordStyleId = styleMapping(spec->style, QLatin1StringView("builtIn"));
            line = line.sliced(builtIn.size() + 1);
        } else {
            line = line.sliced(styleMapping(spec->style, QLatin1StringView("latex")).size() + 1);
        }
        if (!readRuns(line, paragraph.runs) || (!line.isEmpty() && !(inList && line == u"\\par"))) {
            return std::nullopt;
        }
        append(std::move(paragraph));
    }
    return inList || pendingBreak || !pendingSection.isEmpty() || !wrapping.isEmpty()
        ? std::nullopt : std::optional{items};
}

}

Style styleOf(const QTextBlock& block)
{
    if (block.textList()) {
        return Style::Checklist;
    }
    const auto value = block.blockFormat().intProperty(ParagraphStyle);
    return value >= 0 && value < static_cast<int>(definitions.size())
        ? static_cast<Style>(value) : Style::Body;
}

int styleIdOf(const QTextBlock& block)
{
    const auto format = block.blockFormat();
    return format.hasProperty(StyleId) ? format.intProperty(StyleId) : int(styleOf(block));
}

QMap<int, StyleSettings> documentStyles(const QTextDocument& document)
{
    return decodeStyles(document.rootFrame()->frameFormat().property(StyleLibrary).toByteArray()).value_or(QMap<int, StyleSettings>{});
}

bool isStyleFontName(const QString& name)
{
    static const QRegularExpression valid(QStringLiteral(R"(^[\p{L}\p{N} ._()\-]{1,96}$)"));
    return valid.match(name).hasMatch();
}

namespace {

const QJsonArray& journalEntries()
{
    static const auto entries = QJsonDocument::fromJson(resourceText(QStringLiteral(":/styles/ced-journal.json")).toUtf8()).array();
    return entries;
}

}

const QMap<int, StyleSettings>& journalStyles()
{
    static const auto styles = [] {
        QMap<int, StyleSettings> result;
        for (const auto& entry : journalEntries()) {
            const auto data = entry.toObject();
            StyleSettings setting;
            setting.name = data.value("name").toString();
            setting.chineseFont = data.value("font").toString();
            setting.size = data.value("size").toDouble();
            setting.bold = data.value("bold").toBool();
            setting.outlineLevel = data.value("level").toInt();
            const auto align = data.value("align").toString();
            setting.alignment = align == u"center" ? Qt::AlignHCenter : align == u"justify" ? Qt::AlignJustify : Qt::AlignLeft;
            auto& p = setting.paragraph;
            p.line = data.contains("multiple") ? LineSpacing{LineRule::Multiple, data.value("multiple").toDouble()}
                                             : LineSpacing{LineRule::Exact, data.value("line").toDouble()};
            p.indentKind = data.contains("indentChars") ? IndentKind::FirstLine
                : data.contains("hanging") ? IndentKind::Hanging : IndentKind::None;
            p.indent = data.contains("indentChars") ? ParagraphLength{data.value("indentChars").toDouble(), LengthUnit::Characters}
                                                  : ParagraphLength{data.value("hanging").toDouble()};
            p.before.value = data.value("before").toDouble();
            p.after.value = data.value("after").toDouble();
            result.insert(data.value("id").toInt(), setting);
        }
        return result;
    }();
    return styles;
}

bool usesJournalStyles(const QMap<int, StyleSettings>& styles)
{
    for (auto it = journalStyles().cbegin(); it != journalStyles().cend(); ++it) {
        const auto found = styles.constFind(it.key());
        if (found == styles.cend() || !found->sourceWordId.isEmpty()) {
            return false;
        }
    }
    return !styles.isEmpty();
}

QList<int> styleOrder(const QMap<int, StyleSettings>& styles)
{
    auto remaining = styles.keys();
    QList<int> order;
    if (usesJournalStyles(styles)) {
        for (const auto& entry : journalEntries()) {
            const int id = entry.toObject().value("id").toInt();
            order.append(id);
            remaining.removeOne(id);
        }
    }
    return order + remaining;
}

QList<int> styleOrder(const QTextDocument& document, const QMap<int, StyleSettings>& styles)
{
    return StyleOrder::apply(preferredStyleOrder(document), styleOrder(styles));
}

QList<int> preferredStyleOrder(const QTextDocument& document)
{
    return document.rootFrame()->frameFormat().property(StyleOrderProperty).value<QList<int>>();
}

void setStyleOrder(QTextDocument& document, const QList<int>& ids)
{
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    if (format.property(StyleOrderProperty).value<QList<int>>() == ids) return;
    if (ids.isEmpty()) format.clearProperty(StyleOrderProperty);
    else format.setProperty(StyleOrderProperty, QVariant::fromValue(ids));
    root->setFrameFormat(format);
}

QMap<int, QColor> paragraphHoverColorOverrides(const QTextDocument& document)
{
    const auto bytes = document.rootFrame()->frameFormat().property(ParagraphHoverColorsProperty).toByteArray();
    if (bytes.isEmpty()) return {};
    const auto json = QJsonDocument::fromJson(bytes);
    if (!json.isArray()) return {};
    return decodeParagraphHoverColors(json.array()).value_or(QMap<int, QColor>{});
}

void setParagraphHoverColorOverrides(QTextDocument& document, const QMap<int, QColor>& colors)
{
    const auto previous = paragraphHoverColorOverrides(document);
    storeParagraphHoverColors(document, colors);
    if (paragraphHoverColorOverrides(document) != previous) document.setModified(true);
}

QColor defaultParagraphHoverColor(int index)
{
    static const QList<QColor> colors{
        QColor("#DDEFE3"), QColor("#E2ECF8"), QColor("#F5EED8"), QColor("#F8E6DC"),
        QColor("#EEE8F7"), QColor("#E5F0E5"), QColor("#F4E7ED"), QColor("#E4F1F2"),
        QColor("#F1EAD9"), QColor("#E8E7F5"), QColor("#E8F0DC"), QColor("#F2E4E0"),
        QColor("#DFEAF0"), QColor("#F0E8D5"), QColor("#EDE6F0"), QColor("#E0EFE9"),
        QColor("#F3E5D7"), QColor("#E7EBF1")
    };
    if (index < colors.size()) return colors.at(qMax(0, index));
    const int additional = index - colors.size();
    const int hue = (additional * 137) % 360;
    const int saturation = 72 + additional % 3 * 9;
    const int lightness = 232 + additional % 4 * 4;
    return QColor::fromHsl(hue, saturation, lightness);
}

bool hasCustomStyleOrder(const QTextDocument& document)
{
    return document.rootFrame()->frameFormat().hasProperty(StyleOrderProperty);
}

int defaultStyleId(const QTextDocument& document)
{
    const auto preferred = preferredStyleOrder(document);
    if (preferred.isEmpty()) return int(Style::Body);
    const auto styles = documentStyles(document);
    for (int id : preferred) {
        if ((id >= 0 && id < int(definitions.size())) || styles.contains(id)) return id;
    }
    return int(Style::Body);
}

QString styleDisplayName(int id, const StyleSettings& setting, bool journal)
{
    if (journal && id == int(Style::Body) && setting.name == u"期刊正文") {
        return journalStyles().value(id).name;
    }
    return setting.name;
}

namespace {

QList<Paragraph> plainParagraphs(const QString& text)
{
    QList<Paragraph> paragraphs;
    for (auto line : text.split(u'\n')) {
        if (line.endsWith(u'\r')) {
            line.chop(1);
        }
        paragraphs.append(Paragraph{Style::Body, {Run{line}}});
    }
    return paragraphs;
}

}

void loadJournal(QTextDocument& document, const QString& text)
{
    populate(document, plainParagraphs(text), {}, false, journalStyles());
}

StyleSettings styleSettings(const QTextDocument& document, int id)
{
    const auto styles = documentStyles(document);
    if (styles.contains(id)) {
        return styles.value(id);
    }
    const auto style = static_cast<Style>(qBound(0, id, int(definitions.size()) - 1));
    const auto& spec = definition(style);
    const auto font = regularFormat(style, headingStyle(document));
    StyleSettings result;
    result.base = style;
    result.chineseFont = font.fontFamilies().toStringList().value(1, QStringLiteral("SimSun"));
    result.color = font.foreground().color();
    result.size = font.fontPointSize();
    result.paragraph.line.value = paragraphLineHeight(style, font) * 0.75;
    result.paragraph.indentKind = style == Style::Body ? IndentKind::FirstLine : IndentKind::None;
    result.paragraph.indent.value = style == Style::Body ? 22 : 0;
    result.paragraph.before.value = spec.spaceBefore;
    result.paragraph.after.value = spec.spaceAfter;
    result.alignment = spec.alignment;
    if (style == Style::TableBody) result.name = QStringLiteral("表格文字");
    else if (style == Style::TableHeader) result.name = QStringLiteral("表头");
    return result;
}

void ensureStyle(QTextDocument& document, int id)
{
    auto styles = documentStyles(document);
    if (styles.contains(id)) return;
    styles.insert(id, styleSettings(document, id));
    QTextCursor transaction(&document);
    transaction.beginEditBlock();
    setStyleLibrary(document, styles);
    transaction.endEditBlock();
}

int followingStyleId(int id, const StyleSettings& settings, const QMap<int, StyleSettings>& styles, int firstStyleId)
{
    const int next = settings.nextStyleId;
    if (next == StyleSettings::SameNextStyle) return id;
    if (next == StyleSettings::FirstNextStyle) return firstStyleId;
    if (next >= 0 && (next < int(definitions.size()) || styles.contains(next))) return next;
    const bool returnToBody = settings.base != Style::Checklist && (settings.base != Style::Body || settings.outlineLevel > 0);
    return returnToBody ? int(Style::Body) : id;
}

namespace {

bool blockInsideTable(const QTextBlock& block)
{
    auto* document = block.document();
    if (!document) return false;
    for (auto* frame : document->rootFrame()->childFrames()) {
        auto* table = qobject_cast<QTextTable*>(frame);
        if (!table) continue;
        if (block.position() >= table->firstPosition() && block.position() <= table->lastPosition()) {
            return true;
        }
    }
    return false;
}

bool blockHasText(const QTextBlock& block)
{
    const auto text = block.text();
    return std::ranges::any_of(text, [](QChar character) {
        return character != QChar::ObjectReplacementCharacter && !character.isSpace();
    });
}

}

int styleFromPrecedingText(const QTextBlock& block)
{
    auto* document = block.document();
    if (!document) return int(Style::Body);
    const bool referenceInsideTable = blockInsideTable(block);
    for (auto previous = block.previous(); previous.isValid(); previous = previous.previous()) {
        if (!referenceInsideTable && blockInsideTable(previous)) continue;
        if (!blockHasText(previous)) continue;
        const int id = styleIdOf(previous);
        return followingStyleId(id, styleSettings(*document, id), documentStyles(*document), defaultStyleId(*document));
    }
    return defaultStyleId(*document);
}

int styleAfterPicture(const QTextBlock& picture)
{
    return styleFromPrecedingText(picture);
}

QTextCharFormat characterFormat(const StyleSettings& settings)
{
    QTextCharFormat format;
    format.setFontFamilies({settings.latinFont, settings.chineseFont});
    format.setFontPointSize(settings.size);
    format.setFontWeight(settings.bold ? QFont::Bold : QFont::Normal);
    format.setFontItalic(settings.italic);
    format.setFontUnderline(settings.underline);
    format.setForeground(settings.color);
    format.setFontHintingPreference(QFont::PreferNoHinting);
    return format;
}

bool isParagraphLayoutValid(const StyleSettings& settings)
{
    const auto& p = settings.paragraph;
    if (!p.isValid()) {
        return false;
    }
    const auto page = pageLayout();
    const auto points = [&](ParagraphLength length) { return length.points(0, settings.size); };
    const qreal special = p.indentKind == IndentKind::None ? 0 : points(p.indent);
    const qreal listMargin = settings.base == Style::ListParagraph ? 18 : 0;
    return points(p.left) + points(p.right) + special + listMargin + settings.size < page.width - 2 * page.margin;
}

namespace {

QString styleLatex(int id, const StyleSettings& s, bool deferImportedFonts)
{
    QString alignment;
    if (s.alignment == Qt::AlignLeft) alignment = QStringLiteral("\\raggedright");
    if (s.alignment == Qt::AlignRight) alignment = QStringLiteral("\\raggedleft");
    if (s.alignment == Qt::AlignHCenter) alignment = QStringLiteral("\\centering");
    const auto list = s.base == Style::Checklist ? QStringLiteral("\\item") : QString{};
    const auto text = s.underline ? QStringLiteral("\\CJKunderline{#1}") : QStringLiteral("#1");
    const auto metrics = paragraphMetrics(s);
    const bool legacy = s.paragraph.usesLegacyFormat();
    QString margins;
    if (legacy && s.base == Style::ListParagraph) {
        margins = QStringLiteral("\\setlength{\\leftskip}{18bp}");
    } else if (metrics.left != 0 || metrics.right != 0) {
        margins = QStringLiteral("\\advance\\leftskip by %1bp\\relax\\advance\\rightskip by %2bp\\relax")
            .arg(metrics.left).arg(metrics.right);
    }
    const auto lineGlue = legacy ? QStringLiteral("\\lineskiplimit=-20bp\\relax")
        : s.paragraph.line.rule == LineRule::Exact ? QStringLiteral("\\lineskiplimit=-\\maxdimen\\relax")
        : QStringLiteral("\\lineskiplimit=0bp\\lineskip=0bp\\relax");
    const bool deferred = deferImportedFonts && !s.sourceWordId.isEmpty();
    // Windows Courier is a bitmap family. XeTeX can use its TrueType counterpart.
    const auto latinFont = deferred && s.latinFont.compare(u"Courier", Qt::CaseInsensitive) == 0
        ? QStringLiteral("Courier New") : s.latinFont;
    const auto fonts = QStringLiteral(
        "\\expandafter\\newfontfamily\\csname MedleyLatin%1\\endcsname{%2}%4\n"
        "\\setCJKfamilyfont{MedleyCJK%1}[AutoFakeBold=2,AutoFakeSlant=0.2]{%3}%4\n")
        .arg(id).arg(latinFont, s.chineseFont, deferred ? QStringLiteral("%") : QString{});
    const auto loadFonts = deferred
        ? QStringLiteral("  \\ifcsname MedleyLatin%1\\endcsname\\else%\n    %2  \\fi%\n").arg(id).arg(fonts)
        : QString{};
    return (deferred ? QString{} : fonts) + QStringLiteral(
        "\\expandafter\\newcommand\\csname MedleyFormat%1\\endcsname[1]{%\n"
        "%15  \\par\\addvspace{%3bp}%2\\begingroup\n"
        "  \\csname MedleyLatin%1\\endcsname\\CJKfamily{MedleyCJK%1}\n"
        "  \\fontsize{%4bp}{%5bp}\\selectfont%14\n"
        "  %6\\color[HTML]{%7}%8%9\\setlength{\\parindent}{%10bp}%\n"
        "  %13%\n"
        "  \\leavevmode %11\\par\\endgroup\\addvspace{%12bp}}\n")
        .arg(id).arg(list).arg(metrics.before).arg(s.size).arg(metrics.baseline)
        .arg(alignment, s.color.name().sliced(1).toUpper(),
             s.bold ? QStringLiteral("\\bfseries") : QString{},
             s.italic ? QStringLiteral("\\itshape") : QString{})
        .arg(metrics.firstLine).arg(text).arg(metrics.after).arg(margins, lineGlue, loadFonts);
}

}

QString styleLatex(int id, const StyleSettings& settings)
{
    return styleLatex(id, settings, true);
}

QString wordStyle(Style style)
{
    return styleMapping(style, QLatin1StringView("word"));
}

QString builtInWordStyle(Style style)
{
    const auto id = styleMapping(style, QLatin1StringView("builtIn"));
    return id.isEmpty() && style != Style::Note && style != Style::Checklist ? wordStyle(style) : id;
}

QString wordStyleOf(const QTextBlock& block)
{
    const auto id = block.blockFormat().stringProperty(WordStyle);
    const auto style = styleOf(block);
    return !id.isEmpty() && fromWordStyle(id) == style ? id : wordStyle(style);
}

std::optional<Style> fromWordStyle(QStringView id)
{
    for (const auto& spec : definitions) {
        if (!id.isEmpty() && (id == wordStyle(spec.style) || id == styleMapping(spec.style, QLatin1StringView("builtIn")))) {
            return spec.style;
        }
    }
    return std::nullopt;
}

QString wordListNumbering()
{
    return profile().value(QLatin1StringView("wordListNumbering")).toString();
}

QList<Run> runsOf(const QTextBlock& block)
{
    QList<Run> result;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const auto fragment = it.fragment();
        const auto format = fragment.charFormat();
        if (auto image = DocumentImage::fromFormat(format)) {
            for (int index = 0; index < fragment.length(); ++index) {
                result.append(Run{{}, {}, image});
            }
            continue;
        }
        auto text = fragment.text();
        text.remove(QChar::ObjectReplacementCharacter);
        if (text.isEmpty()) continue;
        result.append({std::move(text), inlineOverrideOfFormat(format), std::nullopt});
    }
    return result;
}

QTextCharFormat baseCharacterFormat(const QTextBlock& block)
{
    if (!block.isValid() || !block.document()) {
        return {};
    }
    const auto styles = documentStyles(*block.document());
    const auto style = styleOf(block);
    const int id = styleIdOf(block);
    const auto settings = styles.constFind(id);
    auto format = settings == styles.cend()
        ? regularFormat(style, headingStyle(*block.document()))
        : characterFormat(settings.value());
    InlineFormat::clearProperties(format);
    return format;
}

InlineFormatState inlineFormatState(const QTextCursor& cursor)
{
    InlineFormatState result;
    if (!cursor.hasSelection() || !cursor.document()) {
        return result;
    }
    const int start = cursor.selectionStart();
    const int end = cursor.selectionEnd();
    if (end <= start) {
        return result;
    }

    int boldOn = 0, boldOff = 0;
    int italicOn = 0, italicOff = 0;
    int underlineOn = 0, underlineOff = 0;
    int strikeOn = 0, strikeOff = 0;
    int verticalNormal = 0, verticalSuper = 0, verticalSub = 0;
    bool firstColor = true;
    bool colorSame = true;
    QColor color;
    bool firstBackground = true;
    bool backgroundSame = true;
    QColor background;
    bool hasOverride = false;
    int textFragments = 0;

    const auto addBoolean = [](int& on, int& off, bool value) {
        if (value) ++on;
        else ++off;
    };
    for (auto block = cursor.document()->findBlock(start);
         block.isValid() && block.position() < end; block = block.next()) {
        const auto base = baseCharacterFormat(block);
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const int from = qMax(fragment.position(), start);
            const int to = qMin(fragment.position() + fragment.length(), end);
            if (to <= from) continue;
            const auto format = fragment.charFormat();
            if (format.isImageFormat()) continue;
            QString text = fragment.text();
            text.remove(QChar::ObjectReplacementCharacter);
            if (text.isEmpty()) continue;
            ++textFragments;
            const auto overrides = inlineOverrideOfFormat(format);
            hasOverride |= overrides.hasAny();
            addBoolean(boldOn, boldOff, overrides.bold.value_or(base.fontWeight() >= QFont::Bold));
            addBoolean(italicOn, italicOff, overrides.italic.value_or(base.fontItalic()));
            addBoolean(underlineOn, underlineOff, overrides.underline.value_or(base.fontUnderline()));
            addBoolean(strikeOn, strikeOff, overrides.strike.value_or(base.fontStrikeOut()));

            auto vertical = overrides.vertical;
            if (vertical == InlineOverride::Vertical::Inherit) {
                if (base.verticalAlignment() == QTextCharFormat::AlignSuperScript) {
                    vertical = InlineOverride::Vertical::Superscript;
                } else if (base.verticalAlignment() == QTextCharFormat::AlignSubScript) {
                    vertical = InlineOverride::Vertical::Subscript;
                } else {
                    vertical = InlineOverride::Vertical::Normal;
                }
            }
            if (vertical == InlineOverride::Vertical::Superscript) ++verticalSuper;
            else if (vertical == InlineOverride::Vertical::Subscript) ++verticalSub;
            else ++verticalNormal;

            if (firstColor) {
                color = overrides.color;
                firstColor = false;
            } else if (color != overrides.color) {
                colorSame = false;
            }
            if (firstBackground) {
                background = overrides.background;
                firstBackground = false;
            } else if (background != overrides.background) {
                backgroundSame = false;
            }
        }
    }
    if (textFragments == 0) {
        return result;
    }

    auto toggle = [](int on, int off) {
        if (on > 0 && off == 0) return InlineFormatState::Toggle::On;
        if (off > 0 && on == 0) return InlineFormatState::Toggle::Off;
        return InlineFormatState::Toggle::Mixed;
    };
    result.hasSelection = true;
    result.hasOverride = hasOverride;
    result.bold = toggle(boldOn, boldOff);
    result.italic = toggle(italicOn, italicOff);
    result.underline = toggle(underlineOn, underlineOff);
    result.strike = toggle(strikeOn, strikeOff);
    if (verticalSuper > 0 && verticalNormal == 0 && verticalSub == 0) {
        result.vertical = InlineFormatState::Vertical::Superscript;
    } else if (verticalSub > 0 && verticalNormal == 0 && verticalSuper == 0) {
        result.vertical = InlineFormatState::Vertical::Subscript;
    } else if (verticalNormal > 0 && verticalSuper == 0 && verticalSub == 0) {
        result.vertical = InlineFormatState::Vertical::Normal;
    } else {
        result.vertical = InlineFormatState::Vertical::Mixed;
    }
    if (!firstColor && colorSame && color.isValid()) {
        result.color = color;
    }
    if (!firstBackground && backgroundSame && background.isValid()) {
        result.background = background;
    }
    return result;
}

QTextCursor transformInlineOverrides(QTextCursor cursor, const std::function<void(InlineOverride&)>& transform)
{
    if (!cursor.hasSelection() || !cursor.document()) {
        return cursor;
    }
    const int start = cursor.selectionStart();
    const int end = cursor.selectionEnd();
    auto* document = cursor.document();

    struct Pending {
        int from;
        int to;
        QTextCharFormat base;
        InlineOverride overrides;
    };
    QList<Pending> pending;
    for (auto block = document->findBlock(start);
         block.isValid() && block.position() < end; block = block.next()) {
        const auto base = baseCharacterFormat(block);
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const int from = qMax(fragment.position(), start);
            const int to = qMin(fragment.position() + fragment.length(), end);
            if (to <= from) continue;
            const auto format = fragment.charFormat();
            if (format.isImageFormat()) continue;
            QString text = fragment.text();
            text.remove(QChar::ObjectReplacementCharacter);
            if (text.isEmpty()) continue;
            auto original = inlineOverrideOfFormat(format);
            auto updated = original;
            transform(updated);
            if (updated == original) continue;
            pending.append({from, to, base, updated});
        }
    }
    if (pending.isEmpty()) {
        return cursor;
    }
    cursor.beginEditBlock();
    for (const auto& item : pending) {
        const auto format = InlineFormat::apply(item.base, item.overrides);
        cursor.setPosition(item.from);
        cursor.setPosition(item.to, QTextCursor::KeepAnchor);
        cursor.setCharFormat(format);
    }
    cursor.endEditBlock();
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    return cursor;
}

QTextCursor clearInlineOverrides(QTextCursor cursor)
{
    return transformInlineOverrides(std::move(cursor), [](InlineOverride& overrides) {
        overrides = InlineOverride{};
    });
}

void loadParagraphs(QTextDocument& document, const QList<Paragraph>& paragraphs, const QMap<int, StyleSettings>& styles,
                    const QMap<QString, QImage>& images)
{
    populate(document, paragraphs, {}, false, styles, images);
}

HeadingStyle headingStyle(const QTextDocument& document)
{
    const auto format = document.rootFrame()->frameFormat();
    if (format.hasProperty(HeadingFont)) {
        return {format.stringProperty(HeadingFont), format.intProperty(HeadingSize)};
    }
    return {};
}

PageLayout pageLayout()
{
    static const PageLayout layout = [] {
        const QRegularExpression geometry(QStringLiteral(
            R"(\\geometry\{paperwidth=([\d.]+)bp,paperheight=([\d.]+)bp,margin=([\d.]+)bp\})"));
        const auto match = geometry.match(latexPreamble());
        PageLayout result;
        if (match.hasMatch()) {
            result.width = match.captured(1).toDouble();
            result.height = match.captured(2).toDouble();
            result.margin = match.captured(3).toDouble();
        }
        const QRegularExpression topSkip(QStringLiteral(R"(\\setlength\{\\topskip\}\{([\d.]+)bp\})"));
        const auto firstLine = topSkip.match(latexPreamble());
        if (firstLine.hasMatch()) {
            result.firstBaseline = firstLine.captured(1).toDouble();
        }
        return result;
    }();
    return layout;
}

void updateParagraphTopMargin(const QTextBlock& block, QTextBlockFormat& format)
{
    if (block.blockFormat().boolProperty(DocumentImage::LegacyLayout)) {
        format.setTopMargin(0);
        return;
    }
    const auto style = styleOf(block);
    const auto styles = documentStyles(*block.document());
    const auto settings = styles.constFind(styleIdOf(block));
    const auto text = settings == styles.cend() ? regularFormat(style, headingStyle(*block.document()))
                                               : characterFormat(settings.value());
    if (settings == styles.cend()) {
        setParagraphTopMargin(format, definition(style).spaceBefore, paragraphLineHeight(style, text), text);
    } else {
        const auto metrics = paragraphMetrics(settings.value());
        setParagraphTopMargin(format, metrics.before, metrics.baseline * 4.0 / 3.0, text);
    }
    if (const auto image = DocumentImage::standalone(block); image && image->independent) {
        format.setTopMargin(format.topMargin() + image->spacing * 4.0 / 3.0);
    }
}

void updatePictureParagraph(const QTextBlock& block)
{
    if (!block.isValid()) {
        return;
    }
    auto format = block.blockFormat();
    if (format.boolProperty(DocumentImage::LegacyLayout)) {
        return;
    }
    const auto settings = styleSettings(*block.document(), styleIdOf(block));
    bool exact = settings.paragraph.line.rule == LineRule::Exact;
    for (auto it = block.begin(); exact && !it.atEnd(); ++it) {
        const auto image = DocumentImage::fromFormat(it.fragment().charFormat());
        exact = !image || image->wrapped;
    }
    const auto heightType = exact ? QTextBlockFormat::FixedHeight : QTextBlockFormat::MinimumHeight;
    const auto original = format;
    if (format.lineHeightType() != heightType && format.lineHeight() > 0) {
        format.setLineHeight(format.lineHeight(), heightType);
    }
    if (const auto alignment = DocumentImage::paragraphAlignment(block)) {
        format.setAlignment(alignment);
        format.setProperty(PictureAlignment, true);
    } else if (format.hasProperty(PictureAlignment)) {
        format.clearProperty(PictureAlignment);
        if (const auto picture = DocumentImage::standalone(block); !picture || !picture->independent) {
            format.setAlignment(settings.alignment);
        }
    }
    if (format != original) QTextCursor(block).setBlockFormat(format);
}

QTextCharFormat previewFormat(Style style, const HeadingStyle& heading)
{
    return regularFormat(style, heading);
}

void applyStyle(QTextCursor cursor, Style style, const QString& wordStyleId, int id)
{
    const auto heading = headingStyle(*cursor.document());
    const auto styles = documentStyles(*cursor.document());
    id = id < 0 ? int(style) : id;
    const auto settings = styles.constFind(id);
    const int end = cursor.hasSelection() ? cursor.selectionEnd() - 1 : cursor.position();
    cursor.beginEditBlock();
    for (auto block = cursor.document()->findBlock(cursor.selectionStart());
         block.isValid() && block.position() <= end; block = block.next()) {
        if (style == Style::Checklist && std::ranges::any_of(runsOf(block), [](const Run& run) {
                return run.image && run.image->wrapped;
            })) {
            continue;
        }
        setStyle(block, style, heading, id, settings == styles.cend() ? nullptr : &settings.value());
        auto format = block.blockFormat();
        format.setProperty(WordStyle, wordStyleId.isEmpty() && settings != styles.cend() ? settings->sourceWordId : wordStyleId);
        QTextCursor(block).setBlockFormat(format);
    }
    cursor.endEditBlock();
}

void saveStyle(QTextDocument& document, int id, const StyleSettings& settings)
{
    auto styles = documentStyles(document);
    if (id < 0) {
        id = CustomStyleStart;
        if (styles.size() >= 256) {
            return;
        }
        while (styles.contains(id)) {
            ++id;
        }
    }
    if (id >= CustomStyleStart + 256 || (styles.contains(id) && styles.value(id) == settings)) {
        return;
    }
    QTextCursor transaction(&document);
    transaction.beginEditBlock();
    styles.insert(id, settings);
    setStyleLibrary(document, styles);
    const auto heading = headingStyle(document);
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (styleIdOf(block) == id) {
            setStyle(block, settings.base, heading, id, &settings);
        }
    }
    transaction.endEditBlock();
}

void clearStyle(QTextCursor cursor, const QString& wordStyleId)
{
    const int end = cursor.hasSelection() ? cursor.selectionEnd() - 1 : cursor.position();
    cursor.beginEditBlock();
    for (auto block = cursor.document()->findBlock(cursor.selectionStart());
         block.isValid() && block.position() <= end; block = block.next()) {
        QTextCursor reset(block);
        const auto body = styleSettings(*reset.document(), int(Style::Body));
        applyStyle(reset, body.base, wordStyleId, int(Style::Body));
    }
    cursor.endEditBlock();
}

void loadPlainText(QTextDocument& document, const QString& text)
{
    populate(document, plainParagraphs(text), {});
}

bool loadExample(QTextDocument& document)
{
    const auto source = resourceText(QStringLiteral(":/example.tex"));
    const auto items = readBody(source);
    if (source.isEmpty() || !items) {
        return false;
    }
    populateItems(document, *items, {});
    return true;
}

bool hasImages(const QTextDocument& document)
{
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().charFormat().isImageFormat()) {
                return true;
            }
        }
    }
    return false;
}

bool hasTables(const QTextDocument& document)
{
    return documentHasTables(document);
}

QString toLatex(const QTextDocument& document, QList<int>* paragraphLines)
{
    const auto heading = headingStyle(document);
    const auto styles = documentStyles(document);
    QString result = latexPreamble();
    if (hasImages(document)) {
        result += DocumentImage::latexDefinitions();
        bool sized = false;
        bool spaced = false;
        bool wrapped = false;
        bool aligned = false;
        bool inlineAligned = false;
        for (auto block = document.begin(); block.isValid(); block = block.next()) {
            for (const auto& run : runsOf(block)) {
                if (run.image) {
                    sized |= !run.image->wrapped && !run.image->extent.isEmpty();
                    spaced |= !run.image->wrapped && !run.image->independent && run.image->spacing > 0;
                    wrapped |= run.image->wrapped;
                    aligned |= run.image->independent;
                    inlineAligned |= bool(run.image->inlineAlignment);
                }
            }
        }
        if (sized) result += DocumentImage::sizedLatexDefinitions();
        if (spaced) result += DocumentImage::spacingLatexDefinitions();
        if (wrapped) result += DocumentImage::wrapLatexDefinitions();
        if (aligned) result += DocumentImage::alignmentLatexDefinitions();
        if (inlineAligned) result += DocumentImage::inlineAlignmentLatexDefinitions();
    }
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (block.blockFormat().boolProperty(DocumentImage::LegacyLayout) && DocumentImage::standalone(block)) {
            continue;
        }
        const auto style = styleOf(block);
        const auto setting = styles.constFind(styleIdOf(block));
        if ((setting == styles.cend() || setting->sourceWordId.isEmpty())
            && (style > Style::Checklist || wordStyleOf(block) != wordStyle(style))) {
            result += builtInLatexStyles();
            break;
        }
    }
    if (needsInlineDefinitions(document)) {
        result += inlineDefinitions();
    }
    if (documentHasTables(document)) {
        result += tableDefinitions();
    }
    const auto order = preferredStyleOrder(document);
    if (!order.isEmpty()) {
        result += StyleOrderMarker + QString::fromLatin1(QJsonDocument(StyleOrder::encode(order)).toJson(QJsonDocument::Compact)) + u'\n';
    }
    const auto hoverColors = paragraphHoverColorOverrides(document);
    if (!hoverColors.isEmpty()) {
        result += ParagraphHoverColorsMarker + QString::fromLatin1(encodeParagraphHoverColors(hoverColors)) + u'\n';
    }
    if (TableStyles::hasCustomStyles(document)) {
        const auto tableStyles = QJsonDocument(TableStyles::snapshot(document)).toJson(QJsonDocument::Compact);
        result += TableStylesMarker + QString::fromLatin1(tableStyles.toBase64()) + u'\n';
    }
    const auto rootSection = PageHeaderFooter::section(document, 0);
    if (!(rootSection == PageHeaderFooter::defaultSection())) {
        result += PageSetupMarker + PageHeaderFooter::encodeSectionBase64(rootSection) + u'\n';
    }
    const auto footerBlock = PageHeaderFooter::pageHeaderFooterLatex(document);
    if (!footerBlock.isEmpty()) {
        result += footerBlock;
    }
    if (!styles.isEmpty()) {
        result += StyleMarker + QString::fromLatin1(encodeStyles(styles).toBase64()) + u'\n' + stylesPreamble(styles);
    }
    result += QStringLiteral(
        "\\newCJKfontfamily\\ArchiveCustomHeadingFont{%1}\n"
        "\\renewcommand\\ArchiveHeadingFont{\\ArchiveCustomHeadingFont}\n"
        "\\renewcommand\\ArchiveHeadingSize{%2bp}\n\n"
        "\\begin{document}\n").arg(heading.font).arg(heading.size);
    if (!footerBlock.isEmpty()) {
        result += PageHeaderFooter::sectionLatexCommand(0) + u'\n';
    }

    int line = static_cast<int>(result.count(u'\n')) + 1;
    if (paragraphLines) {
        paragraphLines->clear();
    }
    bool inList = false;
    int sectionNumber = 0;
    for (auto frameIt = document.rootFrame()->begin(); frameIt != document.rootFrame()->end(); ++frameIt) {
        if (auto* frame = frameIt.currentFrame()) {
            if (auto* table = qobject_cast<QTextTable*>(frame)) {
                if (paragraphLines) paragraphLines->append(line);
                const auto tableText = tableLatex(*table);
                result += tableText;
                line += int(tableText.count(u'\n'));
            }
            continue;
        }
        const auto block = frameIt.currentBlock();
        if (!block.isValid()) continue;
        const auto image = block.blockFormat().boolProperty(DocumentImage::LegacyLayout) ? DocumentImage::standalone(block) : std::nullopt;
        const auto style = image ? Style::Body : styleOf(block);
        if (style != Style::Checklist && inList) {
            result += listBoundary(QLatin1StringView("\\end")) + u'\n';
            inList = false;
            ++line;
        }
        for (const auto* type : DocumentBreak::available()) {
            if (!type->isBefore(block)) continue;
            if (type == &SectionBreak::instance()) {
                auto data = block.blockFormat().property(PageHeaderFooter::SectionSettingsProperty).toByteArray();
                if (data.isEmpty()) {
                    data = PageHeaderFooter::encodeSection(PageHeaderFooter::newSectionAfter(PageHeaderFooter::defaultSection()));
                }
                result += SectionBreakMarker + QString::fromLatin1(data.toBase64()) + u'\n';
                result += type->latexCommand();
                result += u'\n';
                line += 2;
                if (!footerBlock.isEmpty()) {
                    result += QStringLiteral("\\MedleyFinishSection{%1}\n")
                        .arg(PageHeaderFooter::sectionLatexSuffix(sectionNumber));
                    ++line;
                    result += PageHeaderFooter::sectionLatexCommand(++sectionNumber) + u'\n';
                    ++line;
                }
            } else {
                result += type->latexCommand();
                result += u'\n';
                ++line;
            }
        }
        if (style == Style::Checklist && !inList) {
            result += listBoundary(QLatin1StringView("\\begin")) + u'\n';
            inList = true;
            ++line;
        }
        for (const auto& run : runsOf(block)) {
            if (run.image && run.image->wrapped) {
                result += run.image->latex(false) + u'\n';
                ++line;
            }
        }
        if (paragraphLines) {
            paragraphLines->append(line);
        }
        if (image) {
            result += image->latex(true) + u'\n';
        } else if (styles.contains(styleIdOf(block))) {
            result += QStringLiteral("\\MedleyStyled{%1}{").arg(styleIdOf(block)) + blockContent(block) + QStringLiteral("}\n");
        } else if (style == Style::Body && block.text().isEmpty()) {
            result += QStringLiteral("\\ArchiveBlank{}\n");
        } else {
            const auto builtIn = styleMapping(style, QLatin1StringView("builtIn"));
            const auto command = !builtIn.isEmpty() && wordStyleOf(block) == builtIn
                ? styleMapping(style, QLatin1StringView("builtInLatex")) : styleMapping(style, QLatin1StringView("latex"));
            result += command + u'{' + blockContent(block) + u'}';
            if (style == Style::Checklist) {
                // End the paragraph on the item's source line for SyncTeX.
                result += QStringLiteral("\\par");
            }
            result += u'\n';
        }
        ++line;
    }
    if (inList) {
        result += listBoundary(QLatin1StringView("\\end")) + u'\n';
    }
    if (!footerBlock.isEmpty()) {
        result += QStringLiteral("\\MedleyFinishSectionAtEnd{%1}\n")
            .arg(PageHeaderFooter::sectionLatexSuffix(sectionNumber));
    }
    return result + QStringLiteral("\\end{document}\n");
}

bool fromLatex(QTextDocument& document, QString source, bool keepHistory, QString* upgradedSource,
               const ProjectFiles& resources)
{
    source.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    if (!source.startsWith(latexPreamble())) {
        return false;
    }
    const QRegularExpression header(QStringLiteral(
        R"(\\newCJKfontfamily\\ArchiveCustomHeadingFont\{(SimSun|SimHei|KaiTi)\}\n)"
        R"(\\renewcommand\\ArchiveHeadingFont\{\\ArchiveCustomHeadingFont\}\n)"
        R"(\\renewcommand\\ArchiveHeadingSize\{([0-9]{2})bp\}\s*\\begin\{document\}\n)"));
    qsizetype preambleEnd = latexPreamble().size();
    if (QStringView(source).sliced(preambleEnd).startsWith(DocumentImage::latexDefinitions())) {
        preambleEnd += DocumentImage::latexDefinitions().size();
    }
    if (QStringView(source).sliced(preambleEnd).startsWith(DocumentImage::sizedLatexDefinitions())) {
        preambleEnd += DocumentImage::sizedLatexDefinitions().size();
    }
    if (QStringView(source).sliced(preambleEnd).startsWith(DocumentImage::spacingLatexDefinitions())) {
        preambleEnd += DocumentImage::spacingLatexDefinitions().size();
    }
    if (QStringView(source).sliced(preambleEnd).startsWith(DocumentImage::wrapLatexDefinitions())) {
        preambleEnd += DocumentImage::wrapLatexDefinitions().size();
    }
    if (QStringView(source).sliced(preambleEnd).startsWith(DocumentImage::alignmentLatexDefinitions())) {
        preambleEnd += DocumentImage::alignmentLatexDefinitions().size();
    }
    if (QStringView(source).sliced(preambleEnd).startsWith(DocumentImage::inlineAlignmentLatexDefinitions())) {
        preambleEnd += DocumentImage::inlineAlignmentLatexDefinitions().size();
    }
    if (QStringView(source).sliced(preambleEnd).startsWith(builtInLatexStyles())) {
        preambleEnd += builtInLatexStyles().size();
    }
    if (QStringView(source).sliced(preambleEnd).startsWith(inlineDefinitions())) {
        preambleEnd += inlineDefinitions().size();
    }
    if (QStringView(source).sliced(preambleEnd).startsWith(tableDefinitions())) {
        preambleEnd += tableDefinitions().size();
    }
    QList<int> order;
    if (QStringView(source).sliced(preambleEnd).startsWith(StyleOrderMarker)) {
        const auto start = preambleEnd + StyleOrderMarker.size();
        const auto end = source.indexOf(u'\n', start);
        if (end < start || end - start > 4096) return false;
        const auto data = QJsonDocument::fromJson(source.mid(start, end - start).toLatin1());
        if (!data.isArray()) return false;
        order = StyleOrder::decode(data.array());
        if (order.isEmpty()) return false;
        preambleEnd = end + 1;
    }
    QMap<int, QColor> hoverColors;
    if (QStringView(source).sliced(preambleEnd).startsWith(ParagraphHoverColorsMarker)) {
        const auto start = preambleEnd + ParagraphHoverColorsMarker.size();
        const auto end = source.indexOf(u'\n', start);
        if (end < start || end - start > 8192) return false;
        const auto data = QJsonDocument::fromJson(source.mid(start, end - start).toLatin1());
        if (!data.isArray()) return false;
        const auto decoded = decodeParagraphHoverColors(data.array());
        if (!decoded) return false;
        hoverColors = *decoded;
        preambleEnd = end + 1;
    }
    QJsonObject tableStyles;
    if (QStringView(source).sliced(preambleEnd).startsWith(TableStylesMarker)) {
        const auto start = preambleEnd + TableStylesMarker.size();
        const auto end = source.indexOf(u'\n', start);
        if (end < start || end - start > 256 * 1024) return false;
        const auto data = QJsonDocument::fromJson(QByteArray::fromBase64(source.mid(start, end - start).toLatin1()));
        if (!data.isObject()) return false;
        tableStyles = data.object();
        preambleEnd = end + 1;
    }
    std::optional<PageHeaderFooter::Section> rootSection;
    if (QStringView(source).sliced(preambleEnd).startsWith(PageSetupMarker)) {
        const auto start = preambleEnd + PageSetupMarker.size();
        const auto end = source.indexOf(u'\n', start);
        if (end < start || end - start > 128 * 1024) return false;
        const auto decoded = PageHeaderFooter::decodeSectionBase64(source.mid(start, end - start));
        if (!decoded) return false;
        rootSection = *decoded;
        preambleEnd = end + 1;
    }
    if (QStringView(source).sliced(preambleEnd).startsWith(FooterLatexBegin)) {
        const auto end = source.indexOf(FooterLatexEnd, preambleEnd);
        if (end < 0 || end - preambleEnd > 512 * 1024) return false;
        auto next = source.indexOf(u'\n', end + FooterLatexEnd.size());
        if (next < 0) next = source.size() - 1;
        preambleEnd = next + 1;
    }
    QMap<int, StyleSettings> styles;
    qsizetype legacyStart = -1;
    qsizetype legacyLength = 0;
    QString generated;
    if (QStringView(source).sliced(preambleEnd).startsWith(StyleMarker)) {
        const auto start = preambleEnd + StyleMarker.size();
        const auto end = source.indexOf(u'\n', start);
        if (end < start || end - start > 128 * 1024) {
            return false;
        }
        const auto decoded = decodeStyles(QByteArray::fromBase64(source.mid(start, end - start).toLatin1()));
        if (!decoded || decoded->isEmpty()) {
            return false;
        }
        styles = *decoded;
        generated = stylesPreamble(styles);
        preambleEnd = end + 1;
        if (QStringView(source).sliced(preambleEnd).startsWith(generated)) {
            preambleEnd += generated.size();
        } else {
            const auto legacy = stylesPreamble(styles, false);
            if (!QStringView(source).sliced(preambleEnd).startsWith(legacy)) {
                return false;
            }
            legacyStart = preambleEnd;
            legacyLength = legacy.size();
            preambleEnd += legacyLength;
        }
    }
    const auto match = header.match(source, preambleEnd, QRegularExpression::NormalMatch,
                                    QRegularExpression::AnchorAtOffsetMatchOption);
    const QString end = QStringLiteral("\\end{document}");
    const auto trimmed = QStringView(source).trimmed();
    if (!match.hasMatch() || !trimmed.endsWith(end)) {
        return false;
    }
    const auto size = match.captured(2).toInt();
    if (size < 10 || size > 28 || trimmed.size() < match.capturedEnd() + end.size()) {
        return false;
    }
    const auto body = trimmed.sliced(match.capturedEnd(), trimmed.size() - match.capturedEnd() - end.size());
    const auto items = readBody(body, styles);
    if (!items) {
        return false;
    }
    QMap<QString, QImage> images;
    for (const auto& item : *items) {
        if (!item.paragraph) continue;
        for (const auto& run : item.paragraph->runs) {
            if (run.image && !images.contains(run.image->path)) {
                auto image = DocumentImage::decode(resources.value(run.image->path));
                if (image.isNull()) {
                    return false;
                }
                images.insert(run.image->path, std::move(image));
            }
        }
    }
    populateItems(document, *items, {match.captured(1), size}, keepHistory, styles, images, order, hoverColors, tableStyles, rootSection);
    if (upgradedSource) {
        if (legacyStart >= 0) {
            source.replace(legacyStart, legacyLength, generated);
        }
        source.remove(QChar::ObjectReplacementCharacter);
        *upgradedSource = std::move(source);
    }
    return true;
}

}
