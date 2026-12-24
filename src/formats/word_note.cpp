#include "word_note.h"
#include "word_footer.h"
#include "word_images.h"
#include "document/document_break.h"

#include "document/footer_word.h"
#include "document/note_styles.h"
#include "document/page_header_footer.h"
#include "document/table_edit.h"
#include "document/table_styles.h"

#include <QAbstractTextDocumentLayout>
#include <QFile>
#include <QFontDatabase>
#include <QMap>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextTable>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <zip.h>

#include <algorithm>
#include <functional>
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
constexpr auto PictureLineFit = u"1296321605";
constexpr auto PictureWrapLine = u"MedleyPictureWrapLine";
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
        if (!contents || (index < 0 ? zip_file_add(archive.get(), name.constData(), contents.get(), ZIP_FL_ENC_UTF_8) < 0
                                   : zip_file_replace(archive.get(), index, contents.get(), 0) != 0)) {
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

QByteArray quickStyles(const QByteArray& bytes, const QSet<QString>& used, bool journal, bool replaceNormal)
{
    QString source = QString::fromUtf8(bytes);
    QXmlStreamReader xml(source);
    QList<QPair<qsizetype, qsizetype>> edits;
    if (!xml.readNextStartElement() || xml.name() != u"styles") {
        return {};
    }
    while (xml.readNextStartElement()) {
        const auto id = xml.attributes().value(WordNs, u"styleId").toString();
        if (replaceNormal && id == u"Normal" && xml.name() == u"style" && xml.namespaceUri() == WordNs) {
            const auto start = source.lastIndexOf(u'<', xml.characterOffset() - 1);
            xml.skipCurrentElement();
            edits.append({start, xml.characterOffset() - start});
            continue;
        }
        if (xml.name() != u"style" || xml.namespaceUri() != WordNs || !used.contains(id)) {
            const bool paragraph = xml.name() == u"style" && xml.attributes().value(WordNs, u"type") == u"paragraph";
            const bool unusedPreset = paragraph && id.startsWith(u"Archive");
            const auto start = source.lastIndexOf(u'<', xml.characterOffset() - 1);
            if (paragraph && !unusedPreset && journal) {
                if (journal && id == u"Normal") {
                    const auto tag = QStringView(source).sliced(start, xml.characterOffset() - start);
                    const auto attribute = tag.indexOf(u" w:default=\"1\"");
                    if (attribute >= 0) {
                        edits.append({start + attribute, QStringView(u" w:default=\"1\"").size()});
                    }
                }
                while (xml.readNextStartElement()) {
                    const bool quick = xml.name() == u"qFormat";
                    const auto child = source.lastIndexOf(u'<', xml.characterOffset() - 1);
                    xml.skipCurrentElement();
                    if (quick) {
                        edits.append({child, xml.characterOffset() - child});
                    }
                }
                continue;
            }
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

QColor wordColor(const QString& value)
{
    const auto text = value.trimmed();
    if (text.size() != 6) {
        return {};
    }
    const QColor color(QStringLiteral("#") + text);
    return color.isValid() ? color : QColor();
}

QColor wordHighlightColor(const QString& value)
{
    static const QMap<QString, QString> colors{
        {QStringLiteral("yellow"), QStringLiteral("#FFFF00")},
        {QStringLiteral("green"), QStringLiteral("#00FF00")},
        {QStringLiteral("cyan"), QStringLiteral("#00FFFF")},
        {QStringLiteral("magenta"), QStringLiteral("#FF00FF")},
        {QStringLiteral("blue"), QStringLiteral("#0000FF")},
        {QStringLiteral("red"), QStringLiteral("#FF0000")},
        {QStringLiteral("darkblue"), QStringLiteral("#000080")},
        {QStringLiteral("darkcyan"), QStringLiteral("#008080")},
        {QStringLiteral("darkgreen"), QStringLiteral("#008000")},
        {QStringLiteral("darkmagenta"), QStringLiteral("#800080")},
        {QStringLiteral("darkred"), QStringLiteral("#800000")},
        {QStringLiteral("darkyellow"), QStringLiteral("#808000")},
        {QStringLiteral("darkgray"), QStringLiteral("#808080")},
        {QStringLiteral("lightgray"), QStringLiteral("#C0C0C0")},
        {QStringLiteral("black"), QStringLiteral("#000000")},
        {QStringLiteral("white"), QStringLiteral("#FFFFFF")},
    };
    const auto key = value.trimmed().toLower();
    return colors.contains(key) ? QColor(colors.value(key)) : QColor();
}

struct WordStyle {
    QString id;
    QString parent;
    NoteStyles::StyleSettings settings;
    QMap<QString, QString> spacing;
    QMap<QString, QString> indent;
    QString alignment;
    QString cjk;
    QString latin;
    QString cjkTheme;
    QString latinTheme;
    QString size;
    QString color;
    std::optional<int> outline;
    std::optional<bool> bold;
    std::optional<bool> italic;
    std::optional<bool> underline;
    int localId = -1;
    bool isDefault = false;
    bool inGallery = false;
    bool isCustom = false;
    int priority = 100000;
    QString next;
};

struct ThemeFonts {
    struct Family { QString latin; QString chinese; };
    Family major;
    Family minor;

    QString resolve(const QString& key, bool chinese) const
    {
        if (!key.startsWith(u"major") && !key.startsWith(u"minor")) {
            return {};
        }
        const auto& family = key.startsWith(u"major") ? major : minor;
        return chinese ? family.chinese : family.latin;
    }
};

ThemeFonts readThemeFonts(const QByteArray& bytes)
{
    QXmlStreamReader xml(bytes);
    ThemeFonts fonts;
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement
            || (xml.name() != u"majorFont" && xml.name() != u"minorFont")) {
            continue;
        }
        auto& family = xml.name() == u"majorFont" ? fonts.major : fonts.minor;
        while (xml.readNextStartElement()) {
            const auto typeface = xml.attributes().value(u"typeface").toString();
            if (xml.name() == u"latin") family.latin = typeface;
            if (xml.name() == u"ea" && family.chinese.isEmpty()) family.chinese = typeface;
            if (xml.name() == u"font" && xml.attributes().value(u"script") == u"Hans" && family.chinese.isEmpty()) {
                family.chinese = typeface;
            }
            xml.skipCurrentElement();
        }
    }
    return fonts;
}

QMap<QString, QString> wordAttributes(const QXmlStreamReader& xml)
{
    QMap<QString, QString> result;
    for (const auto& attribute : xml.attributes()) {
        if (attribute.namespaceUri() == WordNs) {
            result.insert(attribute.name().toString(), attribute.value().toString());
        }
    }
    return result;
}

void readStyleProperties(QXmlStreamReader& xml, WordStyle& style)
{
    while (xml.readNextStartElement()) {
        if (element(xml, u"spacing")) style.spacing = wordAttributes(xml);
        if (element(xml, u"ind")) style.indent = wordAttributes(xml);
        if (element(xml, u"jc")) style.alignment = value(xml);
        if (element(xml, u"outlineLvl")) style.outline = value(xml).toInt() + 1;
        if (element(xml, u"rFonts")) {
            const auto fonts = wordAttributes(xml);
            style.cjk = fonts.value(QStringLiteral("eastAsia"));
            style.latin = fonts.value(QStringLiteral("ascii"), fonts.value(QStringLiteral("hAnsi")));
            style.cjkTheme = fonts.value(QStringLiteral("eastAsiaTheme"));
            style.latinTheme = fonts.value(QStringLiteral("asciiTheme"), fonts.value(QStringLiteral("hAnsiTheme")));
        }
        if (element(xml, u"sz")) style.size = value(xml);
        if (element(xml, u"color")) style.color = value(xml);
        if (element(xml, u"b")) style.bold = enabled(xml);
        if (element(xml, u"i")) style.italic = enabled(xml);
        if (element(xml, u"u")) style.underline = value(xml) != u"none";
        xml.skipCurrentElement();
    }
}

std::optional<ParagraphLength> readLength(const QMap<QString, QString>& attributes, const QString& absolute,
                                          const QString& relative, LengthUnit unit)
{
    bool ok = false;
    const qreal fraction = attributes.value(relative).toDouble(&ok);
    if (ok) {
        return ParagraphLength{fraction / 100, unit};
    }
    const qreal twips = attributes.value(absolute).toDouble(&ok);
    return ok ? std::optional(ParagraphLength{twips / 20}) : std::nullopt;
}

void applyWordProperties(NoteStyles::StyleSettings& settings, const WordStyle& style, const ThemeFonts& theme)
{
    const auto fontFamily = [](const QString& name) {
        if (name == u"宋体") return QStringLiteral("SimSun");
        if (name == u"黑体") return QStringLiteral("SimHei");
        if (name == u"楷体") return QStringLiteral("KaiTi");
        if (name == u"微软雅黑") return QStringLiteral("Microsoft YaHei");
        return name;
    };
    static const auto installed = QFontDatabase::families();
    const auto themeCjk = theme.resolve(style.cjkTheme, true);
    const auto themeLatin = theme.resolve(style.latinTheme, false);
    const auto cjk = fontFamily(themeCjk.isEmpty() ? style.cjk : themeCjk);
    const auto latin = fontFamily(themeLatin.isEmpty() ? style.latin : themeLatin);
    if (NoteStyles::isStyleFontName(cjk) && installed.contains(cjk, Qt::CaseInsensitive)) settings.chineseFont = cjk;
    if (NoteStyles::isStyleFontName(latin) && installed.contains(latin, Qt::CaseInsensitive)) settings.latinFont = latin;
    const qreal size = style.size.toDouble() / 2;
    if (size >= 4 && size <= 96) settings.size = size;
    const QColor color(u'#' + style.color);
    if (color.isValid()) settings.color = color;
    settings.bold = style.bold.value_or(settings.bold);
    settings.italic = style.italic.value_or(settings.italic);
    settings.underline = style.underline.value_or(settings.underline);
    settings.outlineLevel = qBound(0, style.outline.value_or(settings.outlineLevel), 9);
    if (style.outline == 10) settings.outlineLevel = 0;
    if (style.alignment == u"left" || style.alignment == u"start") settings.alignment = Qt::AlignLeft;
    if (style.alignment == u"right" || style.alignment == u"end") settings.alignment = Qt::AlignRight;
    if (style.alignment == u"center") settings.alignment = Qt::AlignHCenter;
    if (style.alignment == u"both" || style.alignment == u"distribute") settings.alignment = Qt::AlignJustify;

    auto& p = settings.paragraph;
    const auto setLength = [](ParagraphLength& target, std::optional<ParagraphLength> length) {
        if (length) {
            target = *length;
        }
    };
    setLength(p.before, readLength(style.spacing, QStringLiteral("before"), QStringLiteral("beforeLines"), LengthUnit::Lines));
    setLength(p.after, readLength(style.spacing, QStringLiteral("after"), QStringLiteral("afterLines"), LengthUnit::Lines));
    bool hasLine = false;
    const qreal line = style.spacing.value(QStringLiteral("line")).toDouble(&hasLine);
    if (hasLine) {
        const auto rule = style.spacing.value(QStringLiteral("lineRule"));
        const auto kind = rule == u"exact" ? LineRule::Exact : rule == u"atLeast" ? LineRule::AtLeast : LineRule::Multiple;
        p.line = {kind, line / (kind == LineRule::Multiple ? 240 : 20)};
    }
    const auto left = readLength(style.indent, QStringLiteral("left"), QStringLiteral("leftChars"), LengthUnit::Characters);
    setLength(p.right, readLength(style.indent, QStringLiteral("right"), QStringLiteral("rightChars"), LengthUnit::Characters));
    const auto hanging = readLength(style.indent, QStringLiteral("hanging"), QStringLiteral("hangingChars"), LengthUnit::Characters);
    const auto first = readLength(style.indent, QStringLiteral("firstLine"), QStringLiteral("firstLineChars"), LengthUnit::Characters);
    if (hanging && hanging->value > 0) {
        const auto total = left.value_or(ParagraphLength{});
        p.left = total.unit == hanging->unit ? ParagraphLength{total.value - hanging->value, total.unit}
            : ParagraphLength{total.points(0, settings.size) - hanging->points(0, settings.size)};
        p.indentKind = IndentKind::Hanging;
        p.indent = *hanging;
    } else {
        setLength(p.left, left);
        if (first || hanging) {
            const auto amount = first.value_or(ParagraphLength{});
            p.indentKind = amount.value == 0 ? IndentKind::None : amount.value > 0 ? IndentKind::FirstLine : IndentKind::Hanging;
            p.indent = {qAbs(amount.value), amount.unit};
        }
    }
}

void inheritWordLengths(QMap<QString, QString>& inherited, const QMap<QString, QString>& local,
                        std::initializer_list<std::pair<const char*, const char*>> alternatives)
{
    for (const auto& [absolute, relative] : alternatives) {
        const auto points = QString::fromLatin1(absolute);
        const auto units = QString::fromLatin1(relative);
        if (local.contains(points) || local.contains(units)) {
            inherited.remove(points);
            inherited.remove(units);
        }
    }
    for (auto it = local.cbegin(); it != local.cend(); ++it) {
        inherited.insert(it.key(), it.value());
    }
}

QList<WordStyle> readStyles(const QByteArray& bytes, const ThemeFonts& theme)
{
    QXmlStreamReader xml(bytes);
    if (!xml.readNextStartElement() || !element(xml, u"styles")) {
        return {};
    }
    QMap<QString, WordStyle> definitions;
    QStringList order;
    WordStyle defaults;
    while (xml.readNextStartElement()) {
        if (element(xml, u"docDefaults")) {
            while (xml.readNextStartElement()) {
                if (element(xml, u"rPrDefault") || element(xml, u"pPrDefault")) {
                    while (xml.readNextStartElement()) {
                        readStyleProperties(xml, defaults);
                    }
                } else {
                    xml.skipCurrentElement();
                }
            }
            continue;
        }
        if (!element(xml, u"style") || xml.attributes().value(WordNs, u"type") != u"paragraph") {
            xml.skipCurrentElement();
            continue;
        }
        WordStyle style;
        style.id = xml.attributes().value(WordNs, u"styleId").toString();
        const auto defaultFlag = xml.attributes().value(WordNs, u"default");
        style.isDefault = defaultFlag == u"1" || defaultFlag == u"true" || defaultFlag == u"on";
        const auto customFlag = xml.attributes().value(WordNs, u"customStyle");
        style.isCustom = customFlag == u"1" || customFlag == u"true" || customFlag == u"on";
        while (xml.readNextStartElement()) {
            if (element(xml, u"name")) style.settings.name = value(xml);
            if (element(xml, u"uiPriority")) {
                bool valid = false;
                const int priority = value(xml).toInt(&valid);
                if (valid && priority >= 0) {
                    style.priority = priority;
                }
            }
            if (element(xml, u"basedOn")) style.parent = value(xml);
            if (element(xml, u"next")) style.next = value(xml);
            if (element(xml, u"qFormat")) style.inGallery = enabled(xml);
            if (element(xml, u"pPr") || element(xml, u"rPr")) {
                readStyleProperties(xml, style);
            } else {
                xml.skipCurrentElement();
            }
        }
        if (!style.id.isEmpty() && !definitions.contains(style.id)) {
            order.append(style.id);
            definitions.insert(style.id, style);
        }
    }
    NoteStyles::StyleSettings baseline;
    baseline.alignment = Qt::AlignLeft;
    baseline.paragraph.indentKind = IndentKind::None;
    baseline.paragraph.indent = {};
    baseline.paragraph.after = {};
    baseline.paragraph.line = {LineRule::Multiple, 1};
    applyWordProperties(baseline, defaults, theme);
    QMap<QString, WordStyle> resolved;
    QSet<QString> resolving;
    const std::function<WordStyle(const QString&)> resolve = [&](const QString& id) {
        if (resolved.contains(id)) {
            return resolved.value(id);
        }
        const auto it = definitions.constFind(id);
        if (it == definitions.cend() || resolving.contains(id) || resolving.size() >= 64) {
            auto result = defaults;
            result.settings = baseline;
            return result;
        }
        resolving.insert(id);
        const auto inherited = resolve(it->parent);
        auto entry = it.value();
        entry.spacing = inherited.spacing;
        entry.indent = inherited.indent;
        inheritWordLengths(entry.spacing, it->spacing, {{"before", "beforeLines"}, {"after", "afterLines"}});
        if (it->indent.contains(QStringLiteral("firstLine")) || it->indent.contains(QStringLiteral("firstLineChars"))
            || it->indent.contains(QStringLiteral("hanging")) || it->indent.contains(QStringLiteral("hangingChars"))) {
            for (const auto* name : {"firstLine", "firstLineChars", "hanging", "hangingChars"}) {
                entry.indent.remove(QString::fromLatin1(name));
            }
        }
        inheritWordLengths(entry.indent, it->indent, {{"left", "leftChars"}, {"right", "rightChars"}});
        entry.settings = inherited.settings;
        entry.settings.paragraph = baseline.paragraph;
        applyWordProperties(entry.settings, entry, theme);
        entry.settings.name = (it->settings.name.isEmpty() ? id : it->settings.name).left(253);
        entry.settings.base = NoteStyles::fromWordStyle(id).value_or(Style::Body);
        if (!NoteStyles::isParagraphLayoutValid(entry.settings)) {
            entry.settings.paragraph = NoteStyles::StyleSettings{}.paragraph;
        }
        resolving.remove(id);
        resolved.insert(id, entry);
        return entry;
    };
    QList<WordStyle> result;
    for (const auto& id : order) {
        result.append(resolve(id));
    }
    std::stable_sort(result.begin(), result.end(), [](const WordStyle& a, const WordStyle& b) {
        return a.priority < b.priority;
    });
    return xml.hasError() ? QList<WordStyle>{} : result;
}

struct TextNode {
    Run run;
    qsizetype start;
    qsizetype end;
    bool preservesWhitespace;
};

struct SourceBlock {
    struct Drawing {
        DocumentImage image;
        qsizetype start;
        qsizetype end;
    };
    Paragraph paragraph;
    WordStyle directLayout;
    QList<QPair<qsizetype, qsizetype>> directLayoutTags;
    QList<TextNode> textNodes;
    QList<Drawing> drawings;
    qsizetype start = 0;
    qsizetype end = 0;
    bool protectedContent = false;
    bool unmappedFormat = false;
    qsizetype stylePosition = 0;
    qsizetype styleLength = 0;
    bool hasParagraphProperties = false;
    QString styleTag;
    bool knownStyle = true;
    bool endsSection = false;
};

struct ManualPageBreak {
    qsizetype runOffset;
    qsizetype textNodeOffset;
};

void readRun(QXmlStreamReader& xml, const QString& source, SourceBlock& block, QList<ManualPageBreak>& breaks,
             WordImageReader& images)
{
    Run format;
    bool noProof = false;
    bool embeddedImage = false;
    bool wrapLine = false;
    while (xml.readNextStartElement()) {
        if (element(xml, u"rPr")) {
            while (xml.readNextStartElement()) {
                if (element(xml, u"b")) {
                    format.inlineFormat.bold = enabled(xml);
                } else if (element(xml, u"i")) {
                    format.inlineFormat.italic = enabled(xml);
                } else if (element(xml, u"u")) {
                    format.inlineFormat.underline = value(xml).compare(u"none", Qt::CaseInsensitive) != 0;
                } else if (element(xml, u"strike")) {
                    format.inlineFormat.strike = enabled(xml);
                } else if (element(xml, u"vertAlign")) {
                    const auto alignment = value(xml);
                    if (alignment == u"superscript") {
                        format.inlineFormat.vertical = InlineOverride::Vertical::Superscript;
                    } else if (alignment == u"subscript") {
                        format.inlineFormat.vertical = InlineOverride::Vertical::Subscript;
                    } else if (alignment == u"baseline") {
                        format.inlineFormat.vertical = InlineOverride::Vertical::Normal;
                    } else {
                        block.unmappedFormat = true;
                    }
                } else if (element(xml, u"color")) {
                    const auto raw = value(xml);
                    if (raw.compare(u"auto", Qt::CaseInsensitive) != 0) {
                        const auto color = wordColor(raw);
                        if (color.isValid()) {
                            format.inlineFormat.color = color;
                        } else {
                            block.unmappedFormat = true;
                        }
                    }
                } else if (element(xml, u"highlight")) {
                    const auto raw = value(xml);
                    if (raw.compare(u"none", Qt::CaseInsensitive) != 0) {
                        const auto color = wordHighlightColor(raw);
                        if (color.isValid()) {
                            format.inlineFormat.background = color;
                        } else {
                            block.unmappedFormat = true;
                        }
                    }
                } else if (element(xml, u"shd")) {
                    const auto fill = xml.attributes().value(WordNs, u"fill").toString();
                    if (!fill.isEmpty() && fill.compare(u"auto", Qt::CaseInsensitive) != 0) {
                        const auto color = wordColor(fill);
                        if (color.isValid()) {
                            format.inlineFormat.background = color;
                        } else {
                            block.unmappedFormat = true;
                        }
                    }
                } else if (element(xml, u"noProof")) {
                    noProof = true;
                } else if (element(xml, u"rStyle") && value(xml) == PictureWrapLine) {
                    wrapLine = true;
                } else if (element(xml, u"fitText") && xml.attributes().value(WordNs, u"id") == PictureLineFit) {
                    // The editor justifies this portion of the line without a direct text property.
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
        } else if (wrapLine && element(xml, u"br") && xml.attributes().value(WordNs, u"type").isEmpty()
            && block.paragraph.runs.size() == 1 && block.paragraph.runs.first().image
            && block.paragraph.runs.first().image->wrapped) {
            xml.skipCurrentElement();
        } else if (element(xml, u"drawing")) {
            const auto start = source.lastIndexOf(u'<', xml.characterOffset() - 1);
            auto image = images.readDrawing(xml);
            if (image && (!image->wrapped || std::ranges::all_of(block.paragraph.runs, [](const Run& run) {
                    return run.image && run.image->wrapped;
                }))) {
                embeddedImage = true;
                block.drawings.append({*image, start, xml.characterOffset()});
                block.paragraph.runs.append(Run{{}, {}, std::move(image)});
            } else {
                block.protectedContent = true;
            }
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
    block.unmappedFormat |= noProof && !embeddedImage;
}

SourceBlock readParagraph(QXmlStreamReader& xml, const QString& source, const QList<WordStyle>& styles,
                          QList<ManualPageBreak>& breaks, WordImageReader& images)
{
    SourceBlock block;
    block.start = source.lastIndexOf(u'<', xml.characterOffset() - 1);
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
                } else if (element(xml, u"spacing") || element(xml, u"ind") || element(xml, u"jc")) {
                    const auto start = source.lastIndexOf(u'<', xml.characterOffset() - 1);
                    if (element(xml, u"spacing")) block.directLayout.spacing = wordAttributes(xml);
                    else if (element(xml, u"ind")) block.directLayout.indent = wordAttributes(xml);
                    else block.directLayout.alignment = value(xml);
                    xml.skipCurrentElement();
                    block.directLayoutTags.append({start, xml.characterOffset() - start});
                    continue;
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
                } else if (element(xml, u"sectPr")) {
                    block.endsSection = true;
                    xml.skipCurrentElement();
                    continue;
                } else {
                    block.unmappedFormat = true;
                }
                xml.skipCurrentElement();
            }
        } else if (element(xml, u"r")) {
            readRun(xml, source, block, breaks, images);
        } else {
            block.protectedContent = true;
            xml.skipCurrentElement();
        }
    }
    const WordStyle* mapped = nullptr;
    for (const auto& candidate : styles) {
        if (candidate.localId >= 0 && (candidate.id == style || (style.isEmpty() && candidate.localId == 0))) {
            mapped = &candidate;
            break;
        }
    }
    block.knownStyle = style.isEmpty() || mapped;
    block.end = xml.characterOffset();
    block.unmappedFormat |= !block.knownStyle;
    if (mapped) {
        block.paragraph.wordStyleId = mapped->id;
        block.paragraph.style = mapped->settings.base;
        block.paragraph.styleId = mapped->localId;
    }
    if (block.paragraph.style == Style::Checklist && (!numbered || !levelZero)) {
        block.paragraph.style = Style::Body;
        block.paragraph.styleId = 0;
        block.unmappedFormat = true;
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
        segment.endsSection = block.endsSection && end.runOffset >= block.paragraph.runs.size();
        if (segment.paragraph.runs.isEmpty()) {
            segment.paragraph.style = Style::Body;
            segment.paragraph.styleId = 0;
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

bool readDocument(const QString& source, QList<SourceBlock>& blocks, bool& unmapped, const QList<WordStyle>& styles,
                  WordImageReader& images, QMap<int, NoteStyles::StyleSettings>& styleLibrary, int& nextStyleId)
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
            auto block = readParagraph(xml, source, styles, breaks, images);
            const auto& layout = block.directLayout;
            if (!layout.spacing.isEmpty() || !layout.indent.isEmpty() || !layout.alignment.isEmpty()) {
                if (std::ranges::any_of(block.paragraph.runs, [](const Run& run) { return run.image.has_value(); })) {
                    auto settings = styleLibrary.value(qMax(0, block.paragraph.styleId));
                    applyWordProperties(settings, layout, {});
                    const auto found = std::find(styleLibrary.cbegin(), styleLibrary.cend(), settings);
                    if (found != styleLibrary.cend()) {
                        block.paragraph.styleId = found.key();
                    } else if (nextStyleId < 356 && NoteStyles::isParagraphLayoutValid(settings)) {
                        block.paragraph.styleId = nextStyleId++;
                        styleLibrary.insert(block.paragraph.styleId, settings);
                    } else {
                        block.unmappedFormat = true;
                    }
                } else {
                    block.unmappedFormat = true;
                }
            }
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
        if (run.text.isEmpty() && !run.image) {
            continue;
        }
        if (!combined.isEmpty()) {
            auto& last = combined.last();
            if (!last.image && !run.image && last.inlineFormat == run.inlineFormat) {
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

QString resizeDrawing(QString drawing, const QSize& extent)
{
    static const QRegularExpression sizeTag(QStringLiteral(R"(<(?:[\w.-]+:)?(?:extent|ext)\b[^>]*>)"));
    static const QRegularExpression dimensions(QStringLiteral(R"(\b(cx|cy)\s*=\s*(['"])(\d+)\2)"));
    QList<Replacement> replacements;
    for (const auto& tag : sizeTag.globalMatch(drawing)) {
        for (const auto& dimension : dimensions.globalMatch(tag.captured())) {
            replacements.append({tag.capturedStart() + dimension.capturedStart(3), dimension.capturedLength(3),
                QString::number(dimension.captured(1) == u"cx" ? extent.width() : extent.height())});
        }
    }
    for (auto it = replacements.crbegin(); it != replacements.crend(); ++it) {
        drawing.replace(it->start, it->length, it->contents);
    }
    return drawing;
}

bool compareParagraph(const QTextBlock& edited, const SourceBlock& source, QStringView originalXml, QList<Replacement>& changes)
{
    const auto runs = combineRuns(NoteStyles::runsOf(edited));
    const auto original = combineRuns(source.paragraph.runs);
    if (runs == original) {
        return true;
    }
    if (!source.drawings.isEmpty() && runs.size() == original.size()) {
        auto resized = original;
        QList<Replacement> pictures;
        for (qsizetype i = 0; i < runs.size(); ++i) {
            if (!runs.at(i).image || !original.at(i).image) {
                continue;
            }
            const auto& before = *original.at(i).image;
            const auto& after = *runs.at(i).image;
            if (before.path != after.path || before.extent == after.extent || after.extent.isEmpty()
                || before.wrapped != after.wrapped || before.spacing != after.spacing
                || (before.wrapped && before.alignment != after.alignment)) {
                continue;
            }
            const auto drawing = std::find_if(source.drawings.cbegin(), source.drawings.cend(), [&](const auto& candidate) {
                return candidate.image.path == before.path;
            });
            if (drawing == source.drawings.cend()) {
                return false;
            }
            const auto xml = originalXml.sliced(drawing->start, drawing->end - drawing->start).toString();
            pictures.append({drawing->start, drawing->end - drawing->start, resizeDrawing(xml, after.extent)});
            resized[i].image = after;
        }
        if (resized == runs) {
            changes.append(pictures);
            return true;
        }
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

QString exportedStyleId(int id, bool replaceNormal)
{
    return replaceNormal && id == 0 ? QStringLiteral("Normal") : QStringLiteral("MedleyStyle%1").arg(id);
}

QString exportedStyleId(const QTextBlock& block, const QMap<int, NoteStyles::StyleSettings>& styles, bool replaceNormal)
{
    const int id = NoteStyles::styleIdOf(block);
    return styles.contains(id) ? exportedStyleId(id, replaceNormal) : NoteStyles::wordStyleOf(block);
}

QString exportedFollowingStyleId(int id, const NoteStyles::StyleSettings& settings,
    const QMap<int, NoteStyles::StyleSettings>& styles, bool replaceNormal, int firstStyleId)
{
    const int next = NoteStyles::followingStyleId(id, settings, styles, firstStyleId);
    return styles.contains(next) ? exportedStyleId(next, replaceNormal) : NoteStyles::wordStyle(Style(next));
}

QString exportedStyles(const QTextDocument& document, const QMap<int, NoteStyles::StyleSettings>& styles,
    bool journal, bool replaceNormal, int firstStyleId)
{
    QString result;
    QXmlStreamWriter xml(&result);
    int priority = 0;
    for (const int id : NoteStyles::styleOrder(document, styles)) {
        const auto& s = styles[id];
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
        const bool nativeBody = replaceNormal && id == 0;
        if (!nativeBody) {
            xml.writeAttribute(QStringLiteral("w:customStyle"), QStringLiteral("1"));
        }
        xml.writeAttribute(QStringLiteral("w:styleId"), exportedStyleId(id, replaceNormal));
        if (journal && id == 0) {
            xml.writeAttribute(QStringLiteral("w:default"), QStringLiteral("1"));
        }
        wordValue(xml, u"w:name", NoteStyles::styleDisplayName(id, s, journal));
        if (!journal) {
            wordValue(xml, u"w:basedOn", QStringLiteral("Normal"));
        }
        const auto next = exportedFollowingStyleId(id, s, styles, replaceNormal, firstStyleId);
        if (!next.isEmpty() && (s.nextStyleId != NoteStyles::StyleSettings::AutomaticNextStyle
            || next != exportedStyleId(id, replaceNormal))) {
            wordValue(xml, u"w:next", next);
        }
        wordValue(xml, u"w:uiPriority", QString::number(priority++));
        xml.writeEmptyElement(QStringLiteral("w:qFormat"));
        xml.writeStartElement(QStringLiteral("w:pPr"));
        if (s.outlineLevel > 0) {
            xml.writeEmptyElement(QStringLiteral("w:keepNext"));
        }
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
        if (s.outlineLevel > 0) {
            wordValue(xml, u"w:outlineLvl", QString::number(s.outlineLevel - 1));
        }
        xml.writeEndElement();
        xml.writeStartElement(QStringLiteral("w:rPr"));
        xml.writeEmptyElement(QStringLiteral("w:rFonts"));
        xml.writeAttribute(QStringLiteral("w:ascii"), s.latinFont);
        xml.writeAttribute(QStringLiteral("w:hAnsi"), s.latinFont);
        xml.writeAttribute(QStringLiteral("w:eastAsia"), s.chineseFont);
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

struct PictureLineText {
    int start;
    int width;
};

std::optional<PictureLineText> pictureLineText(const QTextBlock& block, const Run& text, int position)
{
    if (!block.blockFormat().alignment().testFlag(Qt::AlignJustify) || !block.layout()) return {};
    const auto paragraph = block.text();
    const int picture = position + int(text.text.size());
    if (picture + 1 >= paragraph.size() || paragraph.at(picture) != QChar::ObjectReplacementCharacter) return {};
    const auto line = block.layout()->lineForTextPosition(picture);
    if (!line.isValid()) return {};
    const int start = line.textStart();
    if (start <= position || line.textLength() != picture - start + 1
        || line.width() - line.naturalTextWidth() < 1) return {};
    const auto word = QStringView(paragraph).sliced(start - 1, picture - start + 1);
    const auto asciiWord = [](QChar c) { return c.unicode() < 128 && c.isLetterOrNumber(); };
    if (!std::ranges::all_of(word, asciiWord)) return {};
    // Leave room for Word's different glyph and page width rounding.
    const int width = qRound((line.cursorToX(picture) - line.cursorToX(start)) * 15) - 20;
    return width > 0 ? std::optional{PictureLineText{start - position, width}} : std::nullopt;
}

bool writeParagraph(QXmlStreamWriter& xml, const QTextBlock& block, const QString& number,
                    const NoteStyles::HeadingStyle& heading, const QMap<int, NoteStyles::StyleSettings>& styles,
                    bool replaceNormal, WordImageWriter& images, const QString& styleOverride = {},
                    const std::function<void(QXmlStreamWriter&)>& paragraphPropertiesExtra = {})
{
    const auto style = NoteStyles::styleOf(block);
    const auto wordStyle = styleOverride.isEmpty() ? exportedStyleId(block, styles, replaceNormal) : styleOverride;
    if (wordStyle.isEmpty()) {
        return false;
    }
    xml.writeStartElement(QStringLiteral("w:p"));
    if (!styleOverride.isEmpty()) {
        xml.writeNamespace(QString(WordNs), QStringLiteral("w"));
    }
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
    const auto runs = NoteStyles::runsOf(block);
    const auto paragraph = block.blockFormat();
    const auto standalone = DocumentImage::standalone(block);
    if (std::ranges::any_of(runs, [](const Run& run) { return run.image && !run.image->wrapped; })) {
        // Word clips inline pictures when their line inherits an exact height.
        const auto heightType = paragraph.lineHeightType();
        const int minimum = heightType == QTextBlockFormat::MinimumHeight || heightType == QTextBlockFormat::FixedHeight
            ? qRound(paragraph.lineHeight() * 15) : 0;
        xml.writeEmptyElement(QStringLiteral("w:spacing"));
        xml.writeAttribute(QStringLiteral("w:line"), QString::number(minimum));
        xml.writeAttribute(QStringLiteral("w:lineRule"), QStringLiteral("atLeast"));
        if (standalone && standalone->spacing > 0) {
            const int gap = standalone->independent ? 0 : standalone->spacing * 20;
            xml.writeAttribute(QStringLiteral("w:before"), QString::number(qRound(paragraph.topMargin() * 15) + gap));
            xml.writeAttribute(QStringLiteral("w:after"), QString::number(qRound(paragraph.bottomMargin() * 15) + gap));
        }
    }
    const bool standaloneLayout = paragraph.boolProperty(DocumentImage::LegacyLayout) || (standalone && standalone->independent);
    if (standaloneLayout) {
        xml.writeEmptyElement(QStringLiteral("w:ind"));
        xml.writeAttribute(QStringLiteral("w:firstLine"), QStringLiteral("0"));
        xml.writeAttribute(QStringLiteral("w:firstLineChars"), QStringLiteral("0"));
    }
    if (standaloneLayout || DocumentImage::paragraphAlignment(block)) {
        const auto alignment = paragraph.alignment();
        wordValue(xml, u"w:jc", alignment.testFlag(Qt::AlignLeft) ? QStringLiteral("left")
            : alignment.testFlag(Qt::AlignRight) ? QStringLiteral("right") : QStringLiteral("center"));
    }
    if (paragraphPropertiesExtra) {
        paragraphPropertiesExtra(xml);
    }
    xml.writeEndElement();
    const auto writeTextRun = [&](const Run& run, QStringView text, int fitWidth = 0) {
        xml.writeStartElement(QStringLiteral("w:r"));
        xml.writeStartElement(QStringLiteral("w:rPr"));
        const auto& inlineFormat = run.inlineFormat;
        if (inlineFormat.bold) {
            if (*inlineFormat.bold) xml.writeEmptyElement(QStringLiteral("w:b"));
            else wordValue(xml, u"w:b", QStringLiteral("0"));
        }
        if (inlineFormat.italic) {
            if (*inlineFormat.italic) xml.writeEmptyElement(QStringLiteral("w:i"));
            else wordValue(xml, u"w:i", QStringLiteral("0"));
        }
        if (inlineFormat.underline) {
            wordValue(xml, u"w:u", *inlineFormat.underline ? QStringLiteral("single") : QStringLiteral("none"));
        }
        if (inlineFormat.strike) {
            if (*inlineFormat.strike) xml.writeEmptyElement(QStringLiteral("w:strike"));
            else wordValue(xml, u"w:strike", QStringLiteral("0"));
        }
        if (inlineFormat.vertical == InlineOverride::Vertical::Superscript) {
            wordValue(xml, u"w:vertAlign", QStringLiteral("superscript"));
        } else if (inlineFormat.vertical == InlineOverride::Vertical::Subscript) {
            wordValue(xml, u"w:vertAlign", QStringLiteral("subscript"));
        } else if (inlineFormat.vertical == InlineOverride::Vertical::Normal) {
            wordValue(xml, u"w:vertAlign", QStringLiteral("baseline"));
        }
        if (inlineFormat.color.isValid()) {
            wordValue(xml, u"w:color", inlineFormat.color.name(QColor::HexRgb).mid(1).toUpper());
        }
        if (inlineFormat.background.isValid()) {
            xml.writeEmptyElement(QStringLiteral("w:shd"));
            xml.writeAttribute(QStringLiteral("w:val"), QStringLiteral("clear"));
            xml.writeAttribute(QStringLiteral("w:color"), QStringLiteral("auto"));
            xml.writeAttribute(QStringLiteral("w:fill"), inlineFormat.background.name(QColor::HexRgb).mid(1).toUpper());
        }
        if (fitWidth > 0) {
            xml.writeEmptyElement(QStringLiteral("w:fitText"));
            xml.writeAttribute(QStringLiteral("w:val"), QString::number(fitWidth));
            xml.writeAttribute(QStringLiteral("w:id"), QStringView(PictureLineFit));
        }
        if (style == Style::Heading && !styles.contains(NoteStyles::styleIdOf(block)) &&
            (heading.font != NoteStyles::HeadingStyle{}.font || heading.size != NoteStyles::HeadingStyle{}.size)) {
            xml.writeEmptyElement(QStringLiteral("w:rFonts"));
            xml.writeAttribute(QStringLiteral("w:eastAsia"), heading.font);
            wordValue(xml, u"w:sz", QString::number(2 * heading.size));
        }
        xml.writeEndElement();
        qsizetype start = 0;
        for (qsizetype i = 0; i <= text.size(); ++i) {
            if (i == text.size() || text.at(i) == QChar::LineSeparator || text.at(i) == u'\t') {
                xml.writeStartElement(QStringLiteral("w:t"));
                xml.writeAttribute(QStringLiteral("xml:space"), QStringLiteral("preserve"));
                xml.writeCharacters(text.mid(start, i - start));
                xml.writeEndElement();
                if (i < text.size()) {
                    xml.writeEmptyElement(text.at(i) == u'\t' ? QStringLiteral("w:tab") : QStringLiteral("w:br"));
                }
                start = i + 1;
            }
        }
        xml.writeEndElement();
    };
    int position = 0;
    for (qsizetype i = 0; i < runs.size(); ++i) {
        const auto& run = runs.at(i);
        if (run.image) {
            xml.writeStartElement(QStringLiteral("w:r"));
            if (!images.write(xml, *run.image)) return false;
            xml.writeEndElement();
            const auto* layout = block.layout();
            if (run.image->wrapped && position == 0 && styleOverride.isEmpty() && layout
                && layout->lineCount() > 1 && layout->lineAt(0).textLength() == 1) {
                // Keep the same empty anchor line when an unbreakable word starts next to the float.
                xml.writeStartElement(QStringLiteral("w:r"));
                xml.writeStartElement(QStringLiteral("w:rPr"));
                wordValue(xml, u"w:rStyle", QString(PictureWrapLine));
                xml.writeEndElement();
                xml.writeEmptyElement(QStringLiteral("w:br"));
                xml.writeEndElement();
            }
            ++position;
            continue;
        }
        const auto next = i + 1 < runs.size() ? runs.at(i + 1).image : std::nullopt;
        const QStringView text(run.text);
        if (next && !next->wrapped && styleOverride.isEmpty()) {
            if (const auto fit = pictureLineText(block, run, position)) {
                writeTextRun(run, text.first(fit->start));
                writeTextRun(run, text.sliced(fit->start), fit->width);
                position += text.size();
                continue;
            }
        }
        writeTextRun(run, text);
        position += text.size();
    }
    xml.writeEndElement();
    return !xml.hasError();
}

bool writeTable(QXmlStreamWriter& xml, const QTextTable& table,
                const QMap<int, NoteStyles::StyleSettings>& styles, bool replaceNormal)
{
    const auto* document = table.document();
    if (!document) return false;
    const TableData data = TableStyles::content(table);
    if (data.rows <= 0 || data.columns <= 0) return false;
    const auto style = TableStyles::style(*document,
        data.styleId > 0 ? data.styleId : TableStyles::defaultStyleId(*document));
    const int headerRows = qBound(0, data.headerRows, data.rows);
    QList<qreal> weights = data.columnWidths;
    if (weights.size() != data.columns) weights = QList<qreal>(data.columns, 1.0);
    qreal totalWeight = 0;
    for (qreal& weight : weights) {
        if (!(weight > 0)) weight = 1.0;
        totalWeight += weight;
    }
    const auto page = NoteStyles::pageLayout();
    const qreal totalTwips = qMax(1000.0, (page.width - 2 * page.margin) * 20.0);
    QList<int> columnTwips;
    for (qreal weight : weights) columnTwips.append(qMax(100, qRound(weight / totalWeight * totalTwips)));
    QMap<QPair<int, int>, const TableCellData*> topLeft;
    for (const auto& cell : data.cells) topLeft.insert({cell.row, cell.column}, &cell);
    const auto covering = [&](int row, int column) -> const TableCellData* {
        for (const auto& cell : data.cells) {
            if (row >= cell.row && row < cell.row + cell.rowSpan
                && column >= cell.column && column < cell.column + cell.columnSpan) {
                return &cell;
            }
        }
        return nullptr;
    };
    const auto writeBorder = [&](const QString& tag, qreal width, const QColor& color) {
        xml.writeEmptyElement(QStringLiteral("w:") + tag);
        if (width > 0 && color.isValid()) {
            xml.writeAttribute(QStringLiteral("w:val"), QStringLiteral("single"));
            xml.writeAttribute(QStringLiteral("w:sz"), QString::number(qBound(2, qRound(width * 8), 96)));
            xml.writeAttribute(QStringLiteral("w:space"), QStringLiteral("0"));
            xml.writeAttribute(QStringLiteral("w:color"), color.name(QColor::HexRgb).mid(1).toUpper());
        } else {
            xml.writeAttribute(QStringLiteral("w:val"), QStringLiteral("none"));
            xml.writeAttribute(QStringLiteral("w:sz"), QStringLiteral("0"));
            xml.writeAttribute(QStringLiteral("w:space"), QStringLiteral("0"));
            xml.writeAttribute(QStringLiteral("w:color"), QStringLiteral("auto"));
        }
    };
    const auto writeShading = [&](const QColor& color) {
        if (!color.isValid()) return;
        xml.writeEmptyElement(QStringLiteral("w:shd"));
        xml.writeAttribute(QStringLiteral("w:val"), QStringLiteral("clear"));
        xml.writeAttribute(QStringLiteral("w:color"), QStringLiteral("auto"));
        xml.writeAttribute(QStringLiteral("w:fill"), color.name(QColor::HexRgb).mid(1).toUpper());
    };
    xml.writeStartElement(QStringLiteral("w:tbl"));
    xml.writeStartElement(QStringLiteral("w:tblPr"));
    xml.writeEmptyElement(QStringLiteral("w:tblW"));
    xml.writeAttribute(QStringLiteral("w:w"), QStringLiteral("5000"));
    xml.writeAttribute(QStringLiteral("w:type"), QStringLiteral("pct"));
    xml.writeStartElement(QStringLiteral("w:tblBorders"));
    writeBorder(QStringLiteral("top"), style.outerBorder, style.outerColor);
    writeBorder(QStringLiteral("left"), style.innerVertical > 0 ? style.outerBorder : 0, style.outerColor);
    writeBorder(QStringLiteral("bottom"), style.outerBorder, style.outerColor);
    writeBorder(QStringLiteral("right"), style.innerVertical > 0 ? style.outerBorder : 0, style.outerColor);
    writeBorder(QStringLiteral("insideH"), style.innerHorizontal, style.innerHorizontalColor);
    writeBorder(QStringLiteral("insideV"), style.innerVertical, style.innerVerticalColor);
    xml.writeEndElement();
    xml.writeEmptyElement(QStringLiteral("w:tblLayout"));
    xml.writeAttribute(QStringLiteral("w:type"), QStringLiteral("fixed"));
    xml.writeStartElement(QStringLiteral("w:tblCellMar"));
    for (const auto* side : {"top", "left", "bottom", "right"}) {
        xml.writeEmptyElement(QStringLiteral("w:") + QString::fromLatin1(side));
        xml.writeAttribute(QStringLiteral("w:w"), QString::number(qRound(style.padding * 20)));
        xml.writeAttribute(QStringLiteral("w:type"), QStringLiteral("dxa"));
    }
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeStartElement(QStringLiteral("w:tblGrid"));
    for (int twips : columnTwips) {
        xml.writeEmptyElement(QStringLiteral("w:gridCol"));
        xml.writeAttribute(QStringLiteral("w:w"), QString::number(twips));
    }
    xml.writeEndElement();
    const auto writeInlineRun = [&](const TableRun& run) {
        xml.writeStartElement(QStringLiteral("w:r"));
        xml.writeStartElement(QStringLiteral("w:rPr"));
        const auto& f = run.inlineFormat;
        if (f.bold) {
            if (*f.bold) xml.writeEmptyElement(QStringLiteral("w:b"));
            else wordValue(xml, u"w:b", QStringLiteral("0"));
        }
        if (f.italic) {
            if (*f.italic) xml.writeEmptyElement(QStringLiteral("w:i"));
            else wordValue(xml, u"w:i", QStringLiteral("0"));
        }
        if (f.underline) {
            wordValue(xml, u"w:u", *f.underline ? QStringLiteral("single") : QStringLiteral("none"));
        }
        if (f.strike) {
            if (*f.strike) xml.writeEmptyElement(QStringLiteral("w:strike"));
            else wordValue(xml, u"w:strike", QStringLiteral("0"));
        }
        if (f.vertical == InlineOverride::Vertical::Superscript) wordValue(xml, u"w:vertAlign", QStringLiteral("superscript"));
        else if (f.vertical == InlineOverride::Vertical::Subscript) wordValue(xml, u"w:vertAlign", QStringLiteral("subscript"));
        else if (f.vertical == InlineOverride::Vertical::Normal) wordValue(xml, u"w:vertAlign", QStringLiteral("baseline"));
        if (f.color.isValid()) wordValue(xml, u"w:color", f.color.name(QColor::HexRgb).mid(1).toUpper());
        if (f.background.isValid()) {
            xml.writeEmptyElement(QStringLiteral("w:shd"));
            xml.writeAttribute(QStringLiteral("w:val"), QStringLiteral("clear"));
            xml.writeAttribute(QStringLiteral("w:color"), QStringLiteral("auto"));
            xml.writeAttribute(QStringLiteral("w:fill"), f.background.name(QColor::HexRgb).mid(1).toUpper());
        }
        xml.writeEndElement();
        xml.writeStartElement(QStringLiteral("w:t"));
        xml.writeAttribute(QStringLiteral("xml:space"), QStringLiteral("preserve"));
        xml.writeCharacters(run.text);
        xml.writeEndElement();
        xml.writeEndElement();
    };
    for (int row = 0; row < data.rows; ++row) {
        xml.writeStartElement(QStringLiteral("w:tr"));
        if (row < headerRows) {
            xml.writeStartElement(QStringLiteral("w:trPr"));
            xml.writeEmptyElement(QStringLiteral("w:tblHeader"));
            xml.writeEndElement();
        }
        for (int column = 0; column < data.columns; ++column) {
            const auto* cell = covering(row, column);
            if (!cell) continue;
            const bool anchor = cell->row == row && cell->column == column;
            const int rowSpan = qBound(1, cell->rowSpan, data.rows - row);
            const int columnSpan = qBound(1, cell->columnSpan, data.columns - column);
            int widthTwips = 0;
            for (int c = 0; c < columnSpan && column + c < columnTwips.size(); ++c) widthTwips += columnTwips.at(column + c);
            xml.writeStartElement(QStringLiteral("w:tc"));
            xml.writeStartElement(QStringLiteral("w:tcPr"));
            xml.writeEmptyElement(QStringLiteral("w:tcW"));
            xml.writeAttribute(QStringLiteral("w:w"), QString::number(widthTwips));
            xml.writeAttribute(QStringLiteral("w:type"), QStringLiteral("dxa"));
            if (columnSpan > 1) wordValue(xml, u"w:gridSpan", QString::number(columnSpan));
            if (rowSpan > 1) {
                xml.writeEmptyElement(QStringLiteral("w:vMerge"));
                if (anchor) xml.writeAttribute(QStringLiteral("w:val"), QStringLiteral("restart"));
            }
            if (anchor && row < headerRows && row + rowSpan == headerRows && style.headerBorder > 0) {
                xml.writeStartElement(QStringLiteral("w:tcBorders"));
                writeBorder(QStringLiteral("bottom"), style.headerBorder, style.headerColor);
                xml.writeEndElement();
            }
            if (anchor) {
                if (row < headerRows && style.headerBackground.isValid()) {
                    writeShading(style.headerBackground);
                } else if (row >= headerRows && style.bandedBackground.isValid() && ((row - headerRows) % 2 == 1)) {
                    writeShading(style.bandedBackground);
                }
            }
            xml.writeEndElement();
            if (anchor) {
                const int defaultParagraph = row < headerRows ? style.headerParagraphStyleId : style.bodyParagraphStyleId;
                const auto paragraphs = cell->paragraphs.isEmpty() ? QList<TableParagraph>{TableParagraph{}} : cell->paragraphs;
                for (const auto& paragraph : paragraphs) {
                    const int styleId = paragraph.paragraphStyleId >= 0 ? paragraph.paragraphStyleId : defaultParagraph;
                    xml.writeStartElement(QStringLiteral("w:p"));
                    xml.writeStartElement(QStringLiteral("w:pPr"));
                    const QString wordStyle = styles.contains(styleId)
                        ? exportedStyleId(styleId, replaceNormal)
                        : (styleId == int(NoteStyles::Style::TableHeader) ? QStringLiteral("MedleyTableHeader")
                           : styleId == int(NoteStyles::Style::TableBody) ? QStringLiteral("MedleyTableBody") : QStringLiteral("Normal"));
                    wordValue(xml, u"w:pStyle", wordStyle);
                    xml.writeEndElement();
                    for (const auto& run : paragraph.runs) writeInlineRun(run);
                    xml.writeEndElement();
                }
            }
            xml.writeEndElement();
        }
        xml.writeEndElement();
    }
    xml.writeEndElement();
    return !xml.hasError();
}

struct WordSectionRefs {
    QString defaultHeader;
    QString firstHeader;
    QString evenHeader;
    QString defaultFooter;
    QString firstFooter;
    QString evenFooter;
};

QString wordNumberFormat(PageHeaderFooter::NumberFormat format)
{
    switch (format) {
    case PageHeaderFooter::NumberFormat::Arabic: return QStringLiteral("decimal");
    case PageHeaderFooter::NumberFormat::LowerRoman: return QStringLiteral("lowerRoman");
    case PageHeaderFooter::NumberFormat::UpperRoman: return QStringLiteral("upperRoman");
    }
    return QStringLiteral("decimal");
}

void writeFooterRunProperties(QXmlStreamWriter& xml)
{
    xml.writeStartElement(QStringLiteral("w:rPr"));
    xml.writeEmptyElement(QStringLiteral("w:rFonts"));
    xml.writeAttribute(QStringLiteral("w:ascii"), QStringLiteral("Times New Roman"));
    xml.writeAttribute(QStringLiteral("w:hAnsi"), QStringLiteral("Times New Roman"));
    xml.writeAttribute(QStringLiteral("w:eastAsia"), QStringLiteral("SimSun"));
    wordValue(xml, u"w:sz", QStringLiteral("21"));
    wordValue(xml, u"w:szCs", QStringLiteral("21"));
    xml.writeEndElement();
}

void writeFooterTextRun(QXmlStreamWriter& xml, const QString& text)
{
    if (text.isEmpty()) return;
    xml.writeStartElement(QStringLiteral("w:r"));
    writeFooterRunProperties(xml);
    xml.writeStartElement(QStringLiteral("w:t"));
    xml.writeAttribute(QStringLiteral("xml:space"), QStringLiteral("preserve"));
    xml.writeCharacters(text);
    xml.writeEndElement();
    xml.writeEndElement();
}

void writeFooterField(QXmlStreamWriter& xml, const FooterWord::Item& field);

void writeFooterItems(QXmlStreamWriter& xml, const FooterWord::Items& items)
{
    for (const auto& item : items) {
        if (item.kind == FooterWord::Item::Kind::Text) {
            writeFooterTextRun(xml, item.text);
        } else {
            writeFooterField(xml, item);
        }
    }
}

void writeFooterField(QXmlStreamWriter& xml, const FooterWord::Item& field)
{
    const auto fldChar = [&](const QString& type) {
        xml.writeStartElement(QStringLiteral("w:r"));
        writeFooterRunProperties(xml);
        xml.writeEmptyElement(QStringLiteral("w:fldChar"));
        xml.writeAttribute(QStringLiteral("w:fldCharType"), type);
        xml.writeEndElement();
    };
    fldChar(QStringLiteral("begin"));
    for (const auto& part : field.instruction) {
        if (part.kind == FooterWord::Item::Kind::Text) {
            if (part.text.isEmpty()) continue;
            xml.writeStartElement(QStringLiteral("w:r"));
            writeFooterRunProperties(xml);
            xml.writeStartElement(QStringLiteral("w:instrText"));
            xml.writeAttribute(QStringLiteral("xml:space"), QStringLiteral("preserve"));
            xml.writeCharacters(part.text);
            xml.writeEndElement();
            xml.writeEndElement();
        } else {
            writeFooterField(xml, part);
        }
    }
    fldChar(QStringLiteral("separate"));
    if (!field.text.isEmpty()) writeFooterTextRun(xml, field.text);
    fldChar(QStringLiteral("end"));
}

QString footerItemsKey(const FooterWord::Items& items)
{
    QString key;
    for (const auto& item : items) {
        if (item.kind == FooterWord::Item::Kind::Text) {
            key += QStringLiteral("T%1:%2;").arg(item.text.size()).arg(item.text);
        } else {
            key += QStringLiteral("F%1:%2").arg(item.text.size()).arg(item.text);
            key += footerItemsKey(item.instruction);
            key += u';';
        }
    }
    return key;
}

QString footerPlanKey(const FooterWord::VariantPlan& plan)
{
    return footerItemsKey(plan.left) + u'|' + footerItemsKey(plan.middle) + u'|' + footerItemsKey(plan.right);
}

QByteArray partXml(const FooterWord::VariantPlan& plan, PageHeaderFooter::Slot slot,
    const FooterExpression::LineStyle& style)
{
    const bool header = slot == PageHeaderFooter::Slot::Header;
    QString result;
    QXmlStreamWriter xml(&result);
    xml.writeStartDocument();
    xml.writeStartElement(header ? QStringLiteral("w:hdr") : QStringLiteral("w:ftr"));
    xml.writeNamespace(QString(WordNs), QStringLiteral("w"));
    xml.writeStartElement(QStringLiteral("w:p"));
    xml.writeStartElement(QStringLiteral("w:pPr"));
    wordValue(xml, u"w:pStyle", header ? QStringLiteral("Header") : QStringLiteral("Footer"));
    if (style.top.enabled || style.bottom.enabled) {
        xml.writeStartElement(QStringLiteral("w:pBdr"));
        const auto writeBorder = [&](const QString& element, const FooterExpression::BorderLine& border) {
            if (!border.enabled) return;
            QString color = border.color;
            if (color.startsWith(u'#')) color.remove(0, 1);
            color = color.toUpper();
            if (color.size() != 6) color = QStringLiteral("000000");
            const int size = qBound(2, qRound(border.width * 8.0), 96);
            xml.writeEmptyElement(element);
            xml.writeAttribute(QStringLiteral("w:val"), QStringLiteral("single"));
            xml.writeAttribute(QStringLiteral("w:sz"), QString::number(size));
            xml.writeAttribute(QStringLiteral("w:space"), QStringLiteral("2"));
            xml.writeAttribute(QStringLiteral("w:color"), color);
        };
        writeBorder(QStringLiteral("w:top"), style.top);
        writeBorder(QStringLiteral("w:bottom"), style.bottom);
        xml.writeEndElement();
    }
    xml.writeStartElement(QStringLiteral("w:tabs"));
    xml.writeEmptyElement(QStringLiteral("w:tab"));
    xml.writeAttribute(QStringLiteral("w:val"), QStringLiteral("center"));
    xml.writeAttribute(QStringLiteral("w:pos"), QStringLiteral("4513"));
    xml.writeEmptyElement(QStringLiteral("w:tab"));
    xml.writeAttribute(QStringLiteral("w:val"), QStringLiteral("right"));
    xml.writeAttribute(QStringLiteral("w:pos"), QStringLiteral("9026"));
    xml.writeEndElement();
    xml.writeEmptyElement(QStringLiteral("w:spacing"));
    xml.writeAttribute(QStringLiteral("w:after"), QStringLiteral("0"));
    xml.writeAttribute(QStringLiteral("w:line"), QStringLiteral("240"));
    xml.writeAttribute(QStringLiteral("w:lineRule"), QStringLiteral("auto"));
    xml.writeEmptyElement(QStringLiteral("w:ind"));
    xml.writeAttribute(QStringLiteral("w:left"), QStringLiteral("0"));
    xml.writeAttribute(QStringLiteral("w:right"), QStringLiteral("0"));
    xml.writeAttribute(QStringLiteral("w:firstLine"), QStringLiteral("0"));
    wordValue(xml, u"w:jc", QStringLiteral("left"));
    xml.writeEndElement();
    writeFooterItems(xml, plan.left);
    xml.writeStartElement(QStringLiteral("w:r"));
    writeFooterRunProperties(xml);
    xml.writeEmptyElement(QStringLiteral("w:tab"));
    xml.writeEndElement();
    writeFooterItems(xml, plan.middle);
    xml.writeStartElement(QStringLiteral("w:r"));
    writeFooterRunProperties(xml);
    xml.writeEmptyElement(QStringLiteral("w:tab"));
    xml.writeEndElement();
    writeFooterItems(xml, plan.right);
    xml.writeEndElement();
    xml.writeEndElement();
    return result.toUtf8();
}

void writeSectionReferences(QXmlStreamWriter& xml, const QString& elementName,
    const QString& defaultId, const QString& firstId, const QString& evenId,
    bool titlePage, bool writeEven)
{
    const auto writeRef = [&](const QString& type, const QString& id) {
        if (id.isEmpty()) return;
        xml.writeEmptyElement(elementName);
        xml.writeAttribute(QStringLiteral("w:type"), type);
        xml.writeAttribute(QStringLiteral("r:id"), id);
    };
    if (!defaultId.isEmpty()) writeRef(QStringLiteral("default"), defaultId);
    if (titlePage && !firstId.isEmpty()) writeRef(QStringLiteral("first"), firstId);
    if (writeEven && !evenId.isEmpty()) writeRef(QStringLiteral("even"), evenId);
}

void writeSectionProperties(QXmlStreamWriter& xml, const PageHeaderFooter::Section& section,
    const WordSectionRefs& refs, bool titlePage, bool writeEven)
{
    xml.writeStartElement(QStringLiteral("w:sectPr"));
    writeSectionReferences(xml, QStringLiteral("w:headerReference"),
        refs.defaultHeader, refs.firstHeader, refs.evenHeader, titlePage, writeEven);
    writeSectionReferences(xml, QStringLiteral("w:footerReference"),
        refs.defaultFooter, refs.firstFooter, refs.evenFooter, titlePage, writeEven);
    xml.writeEmptyElement(QStringLiteral("w:pgSz"));
    xml.writeAttribute(QStringLiteral("w:w"), QStringLiteral("11906"));
    xml.writeAttribute(QStringLiteral("w:h"), QStringLiteral("16838"));
    xml.writeEmptyElement(QStringLiteral("w:pgMar"));
    xml.writeAttribute(QStringLiteral("w:top"), QStringLiteral("1440"));
    xml.writeAttribute(QStringLiteral("w:right"), QStringLiteral("1440"));
    xml.writeAttribute(QStringLiteral("w:bottom"), QStringLiteral("1440"));
    xml.writeAttribute(QStringLiteral("w:left"), QStringLiteral("1440"));
    xml.writeAttribute(QStringLiteral("w:header"), QStringLiteral("720"));
    xml.writeAttribute(QStringLiteral("w:footer"), QStringLiteral("720"));
    xml.writeAttribute(QStringLiteral("w:gutter"), QStringLiteral("0"));
    xml.writeEmptyElement(QStringLiteral("w:pgNumType"));
    xml.writeAttribute(QStringLiteral("w:fmt"), wordNumberFormat(section.numbering.format));
    if (section.numbering.start > 0) {
        xml.writeAttribute(QStringLiteral("w:start"), QString::number(section.numbering.start));
    }
    xml.writeEmptyElement(QStringLiteral("w:cols"));
    xml.writeAttribute(QStringLiteral("w:space"), QStringLiteral("720"));
    if (titlePage) {
        xml.writeEmptyElement(QStringLiteral("w:titlePg"));
    }
    xml.writeEndElement();
}

}

struct WordNote::Package {
    QByteArray original;
    QString xml;
    QList<SourceBlock> paragraphs;
    QList<WordStyle> styles;
    QMap<int, NoteStyles::StyleSettings> styleLibrary;
    QSet<int> galleryStyles;
    ProjectFiles images;
    bool unmapped = false;
    PageHeaderFooter::FooterScript originalHeaderScript;
    PageHeaderFooter::FooterScript originalFooterScript;
    QList<PageHeaderFooter::Section> originalSections;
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
    const auto theme = readThemeFonts(readPart(archive.get(), "word/theme/theme1.xml"));
    package->styles = readStyles(readPart(archive.get(), "word/styles.xml"), theme);
    auto defaultStyle = std::find_if(package->styles.begin(), package->styles.end(), [](const WordStyle& style) {
        return style.isDefault;
    });
    if (defaultStyle == package->styles.end()) {
        defaultStyle = std::find_if(package->styles.begin(), package->styles.end(), [](const WordStyle& style) {
            return style.id == u"Normal";
        });
    }
    if (defaultStyle == package->styles.end()) {
        WordStyle fallback;
        fallback.settings.name = QObject::tr("正文");
        defaultStyle = package->styles.insert(package->styles.begin(), fallback);
    }
    defaultStyle->localId = 0;
    int nextStyleId = 100;
    QMap<QString, int> wordStyleIds;
    for (auto& style : package->styles) {
        if (style.localId != 0) {
            if (nextStyleId >= 355 || style.id.size() > 253) {
                continue;
            }
            style.localId = nextStyleId++;
        }
        wordStyleIds.insert(style.id, style.localId);
    }
    for (auto& style : package->styles) {
        if (style.localId < 0) continue;
        if (const auto next = wordStyleIds.constFind(style.next); !style.next.isEmpty() && next != wordStyleIds.cend()) {
            style.settings.nextStyleId = next.value() == style.localId ? NoteStyles::StyleSettings::SameNextStyle : next.value();
        }
        style.settings.sourceWordId = style.id.left(253);
        package->styleLibrary.insert(style.localId, style.settings);
        if (style.inGallery || style.isCustom || style.localId == 0) {
            package->galleryStyles.insert(style.localId);
        }
    }
    package->xml = QString::fromUtf8(documentXml);
    const auto relationships = readPart(archive.get(), "word/_rels/document.xml.rels");
    const auto settingsXml = readPart(archive.get(), "word/settings.xml");
    WordImageReader images(relationships, [&](const QString& part) {
        return readPart(archive.get(), part.toUtf8().constData());
    });
    if (package->xml.toUtf8() != documentXml ||
        !readDocument(package->xml, package->paragraphs, package->unmapped, package->styles,
            images, package->styleLibrary, nextStyleId)) {
        error = message("此 DOCX 的文档结构暂时无法编辑。");
        return {};
    }
    package->original = bytes;
    package->images = images.resources();
    QList<Paragraph> paragraphs;
    for (const auto& paragraph : package->paragraphs) {
        paragraphs.append(paragraph.paragraph);
        package->galleryStyles.insert(paragraph.paragraph.styleId);
    }
    NoteStyles::loadParagraphs(document, paragraphs, package->styleLibrary, images.previews());
    const auto readPagePart = [&](const QString& part) {
        return readPart(archive.get(), part.toUtf8().constData());
    };
    QString footerError;
    const auto parsedFooters = WordFooter::parse(PageHeaderFooter::Slot::Footer,
        documentXml, settingsXml, relationships, readPagePart, footerError);
    QString headerError;
    const auto parsedHeaders = WordFooter::parse(PageHeaderFooter::Slot::Header,
        documentXml, settingsXml, relationships, readPagePart, headerError);
    const WordFooter::Parsed* sectionSource = parsedFooters ? &*parsedFooters : (parsedHeaders ? &*parsedHeaders : nullptr);
    bool sectionsRestored = false;
    if (sectionSource && !sectionSource->sections.isEmpty()) {
        QList<int> boundaries;
        for (qsizetype index = 0; index < package->paragraphs.size(); ++index) {
            if (package->paragraphs.at(index).endsSection) boundaries.append(int(index));
        }
        bool valid = boundaries.size() == sectionSource->sections.size() - 1
            && document.blockCount() == package->paragraphs.size();
        for (const int boundary : boundaries) {
            if (boundary + 1 >= document.blockCount()) valid = false;
        }
        for (const auto& sectionInfo : sectionSource->sections) {
            if (!sectionInfo.supported) valid = false;
        }
        if (valid) {
            auto root = PageHeaderFooter::blankSection();
            root.numbering.format = sectionSource->sections.first().format;
            root.numbering.start = sectionSource->sections.first().start;
            PageHeaderFooter::setSection(document, 0, root);
            int sectionIndex = 0;
            for (const int boundary : boundaries) {
                const auto block = document.findBlockByNumber(boundary + 1);
                SectionBreak::instance().setBefore(QTextCursor(block), true);
                ++sectionIndex;
                auto sectionSetup = PageHeaderFooter::blankSection();
                sectionSetup.numbering.format = sectionSource->sections.at(sectionIndex).format;
                sectionSetup.numbering.start = sectionSource->sections.at(sectionIndex).start;
                PageHeaderFooter::setSection(document, sectionIndex, sectionSetup);
            }
            sectionsRestored = true;
        }
    }
    if (!sectionsRestored) {
        PageHeaderFooter::setSection(document, 0, PageHeaderFooter::blankSection());
        package->unmapped = true;
    } else {
        const auto restoreScript = [&](PageHeaderFooter::Slot slot,
            const std::optional<WordFooter::Parsed>& parsed, QString& output) {
            output.clear();
            if (!parsed) return false;
            const auto metadata = WordFooter::readMetadata(slot, settingsXml);
            if (metadata && !metadata->fingerprint.isEmpty()
                && metadata->fingerprint == parsed->fingerprint()
                && PageHeaderFooter::validateScript(PageHeaderFooter::FooterScript{metadata->expression}).isEmpty()) {
                output = metadata->expression;
                return true;
            }
            if (const auto converted = WordFooter::expression(*parsed)) {
                output = *converted;
                return true;
            }
            return false;
        };
        QString footerText, headerText;
        const bool haveFooter = restoreScript(PageHeaderFooter::Slot::Footer, parsedFooters, footerText);
        const bool haveHeader = restoreScript(PageHeaderFooter::Slot::Header, parsedHeaders, headerText);
        if (!haveFooter || !haveHeader) package->unmapped = true;
        auto root = PageHeaderFooter::section(document, 0);
        root.footer.expression = haveFooter ? footerText : QString{};
        root.header.expression = haveHeader ? headerText : QString{};
        PageHeaderFooter::setSection(document, 0, root);
    }
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        auto format = block.blockFormat();
        format.setProperty(SourceParagraph, block.blockNumber() + 1);
        QTextCursor(block).setBlockFormat(format);
    }
    package->originalSections = PageHeaderFooter::sections(document);
    package->originalHeaderScript = PageHeaderFooter::headerScript(document);
    package->originalFooterScript = PageHeaderFooter::footerScript(document);
    document.clearUndoRedoStacks();
    return std::unique_ptr<WordNote>(new WordNote(std::move(package)));
}

bool WordNote::hasUnmappedContent() const
{
    return package_->unmapped;
}

bool WordNote::isGalleryStyle(int id) const
{
    return !package_->styleLibrary.contains(id) || package_->galleryStyles.contains(id);
}

const QByteArray& WordNote::originalBytes() const
{
    return package_->original;
}

const ProjectFiles& WordNote::imageResources() const
{
    return package_->images;
}

QList<int> WordNote::paragraphLinks(const QTextDocument& document) const
{
    QList<int> links;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        links.append(block.blockFormat().intProperty(SourceParagraph));
    }
    return links;
}

void WordNote::restoreParagraphLinks(QTextDocument& document, const QList<int>& links) const
{
    if (links.size() != document.blockCount()) {
        return;
    }
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        auto format = block.blockFormat();
        format.setProperty(SourceParagraph, links.at(block.blockNumber()));
        QTextCursor(block).setBlockFormat(format);
    }
}

bool WordNote::canPreservePageSetup(const QTextDocument& document) const
{
    if (PageHeaderFooter::sectionCount(document) != package_->originalSections.size()) return false;
    if (PageHeaderFooter::headerScript(document) != package_->originalHeaderScript) return false;
    if (PageHeaderFooter::footerScript(document) != package_->originalFooterScript) return false;
    return PageHeaderFooter::sections(document) == package_->originalSections;
}

void WordNote::clearParagraphLink(QTextCursor cursor)
{
    auto format = cursor.blockFormat();
    format.clearProperty(SourceParagraph);
    cursor.setBlockFormat(format);
}

bool WordNote::applyLatex(QTextDocument& document, const QString& source, const ProjectFiles& resources) const
{
    const auto links = paragraphLinks(document);
    QTextCursor edit(&document);
    edit.beginEditBlock();
    const bool applied = NoteStyles::fromLatex(document, source, true, nullptr, resources);
    if (applied) {
        restoreParagraphLinks(document, links);
    }
    edit.endEditBlock();
    return applied;
}

QByteArray WordNote::save(const QTextDocument& document, QString& error, const ProjectFiles& resources) const
{
    if (!canPreservePageSetup(document)) {
        error = message("页眉页脚或分节的改动请保存为 .medley，或使用“按模板导出 DOCX”。");
        return {};
    }
    const auto heading = NoteStyles::headingStyle(document);
    const NoteStyles::HeadingStyle defaultHeading;
    const auto currentStyles = NoteStyles::documentStyles(document);
    const bool emptyBody = package_->paragraphs.isEmpty() && document.isEmpty();
    if (heading.size != defaultHeading.size || heading.font != defaultHeading.font) {
        error = message("按原稿导出支持现有段落的文字和样式引用。段落结构的改动可以保存在 .medley 文档中。");
        return {};
    }
    for (auto it = package_->styleLibrary.cbegin(); it != package_->styleLibrary.cend(); ++it) {
        auto originalStyle = it.value();
        const auto current = currentStyles.constFind(it.key());
        if (current != currentStyles.cend() && current->nextStyleId == NoteStyles::StyleSettings::AutomaticNextStyle) {
            // Older Medley files kept the original Word rule only in the attached DOCX.
            originalStyle.nextStyleId = NoteStyles::StyleSettings::AutomaticNextStyle;
        }
        if (current == currentStyles.cend() || current.value() != originalStyle) {
            error = message("样式定义的改动可以保存在 .medley 文档中。导出新样式请使用按模板导出。");
            return {};
        }
    }
    if (emptyBody) {
        return package_->original;
    }
    const auto links = paragraphLinks(document);
    const auto count = package_->paragraphs.size();
    bool reordered = links.size() != count;
    if (!reordered && !package_->unmapped && NoteStyles::hasImages(document)) {
        for (auto block = document.begin(); block.isValid(); block = block.next()) {
            if (package_->paragraphs.at(block.blockNumber()).drawings.isEmpty()
                && std::ranges::any_of(NoteStyles::runsOf(block), [](const Run& run) { return run.image.has_value(); })) {
                reordered = true;
                break;
            }
        }
    }
    QSet<int> origins;
    for (qsizetype i = 0; i < links.size(); ++i) {
        const int link = links.at(i);
        if (link == 0) {
            reordered = true;
            continue;
        }
        if (link < 0 || link > count || origins.contains(link)) {
            error = message("按原稿导出需要保留与原稿段落的对应关系。请使用按模板导出或保存为 .medley。");
            return {};
        }
        origins.insert(link);
        reordered |= link != i + 1;
    }
    if (reordered && (package_->unmapped || (package_->images.isEmpty() && !NoteStyles::hasImages(document)))) {
        error = message("原稿含有无法重新排列的内容。请保存为 .medley 保留编辑结果。");
        return {};
    }
    if (reordered) {
        qsizetype previousEnd = package_->paragraphs.first().start;
        for (const auto& paragraph : package_->paragraphs) {
            if (paragraph.end <= paragraph.start || paragraph.start < previousEnd
                || !QStringView(package_->xml).mid(previousEnd, paragraph.start - previousEnd).trimmed().isEmpty()) {
                error = message("原稿含有拆分段落，暂时无法按原稿导出重新排列的内容。");
                return {};
            }
            previousEnd = paragraph.end;
        }
    }

    QByteArray relationships;
    QByteArray contentTypes;
    int drawingId = 0;
    if (reordered) {
        ZipSource source(nullptr, zip_source_free);
        const auto archive = openZip(package_->original, ZIP_RDONLY, source);
        relationships = readPart(archive.get(), "word/_rels/document.xml.rels");
        contentTypes = readPart(archive.get(), "[Content_Types].xml");
        QXmlStreamReader xml(package_->xml);
        while (!xml.atEnd()) {
            if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == u"docPr") {
                drawingId = qMax(drawingId, xml.attributes().value(u"id").toInt());
            }
        }
    }
    const auto availableImages = resources.isEmpty() ? package_->images : resources;
    WordImageWriter images(availableImages, std::move(relationships), std::move(contentTypes), drawingId);
    QList<Replacement> updates;
    QString rebuilt;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (TableEdit::isLayoutSpacer(block)) continue;
        QList<Replacement> changes;
        const int link = links.at(block.blockNumber());
        const auto writeNewParagraph = [&](QString& output) {
            const auto style = currentStyles.constFind(NoteStyles::styleIdOf(block));
            if (style == currentStyles.cend() || style->base == Style::Checklist) {
                return false;
            }
            const auto wordId = style->sourceWordId.isEmpty() && NoteStyles::styleIdOf(block) == 0
                ? QStringLiteral("Normal") : style->sourceWordId;
            if (wordId.isEmpty()) {
                return false;
            }
            QXmlStreamWriter xml(&output);
            return writeParagraph(xml, block, {}, heading, currentStyles, false, images, wordId);
        };
        if (link == 0) {
            if (!writeNewParagraph(rebuilt)) {
                error = message("新增段落含有原稿中没有的样式。可按模板导出或保存为 .medley。");
                return {};
            }
            continue;
        }
        const auto& original = package_->paragraphs.at(link - 1);
        const auto style = NoteStyles::styleOf(block);
        const auto id = NoteStyles::styleIdOf(block);
        const int originalId = original.paragraph.styleId < 0 ? int(original.paragraph.style) : original.paragraph.styleId;
        bool validStyle = id == originalId && style == original.paragraph.style;
        if (!validStyle && original.knownStyle && style != Style::Checklist && original.paragraph.style != Style::Checklist) {
            for (const auto& target : package_->styles) {
                if (target.localId != id || target.id.isEmpty() || target.settings.base != style) {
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
                if (!original.drawings.isEmpty()) {
                    for (const auto& [offset, length] : original.directLayoutTags) {
                        changes.append(Replacement{offset, length, {}});
                    }
                }
                validStyle = true;
                break;
            }
        }
        if (!validStyle ||
            PageBreak::instance().isBefore(block) != original.paragraph.pageBreak ||
            !compareParagraph(block, original, package_->xml, changes)) {
            if (reordered && original.drawings.isEmpty() && writeNewParagraph(rebuilt)) {
                continue;
            }
            if (!reordered && original.drawings.isEmpty() && !original.protectedContent
                && !original.unmappedFormat && original.knownStyle) {
                QString replacement;
                if (writeNewParagraph(replacement)) {
                    updates.append(Replacement{original.start, original.end - original.start, replacement});
                    continue;
                }
            }
            error = QObject::tr("第 %1 段的修改超出了原稿往返范围。可保存为 .medley 保留改动。")
                .arg(block.blockNumber() + 1);
            return {};
        }
        std::ranges::stable_sort(changes, {}, &Replacement::start);
        if (reordered) {
            auto paragraph = package_->xml.mid(original.start, original.end - original.start);
            for (auto it = changes.crbegin(); it != changes.crend(); ++it) {
                paragraph.replace(it->start - original.start, it->length, it->contents);
            }
            rebuilt += paragraph;
        } else {
            updates.append(changes);
        }
    }
    if (reordered) {
        const auto start = package_->paragraphs.first().start;
        updates.append(Replacement{start, package_->paragraphs.last().end - start, rebuilt});
    }
    if (updates.isEmpty()) {
        return package_->original;
    }
    auto xml = package_->xml;
    for (auto it = updates.crbegin(); it != updates.crend(); ++it) {
        xml.replace(it->start, it->length, it->contents);
    }
    Parts parts{{QString(DocumentPart), xml.toUtf8()}};
    images.addParts(parts);
    auto bytes = writeZip(package_->original, parts);
    if (bytes.isEmpty()) {
        error = message("无法写入 DOCX 文件。");
    }
    return bytes;
}

QByteArray WordNote::exportWithTemplate(const QTextDocument& document, QString& error, const ProjectFiles& resources)
{
    QFile templateFile(QStringLiteral(":/sample.docx"));
    if (!templateFile.open(QIODevice::ReadOnly)) {
        error = message("无法读取内置 Word 模板。");
        return {};
    }
    const auto original = templateFile.readAll();
    ZipSource source(nullptr, zip_source_free);
    auto archive = openZip(original, ZIP_RDONLY, source);
    const auto originalRelationships = readPart(archive.get(), "word/_rels/document.xml.rels");
    const auto originalContentTypes = readPart(archive.get(), "[Content_Types].xml");
    const auto originalSettings = readPart(archive.get(), "word/settings.xml");
    WordImageWriter images(resources, originalRelationships, originalContentTypes);
    const auto templateXml = QString::fromUtf8(readPart(archive.get(), "word/document.xml"));
    const auto start = templateXml.indexOf(QStringLiteral("<w:body>")) + 8;
    const auto bodyClose = templateXml.lastIndexOf(QStringLiteral("</w:body>"));
    auto numbering = readPart(archive.get(), "word/numbering.xml");
    const auto listId = NoteStyles::wordListNumbering().toUtf8();
    const auto listStart = numbering.indexOf("<w:num w:numId=\"" + listId + "\">");
    const auto listEnd = numbering.indexOf("</w:num>", listStart) + 8;
    const auto numberingEnd = numbering.lastIndexOf("</w:numbering>");
    if (start < 8 || bodyClose < start || listStart < 0 || listEnd < 8 || numberingEnd < listEnd) {
        error = message("内置 Word 模板缺少段落或编号定义。");
        return {};
    }

    document.documentLayout()->documentSize();
    const auto sections = PageHeaderFooter::sections(document);
    const auto footerPlan = FooterWord::compile(document, PageHeaderFooter::Slot::Footer);
    if (!footerPlan.ok()) {
        error = message("页脚表达式无法转换为 Word 动态域：") + footerPlan.error;
        return {};
    }
    const auto headerPlan = FooterWord::compile(document, PageHeaderFooter::Slot::Header);
    if (!headerPlan.ok()) {
        error = message("页眉表达式无法转换为 Word 动态域：") + headerPlan.error;
        return {};
    }
    const int totalPages = qMax(1, document.pageCount());
    const bool usesEvenPages = (footerPlan.hasContent && footerPlan.usesEvenPages)
        || (headerPlan.hasContent && headerPlan.usesEvenPages);
    QList<bool> sectionTitlePages(sections.size(), false);
    for (int sectionIndex = 0; sectionIndex < sections.size(); ++sectionIndex) {
        const bool footerFirst = footerPlan.hasContent && footerPlan.sections.value(sectionIndex).useFirst;
        const bool headerFirst = headerPlan.hasContent && headerPlan.sections.value(sectionIndex).useFirst;
        sectionTitlePages[sectionIndex] = footerFirst || headerFirst;
    }

    QList<WordSectionRefs> sectionRefs;
    sectionRefs.resize(sections.size());
    QMap<QString, QString> footerRelIds;
    QMap<QString, QString> headerRelIds;
    QList<QPair<QString, QString>> footerRelationships;
    QList<QPair<QString, QString>> headerRelationships;
    Parts pageParts;
    int footerIndex = 0;
    int headerIndex = 0;
    const auto registerPart = [&](PageHeaderFooter::Slot slot, const FooterWord::VariantPlan& plan) {
        const bool header = slot == PageHeaderFooter::Slot::Header;
        auto& relIds = header ? headerRelIds : footerRelIds;
        auto& relationships = header ? headerRelationships : footerRelationships;
        int& partIndex = header ? headerIndex : footerIndex;
        const QString key = footerPlanKey(plan);
        if (relIds.contains(key)) return relIds.value(key);
        const int index = ++partIndex;
        const QString relId = (header ? QStringLiteral("rIdMedleyHeader%1")
            : QStringLiteral("rIdMedleyFooter%1")).arg(index);
        const QString target = (header ? QStringLiteral("header%1.xml")
            : QStringLiteral("footer%1.xml")).arg(index);
        relIds.insert(key, relId);
        relationships.append({relId, target});
        const auto& style = header ? headerPlan.style : footerPlan.style;
        pageParts.insert(QStringLiteral("word/") + target, partXml(plan, slot, style));
        return relId;
    };
    if (footerPlan.hasContent) {
        for (int sectionIndex = 0; sectionIndex < sections.size(); ++sectionIndex) {
            const auto sectionPlan = footerPlan.sections.value(sectionIndex);
            sectionRefs[sectionIndex].defaultFooter = registerPart(PageHeaderFooter::Slot::Footer, sectionPlan.defaultPlan);
            if (usesEvenPages) {
                sectionRefs[sectionIndex].evenFooter = registerPart(PageHeaderFooter::Slot::Footer, sectionPlan.evenPlan);
            }
            if (sectionTitlePages.value(sectionIndex)) {
                sectionRefs[sectionIndex].firstFooter = registerPart(PageHeaderFooter::Slot::Footer, sectionPlan.firstPlan);
            }
        }
    }
    if (headerPlan.hasContent) {
        for (int sectionIndex = 0; sectionIndex < sections.size(); ++sectionIndex) {
            const auto sectionPlan = headerPlan.sections.value(sectionIndex);
            sectionRefs[sectionIndex].defaultHeader = registerPart(PageHeaderFooter::Slot::Header, sectionPlan.defaultPlan);
            if (usesEvenPages) {
                sectionRefs[sectionIndex].evenHeader = registerPart(PageHeaderFooter::Slot::Header, sectionPlan.evenPlan);
            }
            if (sectionTitlePages.value(sectionIndex)) {
                sectionRefs[sectionIndex].firstHeader = registerPart(PageHeaderFooter::Slot::Header, sectionPlan.firstPlan);
            }
        }
    }

    QString body;
    QByteArray newLists;
    QXmlStreamWriter xml(&body);
    int listIndex = 0;
    const auto heading = NoteStyles::headingStyle(document);
    const auto documentStyles = NoteStyles::documentStyles(document);
    const bool journal = NoteStyles::usesJournalStyles(documentStyles);
    const bool replaceNormal = journal && NoteStyles::styleDisplayName(0, documentStyles.value(0), journal) == u"正文";
    const int firstStyleId = NoteStyles::defaultStyleId(document);
    bool previousWasList = false;
    QSet<QString> usedStyles;
    for (auto it = documentStyles.cbegin(); it != documentStyles.cend(); ++it) {
        usedStyles.insert(exportedFollowingStyleId(it.key(), it.value(), documentStyles, replaceNormal, firstStyleId));
    }
    struct BodyItem {
        QTextBlock block;
        QTextTable* table = nullptr;
        int sectionIndex = 0;
    };
    QList<BodyItem> bodyItems;
    int currentSection = 0;
    for (auto frameIt = document.rootFrame()->begin(); frameIt != document.rootFrame()->end(); ++frameIt) {
        if (auto* frame = frameIt.currentFrame()) {
            if (auto* table = qobject_cast<QTextTable*>(frame)) {
                bodyItems.append({QTextBlock(), table, currentSection});
            }
        } else if (auto block = frameIt.currentBlock(); block.isValid()) {
            if (PageHeaderFooter::isSectionBreak(block) && currentSection + 1 < sections.size()) {
                ++currentSection;
            }
            bodyItems.append({block, nullptr, currentSection});
        }
    }

    const auto makeSectionProperties = [&](QXmlStreamWriter& writer, int sectionIndex) {
        writeSectionProperties(writer, sections.at(sectionIndex), sectionRefs.at(sectionIndex),
            sectionTitlePages.value(sectionIndex), usesEvenPages);
    };
    const auto writeSectionBreakParagraph = [&](int sectionIndex) {
        xml.writeStartElement(QStringLiteral("w:p"));
        xml.writeStartElement(QStringLiteral("w:pPr"));
        makeSectionProperties(xml, sectionIndex);
        xml.writeEndElement();
        xml.writeEndElement();
    };

    QList<int> sectionEndForItem(bodyItems.size(), -1);
    QList<int> lastItemForSection(sections.size(), -1);
    for (qsizetype index = 0; index < bodyItems.size(); ++index) {
        lastItemForSection[bodyItems.at(index).sectionIndex] = int(index);
    }
    for (int sectionIndex = 0; sectionIndex + 1 < sections.size(); ++sectionIndex) {
        const int last = lastItemForSection.value(sectionIndex, -1);
        if (last >= 0 && bodyItems.at(last).table == nullptr
            && !TableEdit::isLayoutSpacer(bodyItems.at(last).block)) {
            sectionEndForItem[last] = sectionIndex;
        }
    }
    QList<bool> sectionClosed(sections.size(), false);
    int writtenSection = 0;
    const auto closeSectionsBefore = [&](int sectionIndex) {
        for (int s = writtenSection; s < sectionIndex && s + 1 < sections.size(); ++s) {
            if (!sectionClosed.at(s)) {
                writeSectionBreakParagraph(s);
                sectionClosed[s] = true;
            }
        }
        writtenSection = qMax(writtenSection, sectionIndex);
    };

    for (qsizetype index = 0; index < bodyItems.size(); ++index) {
        const auto& item = bodyItems.at(index);
        closeSectionsBefore(item.sectionIndex);
        if (auto* table = item.table) {
            const auto tableData = TableStyles::content(*table);
            for (const auto& cell : tableData.cells) {
                for (const auto& paragraph : cell.paragraphs) {
                    if (paragraph.paragraphStyleId >= 0 && documentStyles.contains(paragraph.paragraphStyleId)) {
                        usedStyles.insert(exportedStyleId(paragraph.paragraphStyleId, replaceNormal));
                    }
                }
            }
            if (!writeTable(xml, *table, documentStyles, replaceNormal)) {
                error = message("有表格无法按 Word 模板导出。");
                return {};
            }
            previousWasList = false;
            continue;
        }
        const auto block = item.block;
        if (!block.isValid()) continue;
        if (TableEdit::isLayoutSpacer(block)) {
            // 编辑器的表格布局占位段落不属于正文内容，导出时移除；仅保留分隔相邻表格或文末表格所需的空段落。
            const bool previousTable = index > 0 && bodyItems.at(index - 1).table;
            const bool nextTable = index + 1 < bodyItems.size() && bodyItems.at(index + 1).table;
            const bool atEnd = index + 1 == bodyItems.size();
            if (!previousTable || !(nextTable || atEnd)) continue;
        }
        usedStyles.insert(exportedStyleId(block, documentStyles, replaceNormal));
        const bool isList = NoteStyles::styleOf(block) == Style::Checklist;
        if (isList && !previousWasList) {
            auto definition = numbering.mid(listStart, listEnd - listStart);
            definition.replace("w:numId=\"" + listId + "\"", "w:numId=\"" + QByteArray::number(1000 + ++listIndex) + "\"");
            newLists += definition;
        }
        const int endSection = sectionEndForItem.value(index, -1);
        const auto extra = endSection >= 0
            ? std::function<void(QXmlStreamWriter&)>([&, endSection](QXmlStreamWriter& writer) {
                makeSectionProperties(writer, endSection);
            })
            : std::function<void(QXmlStreamWriter&)>{};
        if (!writeParagraph(xml, block, QString::number(1000 + listIndex), heading, documentStyles,
                replaceNormal, images, {}, extra)) {
            error = message("有段落无法按 Word 模板导出。");
            return {};
        }
        if (endSection >= 0) sectionClosed[endSection] = true;
        previousWasList = isList;
    }
    for (int sectionIndex = 0; sectionIndex + 1 < sections.size(); ++sectionIndex) {
        if (!sectionClosed.at(sectionIndex)) {
            writeSectionBreakParagraph(sectionIndex);
            sectionClosed[sectionIndex] = true;
        }
    }
    QString finalSection;
    {
        QXmlStreamWriter sectionXml(&finalSection);
        makeSectionProperties(sectionXml, int(sections.size()) - 1);
    }
    numbering.insert(numberingEnd, newLists);
    auto styles = quickStyles(readPart(archive.get(), "word/styles.xml"), usedStyles, journal, replaceNormal);
    const auto styleEnd = styles.lastIndexOf("</w:styles>");
    if (styleEnd < 0) {
        error = message("无法读取内置 Word 样式表。");
        return {};
    }
    styles.insert(styleEnd, exportedStyles(document, documentStyles, journal, replaceNormal, firstStyleId).toUtf8());
    const bool hasPictureWrapLine = body.contains(u"<w:rStyle w:val=\"MedleyPictureWrapLine\"");
    if (hasPictureWrapLine) {
        styles.insert(styles.lastIndexOf("</w:styles>"),
            "<w:style w:type=\"character\" w:styleId=\"MedleyPictureWrapLine\">"
            "<w:name w:val=\"Medley Picture Wrap Line\"/><w:semiHidden/></w:style>");
    }
    Parts parts{
        {QString(DocumentPart), (templateXml.left(start) + body + finalSection + templateXml.sliced(bodyClose)).toUtf8()},
        {QStringLiteral("word/numbering.xml"), numbering},
        {QStringLiteral("word/styles.xml"), styles},
    };
    if ((!documentStyles.isEmpty() || hasPictureWrapLine)
        && zip_name_locate(archive.get(), "word/stylesWithEffects.xml", 0) >= 0) {
        parts.insert(QStringLiteral("word/stylesWithEffects.xml"), styles);
    }
    images.addParts(parts);
    if (!footerRelationships.isEmpty() || !headerRelationships.isEmpty()) {
        auto relationships = parts.value(QStringLiteral("word/_rels/document.xml.rels"), originalRelationships);
        auto contentTypes = parts.value(QStringLiteral("[Content_Types].xml"), originalContentTypes);
        const auto relEnd = relationships.lastIndexOf("</Relationships>");
        const auto typesEnd = contentTypes.lastIndexOf("</Types>");
        if (relEnd < 0 || typesEnd < 0) {
            error = message("无法写入 Word 页眉页脚关系。");
            return {};
        }
        QByteArray relAdd;
        QByteArray typeAdd;
        const auto appendRelationships = [&](const QList<QPair<QString, QString>>& list, bool header) {
            const QByteArray relationshipType = header
                ? "http://schemas.openxmlformats.org/officeDocument/2006/relationships/header"
                : "http://schemas.openxmlformats.org/officeDocument/2006/relationships/footer";
            const QByteArray contentType = header
                ? "application/vnd.openxmlformats-officedocument.wordprocessingml.header+xml"
                : "application/vnd.openxmlformats-officedocument.wordprocessingml.footer+xml";
            for (const auto& [id, target] : list) {
                relAdd += "<Relationship Id=\"" + id.toLatin1() + "\" Type=\"" + relationshipType
                    + "\" Target=\"" + target.toLatin1() + "\"/>";
                typeAdd += "<Override PartName=\"/word/" + target.toLatin1()
                    + "\" ContentType=\"" + contentType + "\"/>";
            }
        };
        appendRelationships(footerRelationships, false);
        appendRelationships(headerRelationships, true);
        relationships.insert(relEnd, relAdd);
        contentTypes.insert(typesEnd, typeAdd);
        parts.insert(QStringLiteral("word/_rels/document.xml.rels"), relationships);
        parts.insert(QStringLiteral("[Content_Types].xml"), contentTypes);
        parts.insert(pageParts);
    }
    if (usesEvenPages || footerPlan.hasContent || headerPlan.hasContent) {
        auto settings = originalSettings;
        const auto settingsEnd = settings.lastIndexOf("</w:settings>");
        if (settingsEnd < 0) {
            error = message("无法写入 Word 页眉页脚设置。");
            return {};
        }
        QByteArray additions;
        if (usesEvenPages) additions += "<w:evenAndOddHeaders/>";
        if (footerPlan.hasContent || headerPlan.hasContent) additions += "<w:updateFields w:val=\"true\"/>";
        if (!additions.isEmpty()) {
            settings.insert(settingsEnd, additions);
            parts.insert(QStringLiteral("word/settings.xml"), settings);
        }
    }
    auto settingsBytes = parts.value(QStringLiteral("word/settings.xml"), originalSettings);
    const auto outputDocument = parts.value(QString(DocumentPart));
    const auto outputRelationships = parts.value(QStringLiteral("word/_rels/document.xml.rels"), originalRelationships);
    const auto readOutputPart = [&](const QString& path) {
        if (parts.contains(path)) return parts.value(path);
        return readPart(archive.get(), path.toUtf8().constData());
    };
    QString footerParseError;
    const auto parsedFooterOutput = WordFooter::parse(PageHeaderFooter::Slot::Footer,
        outputDocument, settingsBytes, outputRelationships, readOutputPart, footerParseError);
    QString headerParseError;
    const auto parsedHeaderOutput = WordFooter::parse(PageHeaderFooter::Slot::Header,
        outputDocument, settingsBytes, outputRelationships, readOutputPart, headerParseError);
    const auto footerFingerprint = parsedFooterOutput ? parsedFooterOutput->fingerprint() : QString{};
    const auto headerFingerprint = parsedHeaderOutput ? parsedHeaderOutput->fingerprint() : QString{};
    const auto footerScript = PageHeaderFooter::footerScript(document);
    const auto headerScript = PageHeaderFooter::headerScript(document);
    const auto settingsWithFooterMetadata = WordFooter::writeMetadata(PageHeaderFooter::Slot::Footer,
        settingsBytes, WordFooter::Metadata{footerScript.expression, footerFingerprint});
    if (!settingsWithFooterMetadata) {
        error = message("无法写入 Word 页脚代码元数据。");
        return {};
    }
    const auto settingsWithMetadata = WordFooter::writeMetadata(PageHeaderFooter::Slot::Header,
        *settingsWithFooterMetadata, WordFooter::Metadata{headerScript.expression, headerFingerprint});
    if (!settingsWithMetadata) {
        error = message("无法写入 Word 页眉代码元数据。");
        return {};
    }
    parts.insert(QStringLiteral("word/settings.xml"), *settingsWithMetadata);
    auto bytes = writeZip(original, parts);
    if (bytes.isEmpty()) {
        error = message("无法写入 DOCX 文件。");
    }
    return bytes;
}
