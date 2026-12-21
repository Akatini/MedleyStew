#include "word_note.h"
#include "document_break.h"

#include "note_styles.h"

#include <QFile>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <zip.h>

#include <utility>

namespace {

using NoteStyles::Paragraph;
using NoteStyles::ParagraphLength;
using NoteStyles::LengthUnit;
using NoteStyles::LineRule;
using NoteStyles::IndentKind;
using NoteStyles::Run;
using NoteStyles::Style;
using Parts = QMap<QString, QByteArray>;

constexpr auto WordNs = u"http://schemas.openxmlformats.org/wordprocessingml/2006/main";
constexpr auto DocumentPart = u"word/document.xml";
constexpr auto SourceParagraph = QTextFormat::UserProperty + 20;
constexpr qsizetype PackageLimit = 64 * 1024 * 1024;

QString message(const char* text)
{
    return QObject::tr(text);
}

using ZipArchive = std::unique_ptr<zip_t, decltype(&zip_discard)>;
using ZipSource = std::unique_ptr<zip_source_t, decltype(&zip_source_free)>;

ZipArchive openZip(const QByteArray& bytes, int flags, ZipSource& source)
{
    if (bytes.isEmpty() || bytes.size() > PackageLimit) {
        return {nullptr, zip_discard};
    }
    source.reset(zip_source_buffer_create(bytes.constData(), bytes.size(), 0, nullptr));
    auto* archive = source ? zip_open_from_source(source.get(), flags, nullptr) : nullptr;
    if (archive) {
        zip_source_keep(source.get());
    }
    return {archive, zip_discard};
}

QByteArray readPart(zip_t* archive, const char* name)
{
    zip_stat_t stat{};
    if (!archive || zip_stat(archive, name, 0, &stat) != 0 || stat.size > PackageLimit) {
        return {};
    }
    const std::unique_ptr<zip_file_t, decltype(&zip_fclose)> file(zip_fopen_index(archive, stat.index, 0), zip_fclose);
    if (!file) {
        return {};
    }
    QByteArray part(stat.size, Qt::Uninitialized);
    qsizetype offset = 0;
    while (offset < part.size()) {
        const auto count = zip_fread(file.get(), part.data() + offset, part.size() - offset);
        if (count <= 0) {
            return {};
        }
        offset += count;
    }
    return part;
}

QByteArray writeZip(const QByteArray& original, const Parts& changes)
{
    ZipSource source(nullptr, zip_source_free);
    auto archive = openZip(original, 0, source);
    if (!archive) {
        return {};
    }
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        const auto name = it.key().toUtf8();
        const auto index = zip_name_locate(archive.get(), name.constData(), 0);
        ZipSource contents(zip_source_buffer(archive.get(), it->constData(), it->size(), 0), zip_source_free);
        if (index < 0 || !contents || zip_file_replace(archive.get(), index, contents.get(), 0) != 0) {
            return {};
        }
        contents.release();
    }
    if (zip_close(archive.get()) != 0) {
        return {};
    }
    archive.release();

    zip_stat_t stat{};
    if (zip_source_stat(source.get(), &stat) != 0 || stat.size > PackageLimit ||
        zip_source_open(source.get()) != 0) {
        return {};
    }
    QByteArray bytes(stat.size, Qt::Uninitialized);
    const auto size = zip_source_read(source.get(), bytes.data(), bytes.size());
    zip_source_close(source.get());
    return size == bytes.size() ? bytes : QByteArray{};
}

QByteArray quickStyles(const QByteArray& bytes, const QSet<QString>& used)
{
    QString source = QString::fromUtf8(bytes);
    QXmlStreamReader xml(source);
    QList<QPair<qsizetype, qsizetype>> edits;
    if (!xml.readNextStartElement() || xml.name() != u"styles") {
        return {};
    }
    while (xml.readNextStartElement()) {
        const auto id = xml.attributes().value(WordNs, u"styleId").toString();
        if (xml.name() != u"style" || xml.namespaceUri() != WordNs || !used.contains(id)) {
            const bool unusedPreset = xml.name() == u"style" && id.startsWith(u"Archive")
                && xml.attributes().value(WordNs, u"customStyle") == u"1";
            const auto start = source.lastIndexOf(u'<', xml.characterOffset() - 1);
            xml.skipCurrentElement();
            if (unusedPreset) {
                edits.append({start, xml.characterOffset() - start});
            }
            continue;
        }
        bool listed = false;
        qsizetype insert = -1;
        while (xml.readNextStartElement()) {
            if (xml.name() == u"qFormat") {
                listed = true;
            } else if (insert < 0 && (xml.name() == u"rsid" || xml.name() == u"pPr" || xml.name() == u"rPr")) {
                insert = source.lastIndexOf(u'<', xml.characterOffset() - 1);
            }
            xml.skipCurrentElement();
        }
        if (!listed) {
            edits.append({insert < 0 ? source.lastIndexOf(u'<', xml.characterOffset() - 1) : insert, 0});
        }
    }
    if (xml.hasError()) {
        return {};
    }
    for (auto it = edits.crbegin(); it != edits.crend(); ++it) {
        source.replace(it->first, it->second, it->second == 0 ? QStringLiteral("<w:qFormat/>") : QString{});
    }
    return source.toUtf8();
}

bool element(const QXmlStreamReader& xml, QStringView name)
{
    return xml.namespaceUri() == WordNs && xml.name() == name;
}

QString value(const QXmlStreamReader& xml)
{
    return xml.attributes().value(WordNs, u"val").toString();
}

bool enabled(const QXmlStreamReader& xml)
{
    const auto flag = value(xml);
    return flag != u"0" && flag != u"false" && flag != u"off";
}

struct WordStyle {
    QString id;
    QString canonicalId;
    Style style;
};

QString canonicalBuiltInName(QString name)
{
    name = name.simplified();
    if (name == u"正文") return QStringLiteral("Normal");
    if (name == u"无间隔") return QStringLiteral("NoSpacing");
    if (name == u"标题") return QStringLiteral("Title");
    if (name == u"副标题") return QStringLiteral("Subtitle");
    if (name == u"引用") return QStringLiteral("Quote");
    if (name == u"明显引用") return QStringLiteral("IntenseQuote");
    if (name == u"列表段落") return QStringLiteral("ListParagraph");
    if (name.startsWith(u"标题")) return QStringLiteral("Heading") + name.sliced(2).trimmed();
    name.remove(u' ');
    const auto normalized = name.toLower();
    for (int i = 0; i <= int(Style::ListParagraph); ++i) {
        const auto id = NoteStyles::builtInWordStyle(static_cast<Style>(i));
        if (!id.isEmpty() && id.toLower() == normalized) {
            return id;
        }
    }
    return {};
}

QList<WordStyle> readStyles(const QByteArray& bytes)
{
    QXmlStreamReader xml(bytes);
    if (!xml.readNextStartElement() || !element(xml, u"styles")) {
        return {};
    }
    QList<WordStyle> result;
    while (xml.readNextStartElement()) {
        if (!element(xml, u"style") || xml.attributes().value(WordNs, u"type") != u"paragraph") {
            xml.skipCurrentElement();
            continue;
        }
        const auto id = xml.attributes().value(WordNs, u"styleId").toString();
        const auto custom = xml.attributes().value(WordNs, u"customStyle").toString();
        QString name;
        while (xml.readNextStartElement()) {
            if (element(xml, u"name")) {
                name = value(xml);
            }
            xml.skipCurrentElement();
        }
        auto canonical = id;
        auto style = NoteStyles::fromWordStyle(id);
        if (custom == u"1" || custom == u"true" || custom == u"on") {
            if (!style || !id.startsWith(u"Archive")) {
                continue;
            }
        } else if (!style) {
            canonical = canonicalBuiltInName(name);
            style = NoteStyles::fromWordStyle(canonical);
        }
        if (style) {
            result.append({id, canonical, *style});
        }
    }
    return xml.hasError() ? QList<WordStyle>{} : result;
}

struct TextNode {
    Run run;
    qsizetype start;
    qsizetype end;
    bool preservesWhitespace;
};

struct SourceBlock {
    Paragraph paragraph;
    QList<TextNode> textNodes;
    bool protectedContent = false;
    bool unmappedFormat = false;
    qsizetype stylePosition = 0;
    qsizetype styleLength = 0;
    bool hasParagraphProperties = false;
    QString styleTag;
    bool knownStyle = true;
};

struct ManualPageBreak {
    qsizetype runOffset;
    qsizetype textNodeOffset;
};

void readRun(QXmlStreamReader& xml, const QString& source, SourceBlock& block, QList<ManualPageBreak>& breaks)
{
    Run format;
    while (xml.readNextStartElement()) {
        if (element(xml, u"rPr")) {
            while (xml.readNextStartElement()) {
                if (element(xml, u"b")) {
                    format.bold = enabled(xml);
                } else if (element(xml, u"i")) {
                    format.italic = enabled(xml);
                } else if (element(xml, u"color")) {
                    format.highlight = value(xml).compare(QStringLiteral("245678"), Qt::CaseInsensitive) == 0;
                    block.unmappedFormat |= !format.highlight;
                } else {
                    block.unmappedFormat = true;
                }
                xml.skipCurrentElement();
            }
        } else if (element(xml, u"t")) {
            const auto start = xml.characterOffset();
            const bool preserve = xml.attributes().value(u"http://www.w3.org/XML/1998/namespace", u"space") == u"preserve";
            auto run = format;
            run.text = xml.readElementText();
            const auto end = xml.characterOffset();
            const auto close = source.lastIndexOf(u'<', end - 1);
            if (close >= start && QStringView(source).sliced(close).startsWith(u"</")) {
                block.textNodes.append({run, start, close, preserve});
            }
            block.paragraph.runs.append(run);
        } else if (element(xml, u"br") && xml.attributes().value(WordNs, u"type") == u"page") {
            breaks.append({block.paragraph.runs.size(), block.textNodes.size()});
            xml.skipCurrentElement();
        } else if (element(xml, u"lastRenderedPageBreak")) {
            xml.skipCurrentElement();
        } else {
            block.protectedContent = true;
            if (element(xml, u"tab") || element(xml, u"br")) {
                auto run = format;
                run.text = element(xml, u"tab") ? QChar(u'\t') : QChar(QChar::LineSeparator);
                block.paragraph.runs.append(run);
            }
            xml.skipCurrentElement();
        }
    }
}

SourceBlock readParagraph(QXmlStreamReader& xml, const QString& source, const QList<WordStyle>& styles,
                          QList<ManualPageBreak>& breaks)
{
    SourceBlock block;
    block.stylePosition = xml.characterOffset();
    const auto prefix = xml.prefix().toString();
    block.styleTag = prefix.isEmpty() ? QStringLiteral("pStyle") : prefix + QStringLiteral(":pStyle");
    QString style;
    bool numbered = false;
    bool levelZero = true;
    while (xml.readNextStartElement()) {
        if (element(xml, u"pPr")) {
            block.hasParagraphProperties = true;
            block.stylePosition = xml.characterOffset();
            while (xml.readNextStartElement()) {
                if (element(xml, u"pStyle")) {
                    style = value(xml);
                    const auto openingEnd = xml.characterOffset();
                    block.stylePosition = source.lastIndexOf(u'<', openingEnd - 1);
                    xml.skipCurrentElement();
                    block.styleLength = xml.characterOffset() - block.stylePosition;
                    continue;
                } else if (element(xml, u"pageBreakBefore")) {
                    block.paragraph.pageBreak = enabled(xml);
                } else if (element(xml, u"numPr")) {
                    while (xml.readNextStartElement()) {
                        if (element(xml, u"numId")) {
                            numbered = value(xml).toInt() > 0;
                        } else if (element(xml, u"ilvl")) {
                            levelZero = value(xml) == u"0";
                        }
                        xml.skipCurrentElement();
                    }
                    continue;
                } else {
                    block.unmappedFormat = true;
                }
                xml.skipCurrentElement();
            }
        } else if (element(xml, u"r")) {
            readRun(xml, source, block, breaks);
        } else {
            block.protectedContent = true;
            xml.skipCurrentElement();
        }
    }
    std::optional<Style> mappedStyle;
    for (const auto& candidate : styles) {
        if (candidate.id == style) {
            mappedStyle = candidate.style;
            block.paragraph.wordStyleId = candidate.canonicalId;
            break;
        }
    }
    block.unmappedFormat |= !style.isEmpty() && !mappedStyle;
    block.knownStyle = style.isEmpty() || mappedStyle.has_value();
    block.paragraph.style = mappedStyle.value_or(Style::Body);
    if (block.paragraph.style == Style::Checklist && (!numbered || !levelZero)) {
        block.unmappedFormat = true;
        block.paragraph.style = Style::Body;
    } else if (numbered && block.paragraph.style != Style::Checklist) {
        block.unmappedFormat = true;
    }
    return block;
}

void appendParagraph(QList<SourceBlock>& blocks, SourceBlock block, const QList<ManualPageBreak>& breaks,
                     bool& pendingBreak)
{
    if (breaks.isEmpty()) {
        block.paragraph.pageBreak |= std::exchange(pendingBreak, false);
        blocks.append(std::move(block));
        return;
    }

    pendingBreak |= block.paragraph.pageBreak;
    ManualPageBreak start{0, 0};
    const auto appendSegment = [&](ManualPageBreak end) {
        // A split segment can replace its own text nodes but shares the original Word paragraph style.
        SourceBlock segment = block;
        segment.knownStyle = false;
        segment.paragraph.pageBreak = std::exchange(pendingBreak, false);
        segment.paragraph.runs = block.paragraph.runs.sliced(start.runOffset, end.runOffset - start.runOffset);
        segment.textNodes = block.textNodes.sliced(start.textNodeOffset, end.textNodeOffset - start.textNodeOffset);
        if (segment.paragraph.runs.isEmpty()) {
            segment.paragraph.style = Style::Body;
            segment.paragraph.wordStyleId.clear();
        }
        blocks.append(std::move(segment));
    };
    for (const auto& next : breaks) {
        if (next.runOffset > start.runOffset || pendingBreak || blocks.isEmpty()) {
            appendSegment(next);
        }
        start = next;
        pendingBreak = true;
    }
    if (start.runOffset < block.paragraph.runs.size()) {
        appendSegment({block.paragraph.runs.size(), block.textNodes.size()});
    }
}

bool readDocument(const QString& source, QList<SourceBlock>& blocks, bool& unmapped, const QList<WordStyle>& styles)
{
    QXmlStreamReader xml(source);
    while (!xml.atEnd() && !xml.isStartElement()) {
        if (xml.readNext() == QXmlStreamReader::DTD) {
            return false;
        }
    }
    if (!element(xml, u"document") || !xml.readNextStartElement() || !element(xml, u"body")) {
        return false;
    }
    bool pendingBreak = false;
    while (xml.readNextStartElement()) {
        if (element(xml, u"p")) {
            QList<ManualPageBreak> breaks;
            auto block = readParagraph(xml, source, styles, breaks);
            unmapped |= block.unmappedFormat || block.protectedContent;
            appendParagraph(blocks, std::move(block), breaks, pendingBreak);
        } else {
            unmapped |= !element(xml, u"sectPr");
            xml.skipCurrentElement();
        }
    }
    while (!xml.atEnd()) {
        xml.readNext();
    }
    if (pendingBreak) {
        SourceBlock tail;
        tail.paragraph.pageBreak = true;
        tail.knownStyle = false;
        blocks.append(std::move(tail));
    }
    return !xml.hasError() && !blocks.isEmpty();
}

QList<Run> combineRuns(QList<Run> runs)
{
    QList<Run> combined;
    for (auto& run : runs) {
        if (run.text.isEmpty()) {
            continue;
        }
        if (!combined.isEmpty()) {
            auto& last = combined.last();
            if (last.bold == run.bold && last.italic == run.italic && last.highlight == run.highlight) {
                last.text += run.text;
                continue;
            }
        }
        combined.append(std::move(run));
    }
    return combined;
}

QString joinedText(const QList<Run>& runs)
{
    QString text;
    for (const auto& run : runs) {
        text += run.text;
    }
    return text;
}

QString xmlText(const QString& text)
{
    QString escaped;
    QXmlStreamWriter writer(&escaped);
    writer.writeCharacters(text);
    return writer.hasError() ? QString{} : escaped;
}

struct Replacement {
    qsizetype start;
    qsizetype length;
    QString contents;
};

bool compareParagraph(const QTextBlock& edited, const SourceBlock& source, QList<Replacement>& changes)
{
    const auto runs = combineRuns(NoteStyles::runsOf(edited));
    const auto original = combineRuns(source.paragraph.runs);
    if (runs == original) {
        return true;
    }
    if (source.protectedContent || source.textNodes.size() != source.paragraph.runs.size()) {
        return false;
    }

    const auto before = joinedText(original);
    const auto after = joinedText(runs);
    qsizetype prefix = 0;
    while (prefix < qMin(before.size(), after.size()) && before.at(prefix) == after.at(prefix)) {
        ++prefix;
    }
    qsizetype suffix = 0;
    while (suffix < qMin(before.size(), after.size()) - prefix &&
           before.at(before.size() - suffix - 1) == after.at(after.size() - suffix - 1)) {
        ++suffix;
    }
    qsizetype offset = 0;
    for (qsizetype index = 0; index < source.textNodes.size(); ++index) {
        const auto& node = source.textNodes.at(index);
        const qsizetype end = offset + node.run.text.size();
        if (offset <= prefix && end >= before.size() - suffix) {
            auto expectedRuns = source.paragraph.runs;
            auto& expected = expectedRuns[index].text;
            expected = after.sliced(offset, end - offset + after.size() - before.size());
            if (combineRuns(expectedRuns) == runs) {
                const auto escaped = xmlText(expected);
                if ((!expected.isEmpty() && escaped.isEmpty()) || expected.contains(u'\t') ||
                    expected.contains(QChar::LineSeparator)) {
                    return false;
                }
                const bool edgeWhitespace = !expected.isEmpty() && (expected.front().isSpace() || expected.back().isSpace());
                if (edgeWhitespace && !node.preservesWhitespace) {
                    return false;
                }
                changes.append({node.start, node.end - node.start, escaped});
                return true;
            }
        }
        offset = end;
    }
    return false;
}

void wordValue(QXmlStreamWriter& xml, QStringView tag, const QString& value)
{
    xml.writeEmptyElement(tag.toString());
    xml.writeAttribute(QStringLiteral("w:val"), value);
}

QString exportedStyleId(const QTextBlock& block, const QMap<int, NoteStyles::StyleSettings>& styles)
{
    const int id = NoteStyles::styleIdOf(block);
    return styles.contains(id) ? QStringLiteral("MedleyStyle%1").arg(id) : NoteStyles::wordStyleOf(block);
}

QString exportedStyles(const QMap<int, NoteStyles::StyleSettings>& styles)
{
    QString result;
    QXmlStreamWriter xml(&result);
    for (auto it = styles.cbegin(); it != styles.cend(); ++it) {
        const auto& s = it.value();
        const auto& p = s.paragraph;
        const auto twips = [](qreal points) { return QString::number(qRound(points * 20)); };
        const auto length = [&](const QString& name, const QString& relativeName, ParagraphLength value, qreal extra = 0) {
            if (value.unit == LengthUnit::Lines || value.unit == LengthUnit::Characters) {
                const qreal units = value.value + extra / s.size;
                xml.writeAttribute(relativeName, QString::number(qRound(units * 100)));
            } else {
                xml.writeAttribute(name, twips(value.points(0, s.size) + extra));
            }
        };
        xml.writeStartElement(QStringLiteral("w:style"));
        xml.writeAttribute(QStringLiteral("w:type"), QStringLiteral("paragraph"));
        xml.writeAttribute(QStringLiteral("w:customStyle"), QStringLiteral("1"));
        xml.writeAttribute(QStringLiteral("w:styleId"), QStringLiteral("MedleyStyle%1").arg(it.key()));
        wordValue(xml, u"w:name", s.name);
        wordValue(xml, u"w:basedOn", QStringLiteral("Normal"));
        xml.writeEmptyElement(QStringLiteral("w:qFormat"));
        xml.writeStartElement(QStringLiteral("w:pPr"));
        xml.writeEmptyElement(QStringLiteral("w:spacing"));
        length(QStringLiteral("w:before"), QStringLiteral("w:beforeLines"), p.before);
        length(QStringLiteral("w:after"), QStringLiteral("w:afterLines"), p.after);
        xml.writeAttribute(QStringLiteral("w:line"), p.line.rule == LineRule::Multiple
            ? QString::number(qRound(p.line.value * 240)) : twips(p.line.value));
        xml.writeAttribute(QStringLiteral("w:lineRule"), p.line.rule == LineRule::Multiple ? QStringLiteral("auto")
            : p.line.rule == LineRule::AtLeast ? QStringLiteral("atLeast") : QStringLiteral("exact"));
        xml.writeEmptyElement(QStringLiteral("w:ind"));
        ParagraphLength left = p.left;
        qreal leftExtra = s.base == Style::ListParagraph ? 18 : 0;
        if (p.indentKind == IndentKind::Hanging) {
            if (left.value == 0 || left.unit == p.indent.unit) {
                left = {left.value + p.indent.value, p.indent.unit};
            } else {
                leftExtra += p.indent.points(0, s.size);
            }
        }
        length(QStringLiteral("w:left"), QStringLiteral("w:leftChars"), left, leftExtra);
        length(QStringLiteral("w:right"), QStringLiteral("w:rightChars"), p.right);
        if (p.indentKind == IndentKind::Hanging) {
            length(QStringLiteral("w:hanging"), QStringLiteral("w:hangingChars"), p.indent);
        } else {
            length(QStringLiteral("w:firstLine"), QStringLiteral("w:firstLineChars"),
                p.indentKind == IndentKind::None ? ParagraphLength{} : p.indent);
        }
        const QString alignment = s.alignment == Qt::AlignRight ? QStringLiteral("right")
            : s.alignment == Qt::AlignHCenter ? QStringLiteral("center")
            : s.alignment == Qt::AlignJustify ? QStringLiteral("both") : QStringLiteral("left");
        wordValue(xml, u"w:jc", alignment);
        xml.writeEndElement();
        xml.writeStartElement(QStringLiteral("w:rPr"));
        xml.writeEmptyElement(QStringLiteral("w:rFonts"));
        xml.writeAttribute(QStringLiteral("w:ascii"), s.latinFont);
        xml.writeAttribute(QStringLiteral("w:hAnsi"), s.latinFont);
        const QString cjk = s.chineseFont == u"SimSun" ? QStringLiteral("宋体")
            : s.chineseFont == u"SimHei" ? QStringLiteral("黑体") : QStringLiteral("楷体");
        xml.writeAttribute(QStringLiteral("w:eastAsia"), cjk);
        wordValue(xml, u"w:b", s.bold ? QStringLiteral("1") : QStringLiteral("0"));
        wordValue(xml, u"w:i", s.italic ? QStringLiteral("1") : QStringLiteral("0"));
        wordValue(xml, u"w:color", s.color.name().sliced(1).toUpper());
        wordValue(xml, u"w:sz", QString::number(qRound(s.size * 2)));
        wordValue(xml, u"w:u", s.underline ? QStringLiteral("single") : QStringLiteral("none"));
        xml.writeEndElement();
        xml.writeEndElement();
    }
    return result;
}

bool writeParagraph(QXmlStreamWriter& xml, const QTextBlock& block, const QString& number,
                    const NoteStyles::HeadingStyle& heading, const QMap<int, NoteStyles::StyleSettings>& styles)
{
    const auto style = NoteStyles::styleOf(block);
    const auto wordStyle = exportedStyleId(block, styles);
    if (wordStyle.isEmpty()) {
        return false;
    }
    xml.writeStartElement(QStringLiteral("w:p"));
    xml.writeStartElement(QStringLiteral("w:pPr"));
    wordValue(xml, u"w:pStyle", wordStyle);
    if (PageBreak::instance().isBefore(block)) {
        xml.writeEmptyElement(QStringLiteral("w:pageBreakBefore"));
    }
    if (style == Style::Checklist) {
        xml.writeStartElement(QStringLiteral("w:numPr"));
        wordValue(xml, u"w:ilvl", QStringLiteral("0"));
        wordValue(xml, u"w:numId", number);
        xml.writeEndElement();
    }
    xml.writeEndElement();
    for (const auto& run : NoteStyles::runsOf(block)) {
        xml.writeStartElement(QStringLiteral("w:r"));
        xml.writeStartElement(QStringLiteral("w:rPr"));
        if (run.bold) {
            xml.writeEmptyElement(QStringLiteral("w:b"));
        }
        if (run.italic) {
            xml.writeEmptyElement(QStringLiteral("w:i"));
        }
        if (run.highlight) {
            wordValue(xml, u"w:color", QStringLiteral("245678"));
        }
        if (style == Style::Heading && !styles.contains(NoteStyles::styleIdOf(block)) &&
            (heading.font != NoteStyles::HeadingStyle{}.font || heading.size != NoteStyles::HeadingStyle{}.size)) {
            xml.writeEmptyElement(QStringLiteral("w:rFonts"));
            xml.writeAttribute(QStringLiteral("w:eastAsia"), heading.font);
            wordValue(xml, u"w:sz", QString::number(2 * heading.size));
        }
        xml.writeEndElement();
        qsizetype start = 0;
        for (qsizetype i = 0; i <= run.text.size(); ++i) {
            if (i == run.text.size() || run.text.at(i) == QChar::LineSeparator || run.text.at(i) == u'\t') {
                xml.writeStartElement(QStringLiteral("w:t"));
                xml.writeAttribute(QStringLiteral("xml:space"), QStringLiteral("preserve"));
                xml.writeCharacters(run.text.mid(start, i - start));
                xml.writeEndElement();
                if (i < run.text.size()) {
                    xml.writeEmptyElement(run.text.at(i) == u'\t' ? QStringLiteral("w:tab") : QStringLiteral("w:br"));
                }
                start = i + 1;
            }
        }
        xml.writeEndElement();
    }
    xml.writeEndElement();
    return !xml.hasError();
}

}

struct WordNote::Package {
    QByteArray original;
    QString xml;
    QList<SourceBlock> paragraphs;
    QList<WordStyle> styles;
    bool unmapped = false;
};

WordNote::WordNote(std::unique_ptr<Package> package) : package_(std::move(package)) {}
WordNote::~WordNote() = default;

std::unique_ptr<WordNote> WordNote::open(const QByteArray& bytes, QTextDocument& document, QString& error)
{
    auto package = std::make_unique<Package>();
    ZipSource source(nullptr, zip_source_free);
    auto archive = openZip(bytes, ZIP_RDONLY, source);
    if (!archive || zip_name_locate(archive.get(), "[Content_Types].xml", 0) < 0) {
        error = message("无法读取 DOCX 文件。");
        return {};
    }
    const auto documentXml = readPart(archive.get(), "word/document.xml");
    package->styles = readStyles(readPart(archive.get(), "word/styles.xml"));
    package->xml = QString::fromUtf8(documentXml);
    if (package->xml.toUtf8() != documentXml ||
        !readDocument(package->xml, package->paragraphs, package->unmapped, package->styles)) {
        error = message("此 DOCX 的文档结构暂时无法编辑。");
        return {};
    }
    package->original = bytes;
    QList<Paragraph> paragraphs;
    for (const auto& paragraph : package->paragraphs) {
        paragraphs.append(paragraph.paragraph);
    }
    NoteStyles::loadParagraphs(document, paragraphs);
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        auto format = block.blockFormat();
        format.setProperty(SourceParagraph, block.blockNumber() + 1);
        QTextCursor(block).setBlockFormat(format);
    }
    document.clearUndoRedoStacks();
    return std::unique_ptr<WordNote>(new WordNote(std::move(package)));
}

bool WordNote::hasUnmappedContent() const
{
    return package_->unmapped;
}

bool WordNote::containsStyle(Style style) const
{
    return !styleForApplication(style).isEmpty();
}

QString WordNote::styleForApplication(Style style) const
{
    const auto preferred = NoteStyles::builtInWordStyle(style);
    QString available;
    for (const auto& candidate : package_->styles) {
        if (candidate.style == style) {
            available = candidate.canonicalId;
            if (available == preferred) {
                break;
            }
        }
    }
    return available;
}

bool WordNote::applyLatex(QTextDocument& document, const QString& source) const
{
    QList<int> links;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        links.append(block.blockFormat().intProperty(SourceParagraph));
    }
    QTextCursor edit(&document);
    edit.beginEditBlock();
    const bool applied = NoteStyles::fromLatex(document, source, true);
    if (applied && links.size() == document.blockCount()) {
        // Preserve original paragraph links for the DOCX save checks.
        for (auto block = document.begin(); block.isValid(); block = block.next()) {
            auto format = block.blockFormat();
            format.setProperty(SourceParagraph, links.at(block.blockNumber()));
            QTextCursor(block).setBlockFormat(format);
        }
    }
    edit.endEditBlock();
    return applied;
}

QByteArray WordNote::save(const QTextDocument& document, QString& error) const
{
    const auto heading = NoteStyles::headingStyle(document);
    const NoteStyles::HeadingStyle defaultHeading;
    if (!NoteStyles::documentStyles(document).isEmpty() || document.blockCount() != package_->paragraphs.size() ||
        heading.size != defaultHeading.size || heading.font != defaultHeading.font) {
        error = message("原稿保存支持现有段落的文字和已识别的内置样式。样式定义或结构有变化时，请另存为 LaTeX 或按模板导出新 DOCX。");
        return {};
    }
    QList<Replacement> changes;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        const auto& original = package_->paragraphs.at(block.blockNumber());
        const auto style = NoteStyles::styleOf(block);
        const auto canonical = NoteStyles::wordStyleOf(block);
        const auto oldCanonical = original.paragraph.wordStyleId.isEmpty()
            ? NoteStyles::wordStyle(original.paragraph.style) : original.paragraph.wordStyleId;
        bool validStyle = canonical == oldCanonical && style == original.paragraph.style;
        if (!validStyle && original.knownStyle && style != Style::Checklist && original.paragraph.style != Style::Checklist) {
            for (const auto& target : package_->styles) {
                if (target.canonicalId != canonical || target.id.startsWith(u"Archive") || target.style != style) {
                    continue;
                }
                const auto tag = original.styleTag;
                const auto prefix = tag.first(tag.size() - 6);
                QString element;
                QXmlStreamWriter styleXml(&element);
                styleXml.writeStartElement(tag);
                if (prefix.isEmpty()) {
                    styleXml.writeNamespace(QString(WordNs), QStringLiteral("w"));
                }
                styleXml.writeAttribute(prefix.isEmpty() ? QStringLiteral("w:val") : prefix + QStringLiteral("val"), target.id);
                styleXml.writeEndElement();
                auto start = original.stylePosition;
                auto length = original.styleLength;
                if (length == 0) {
                    const auto properties = prefix + QStringLiteral("pPr");
                    const bool selfClosing = start >= 2 && QStringView(package_->xml).sliced(start - 2, 2) == u"/>";
                    if (selfClosing && !original.hasParagraphProperties) {
                        break;
                    }
                    if (selfClosing) {
                        start -= 2;
                        length = 2;
                        element = u'>' + element + QStringLiteral("</%1>").arg(properties);
                    } else if (!original.hasParagraphProperties) {
                        element = u'<' + properties + u'>' + element + QStringLiteral("</%1>").arg(properties);
                    }
                }
                changes.append({start, length, element});
                validStyle = true;
                break;
            }
        }
        if (block.blockFormat().intProperty(SourceParagraph) != block.blockNumber() + 1 ||
            !validStyle ||
            PageBreak::instance().isBefore(block) != original.paragraph.pageBreak ||
            !compareParagraph(block, original, changes)) {
            error = QObject::tr("第 %1 段的修改超出了原稿往返范围。请另存为 LaTeX，或按模板导出新 DOCX。")
                .arg(block.blockNumber() + 1);
            return {};
        }
    }
    if (changes.isEmpty()) {
        return package_->original;
    }
    auto xml = package_->xml;
    for (auto it = changes.crbegin(); it != changes.crend(); ++it) {
        xml.replace(it->start, it->length, it->contents);
    }
    auto bytes = writeZip(package_->original, {{QString(DocumentPart), xml.toUtf8()}});
    if (bytes.isEmpty()) {
        error = message("无法写入 DOCX 文件。");
    }
    return bytes;
}

QByteArray WordNote::exportWithTemplate(const QTextDocument& document, QString& error)
{
    QFile templateFile(QStringLiteral(":/sample.docx"));
    if (!templateFile.open(QIODevice::ReadOnly)) {
        error = message("无法读取内置 Word 模板。");
        return {};
    }
    const auto original = templateFile.readAll();
    ZipSource source(nullptr, zip_source_free);
    auto archive = openZip(original, ZIP_RDONLY, source);
    const auto templateXml = QString::fromUtf8(readPart(archive.get(), "word/document.xml"));
    const auto start = templateXml.indexOf(QStringLiteral("<w:body>")) + 8;
    const auto end = templateXml.lastIndexOf(QStringLiteral("<w:sectPr"));
    auto numbering = readPart(archive.get(), "word/numbering.xml");
    const auto listId = NoteStyles::wordListNumbering().toUtf8();
    const auto listStart = numbering.indexOf("<w:num w:numId=\"" + listId + "\">");
    const auto listEnd = numbering.indexOf("</w:num>", listStart) + 8;
    const auto numberingEnd = numbering.lastIndexOf("</w:numbering>");
    if (start < 8 || end < start || listStart < 0 || listEnd < 8 || numberingEnd < listEnd) {
        error = message("内置 Word 模板缺少段落或编号定义。");
        return {};
    }

    QString body;
    QByteArray newLists;
    QXmlStreamWriter xml(&body);
    int listIndex = 0;
    const auto heading = NoteStyles::headingStyle(document);
    const auto documentStyles = NoteStyles::documentStyles(document);
    bool previousWasList = false;
    QSet<QString> usedStyles;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        usedStyles.insert(exportedStyleId(block, documentStyles));
        const bool isList = NoteStyles::styleOf(block) == Style::Checklist;
        if (isList && !previousWasList) {
            auto definition = numbering.mid(listStart, listEnd - listStart);
            definition.replace("w:numId=\"" + listId + "\"", "w:numId=\"" + QByteArray::number(1000 + ++listIndex) + "\"");
            newLists += definition;
        }
        if (!writeParagraph(xml, block, QString::number(1000 + listIndex), heading, documentStyles)) {
            error = message("有段落无法按 Word 模板导出。");
            return {};
        }
        previousWasList = isList;
    }
    numbering.insert(numberingEnd, newLists);
    auto styles = quickStyles(readPart(archive.get(), "word/styles.xml"), usedStyles);
    const auto styleEnd = styles.lastIndexOf("</w:styles>");
    if (styleEnd < 0) {
        error = message("无法读取内置 Word 样式表。");
        return {};
    }
    styles.insert(styleEnd, exportedStyles(documentStyles).toUtf8());
    Parts parts{
        {QString(DocumentPart), (templateXml.left(start) + body + templateXml.sliced(end)).toUtf8()},
        {QStringLiteral("word/numbering.xml"), numbering},
        {QStringLiteral("word/styles.xml"), styles},
    };
    if (!documentStyles.isEmpty() && zip_name_locate(archive.get(), "word/stylesWithEffects.xml", 0) >= 0) {
        parts.insert(QStringLiteral("word/stylesWithEffects.xml"), styles);
    }
    auto bytes = writeZip(original, parts);
    if (bytes.isEmpty()) {
        error = message("无法写入 DOCX 文件。");
    }
    return bytes;
}
