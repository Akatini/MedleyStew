#include "word_note.h"

#include "note_styles.h"

#include <QFile>
#include <QMap>
#include <QObject>
#include <QTextBlock>
#include <QTextDocument>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <zip.h>

namespace {

using NoteStyles::Paragraph;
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
};

void readRun(QXmlStreamReader& xml, const QString& source, SourceBlock& block)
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

SourceBlock readParagraph(QXmlStreamReader& xml, const QString& source)
{
    SourceBlock block;
    QString style;
    bool numbered = false;
    bool levelZero = true;
    while (xml.readNextStartElement()) {
        if (element(xml, u"pPr")) {
            while (xml.readNextStartElement()) {
                if (element(xml, u"pStyle")) {
                    style = value(xml);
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
            readRun(xml, source, block);
        } else {
            block.protectedContent = true;
            xml.skipCurrentElement();
        }
    }
    const auto mappedStyle = NoteStyles::fromWordStyle(style);
    block.unmappedFormat |= !style.isEmpty() && !mappedStyle;
    block.paragraph.style = mappedStyle.value_or(Style::Body);
    if (block.paragraph.style == Style::Checklist && (!numbered || !levelZero)) {
        block.unmappedFormat = true;
        block.paragraph.style = Style::Body;
    } else if (numbered && block.paragraph.style != Style::Checklist) {
        block.unmappedFormat = true;
    }
    return block;
}

bool readDocument(const QString& source, QList<SourceBlock>& blocks, bool& unmapped)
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
    while (xml.readNextStartElement()) {
        if (element(xml, u"p")) {
            blocks.append(readParagraph(xml, source));
            unmapped |= blocks.last().unmappedFormat || blocks.last().protectedContent;
        } else {
            unmapped |= !element(xml, u"sectPr");
            xml.skipCurrentElement();
        }
    }
    while (!xml.atEnd()) {
        xml.readNext();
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

bool writeParagraph(QXmlStreamWriter& xml, const QTextBlock& block, const QString& number, const NoteStyles::HeadingStyle& heading)
{
    const auto style = NoteStyles::styleOf(block);
    const auto wordStyle = NoteStyles::wordStyle(style);
    if (wordStyle.isEmpty()) {
        return false;
    }
    xml.writeStartElement(QStringLiteral("w:p"));
    xml.writeStartElement(QStringLiteral("w:pPr"));
    wordValue(xml, u"w:pStyle", wordStyle);
    if (NoteStyles::hasPageBreak(block)) {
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
        if (style == Style::Heading &&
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
    package->xml = QString::fromUtf8(documentXml);
    if (package->xml.toUtf8() != documentXml || !readDocument(package->xml, package->paragraphs, package->unmapped)) {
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

QByteArray WordNote::save(const QTextDocument& document, QString& error) const
{
    const auto heading = NoteStyles::headingStyle(document);
    const NoteStyles::HeadingStyle defaultHeading;
    if (document.blockCount() != package_->paragraphs.size() ||
        heading.size != defaultHeading.size || heading.font != defaultHeading.font) {
        error = message("原稿往返目前支持现有段落内的文字修改。结构或样式修改可另存为 LaTeX，或按模板导出新 DOCX。");
        return {};
    }
    QList<Replacement> changes;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        const auto& original = package_->paragraphs.at(block.blockNumber());
        if (block.blockFormat().intProperty(SourceParagraph) != block.blockNumber() + 1 ||
            NoteStyles::styleOf(block) != original.paragraph.style ||
            NoteStyles::hasPageBreak(block) != original.paragraph.pageBreak ||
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
    bool previousWasList = false;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        const bool isList = NoteStyles::styleOf(block) == Style::Checklist;
        if (isList && !previousWasList) {
            auto definition = numbering.mid(listStart, listEnd - listStart);
            definition.replace("w:numId=\"" + listId + "\"", "w:numId=\"" + QByteArray::number(1000 + ++listIndex) + "\"");
            newLists += definition;
        }
        if (!writeParagraph(xml, block, QString::number(1000 + listIndex), heading)) {
            error = message("有段落无法按 Word 模板导出。");
            return {};
        }
        previousWasList = isList;
    }
    numbering.insert(numberingEnd, newLists);
    auto bytes = writeZip(original, {
        {QString(DocumentPart), (templateXml.left(start) + body + templateXml.sliced(end)).toUtf8()},
        {QStringLiteral("word/numbering.xml"), numbering},
    });
    if (bytes.isEmpty()) {
        error = message("无法写入 DOCX 文件。");
    }
    return bytes;
}
