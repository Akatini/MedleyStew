#include "note_styles.h"

#include <QColor>
#include <QFile>
#include <QFont>
#include <QFontMetricsF>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextList>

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
    format.setForeground(QColor(QString::fromLatin1(spec.color)));
    return format;
}

qreal paragraphLineHeight(Style style, const QTextCharFormat& text)
{
    const qreal headingHeight = style == Style::Heading ? text.fontPointSize() + 4.0 : 0.0;
    return qMax(qreal(definition(style).lineHeight), headingHeight) * 4.0 / 3.0;
}

void setParagraphTopMargin(QTextBlockFormat& format, Style style, const QTextCharFormat& text)
{
    const bool beginsPaper = format.pageBreakPolicy().testFlag(QTextFormat::PageBreak_AlwaysBefore);
    if (beginsPaper) {
        const QFontMetricsF metrics(text.font());
        const qreal baseline = qMax(paragraphLineHeight(style, text), metrics.height()) - metrics.descent();
        format.setTopMargin(qMax(0.0, pageLayout().firstBaseline * 4.0 / 3.0 - baseline));
    } else {
        format.setTopMargin(definition(style).spaceBefore * 4.0 / 3.0);
    }
}

void setStyle(QTextBlock block, Style style, const HeadingStyle& heading)
{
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
    const auto charFormat = regularFormat(style, heading);
    QTextBlockFormat format = block.blockFormat();
    format.setProperty(ParagraphStyle, static_cast<int>(style));
    format.setAlignment(spec.alignment);
    setParagraphTopMargin(format, style, charFormat);
    format.setBottomMargin(spec.spaceAfter * 4.0 / 3.0);
    format.setTextIndent(style == Style::Body ? 22 * 4.0 / 3.0 : 0);
    format.setLeftMargin(style == Style::ListParagraph ? 24 : 0);
    format.setLineHeight(paragraphLineHeight(style, charFormat), QTextBlockFormat::MinimumHeight);
    cursor.setBlockFormat(format);
    cursor.setBlockCharFormat(charFormat);

    // Update the base style while retaining each run's emphasis.
    QList<QPair<int, int>> highlights;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const auto fragment = it.fragment();
        if (fragment.charFormat().boolProperty(Highlight)) {
            highlights.append({fragment.position(), fragment.length()});
        }
    }
    cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    if (cursor.hasSelection()) {
        cursor.mergeCharFormat(charFormat);
    }
    QTextCharFormat accent;
    accent.setForeground(QColor("#245678"));
    for (const auto& [position, length] : highlights) {
        cursor.setPosition(position);
        cursor.setPosition(position + length, QTextCursor::KeepAnchor);
        cursor.mergeCharFormat(accent);
    }
}

void setHeadingOptions(QTextDocument& document, const HeadingStyle& style)
{
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    format.setProperty(HeadingFont, style.font);
    format.setProperty(HeadingSize, style.size);
    root->setFrameFormat(format);
}

void populate(QTextDocument& document, const QList<Paragraph>& paragraphs, const HeadingStyle& heading,
              bool keepHistory = false)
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
    for (qsizetype i = 0; i < paragraphs.size(); ++i) {
        const auto& paragraph = paragraphs.at(i);
        if (i > 0) {
            cursor.insertBlock(QTextBlockFormat{}, QTextCharFormat{});
        }
        auto baseFormat = regularFormat(paragraph.style, heading);
        for (const auto& run : paragraph.runs) {
            auto format = baseFormat;
            format.setFontWeight(run.bold ? QFont::Bold : QFont::Normal);
            format.setFontItalic(run.italic);
            if (run.highlight) {
                format.setProperty(Highlight, true);
                format.setForeground(QColor("#245678"));
            }
            cursor.insertText(run.text, format);
        }
        setStyle(cursor.block(), paragraph.style, heading);
        if (!paragraph.wordStyleId.isEmpty()) {
            auto format = cursor.blockFormat();
            format.setProperty(WordStyle, paragraph.wordStyleId);
            cursor.setBlockFormat(format);
        }
        if (paragraph.pageBreak) {
            setPageBreak(cursor, true);
        }
    }
    if (paragraphs.isEmpty()) {
        setStyle(cursor.block(), Style::Body, heading);
    }
    cursor.endEditBlock();
    if (!keepHistory) {
        document.clearUndoRedoStacks();
    }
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

QString blockContent(const QTextBlock& block)
{
    QString result;
    for (const auto& run : runsOf(block)) {
        QString text = escapedText(run.text);
        if (run.bold) {
            text = QStringLiteral("\\textbf{") + text + u'}';
        }
        if (run.italic) {
            text = QStringLiteral("\\textit{") + text + u'}';
        }
        if (run.highlight) {
            text = QStringLiteral("\\ArchiveHighlight{") + text + u'}';
        }
        result += text;
    }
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
        if (depth >= 3) {
            return false;
        }
        flush();
        Run nested = format;
        if (input.startsWith(u"\\textbf{")) {
            nested.bold = true;
            input = input.sliced(8);
        } else if (input.startsWith(u"\\textit{")) {
            nested.italic = true;
            input = input.sliced(8);
        } else if (input.startsWith(u"\\ArchiveHighlight{")) {
            nested.highlight = true;
            input = input.sliced(18);
        } else {
            return false;
        }
        if (!readRuns(input, runs, nested, depth + 1)) {
            return false;
        }
    }
    return false;
}

std::optional<QList<Paragraph>> readBody(QStringView body)
{
    QList<Paragraph> paragraphs;
    const QString listStart = listBoundary(QLatin1StringView("\\begin"));
    const QString listEnd = listBoundary(QLatin1StringView("\\end"));
    bool inList = false;
    bool pendingBreak = false;
    for (auto line : body.split(u'\n')) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(u'%')) {
            continue;
        }
        if (line == u"\\newpage" && !pendingBreak && !paragraphs.isEmpty()) {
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
            paragraphs.append(Paragraph{Style::Body, {}, std::exchange(pendingBreak, false)});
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
        paragraphs.append(paragraph);
    }
    return inList || pendingBreak ? std::nullopt : std::optional{paragraphs};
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
        result.append({fragment.text(), format.fontWeight() >= QFont::Bold, format.fontItalic(), format.boolProperty(Highlight)});
    }
    return result;
}

void loadParagraphs(QTextDocument& document, const QList<Paragraph>& paragraphs)
{
    populate(document, paragraphs, {});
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

bool hasPageBreak(const QTextBlock& block)
{
    return block.blockFormat().pageBreakPolicy().testFlag(QTextFormat::PageBreak_AlwaysBefore);
}

void setPageBreak(QTextCursor cursor, bool enabled)
{
    cursor.clearSelection();
    auto format = cursor.blockFormat();
    auto policy = format.pageBreakPolicy();
    if (policy.testFlag(QTextFormat::PageBreak_AlwaysBefore) != enabled) {
        policy.setFlag(QTextFormat::PageBreak_AlwaysBefore, enabled);
        format.setPageBreakPolicy(policy);
        const auto style = styleOf(cursor.block());
        setParagraphTopMargin(format, style, regularFormat(style, headingStyle(*cursor.document())));
        cursor.setBlockFormat(format);
    }
}

QTextCursor insertPageBreak(QTextCursor cursor)
{
    cursor.setPosition(cursor.selectionStart());
    cursor.beginEditBlock();
    const bool createsBlankParagraph = cursor.atBlockStart()
        && (cursor.atStart() || hasPageBreak(cursor.block()));
    const auto previous = cursor.block();
    if (!cursor.atBlockStart() || createsBlankParagraph) {
        cursor.insertBlock();
    }
    if (createsBlankParagraph) {
        applyStyle(QTextCursor(previous), Style::Body);
    }
    setPageBreak(cursor, true);
    cursor.endEditBlock();
    return cursor;
}

QTextCharFormat previewFormat(Style style, const HeadingStyle& heading)
{
    return regularFormat(style, heading);
}

void applyStyle(QTextCursor cursor, Style style, const QString& wordStyleId)
{
    const auto heading = headingStyle(*cursor.document());
    const int end = cursor.hasSelection() ? cursor.selectionEnd() - 1 : cursor.position();
    cursor.beginEditBlock();
    for (auto block = cursor.document()->findBlock(cursor.selectionStart());
         block.isValid() && block.position() <= end; block = block.next()) {
        setStyle(block, style, heading);
        auto format = block.blockFormat();
        format.setProperty(WordStyle, wordStyleId);
        QTextCursor(block).setBlockFormat(format);
    }
    cursor.endEditBlock();
}

void updateHeadingStyle(QTextDocument& document, const HeadingStyle& style)
{
    QTextCursor cursor(&document);
    cursor.beginEditBlock();
    setHeadingOptions(document, style);
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (styleOf(block) == Style::Heading) {
            setStyle(block, Style::Heading, style);
        }
    }
    cursor.endEditBlock();
}

void loadPlainText(QTextDocument& document, const QString& text)
{
    QList<Paragraph> paragraphs;
    for (const auto& line : text.split(u'\n')) {
        QString content = line;
        if (content.endsWith(u'\r')) {
            content.chop(1);
        }
        paragraphs.append(Paragraph{Style::Body, {Run{content}}});
    }
    populate(document, paragraphs, {});
}

bool loadExample(QTextDocument& document)
{
    const auto source = resourceText(QStringLiteral(":/example.tex"));
    const auto paragraphs = readBody(source);
    if (source.isEmpty() || !paragraphs) {
        return false;
    }
    populate(document, *paragraphs, {});
    return true;
}

QString toLatex(const QTextDocument& document, QList<int>* paragraphLines)
{
    const auto heading = headingStyle(document);
    QString result = latexPreamble();
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        const auto style = styleOf(block);
        if (style > Style::Checklist || wordStyleOf(block) != wordStyle(style)) {
            result += builtInLatexStyles();
            break;
        }
    }
    result += QStringLiteral(
        "\\newCJKfontfamily\\ArchiveCustomHeadingFont{%1}\n"
        "\\renewcommand\\ArchiveHeadingFont{\\ArchiveCustomHeadingFont}\n"
        "\\renewcommand\\ArchiveHeadingSize{%2bp}\n\n"
        "\\begin{document}\n").arg(heading.font).arg(heading.size);

    int line = static_cast<int>(result.count(u'\n')) + 1;
    if (paragraphLines) {
        paragraphLines->clear();
    }
    bool inList = false;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        const auto style = styleOf(block);
        if (style != Style::Checklist && inList) {
            result += listBoundary(QLatin1StringView("\\end")) + u'\n';
            inList = false;
            ++line;
        }
        if (hasPageBreak(block)) {
            result += QStringLiteral("\\newpage\n");
            ++line;
        }
        if (style == Style::Checklist && !inList) {
            result += listBoundary(QLatin1StringView("\\begin")) + u'\n';
            inList = true;
            ++line;
        }
        if (paragraphLines) {
            paragraphLines->append(line);
        }
        if (style == Style::Body && block.text().isEmpty()) {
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
    return result + QStringLiteral("\\end{document}\n");
}

bool fromLatex(QTextDocument& document, QString source, bool keepHistory)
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
    if (QStringView(source).sliced(preambleEnd).startsWith(builtInLatexStyles())) {
        preambleEnd += builtInLatexStyles().size();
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
    const auto paragraphs = readBody(body);
    if (!paragraphs) {
        return false;
    }
    populate(document, *paragraphs, {match.captured(1), size}, keepHistory);
    return true;
}

}
