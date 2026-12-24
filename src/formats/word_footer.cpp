#include "word_footer.h"

#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QXmlStreamReader>

#include <algorithm>

namespace WordFooter {
namespace {

constexpr auto WordNs = u"http://schemas.openxmlformats.org/wordprocessingml/2006/main";
constexpr auto RelationshipNs = u"http://schemas.openxmlformats.org/officeDocument/2006/relationships";
constexpr auto PackageRelationshipNs = u"http://schemas.openxmlformats.org/package/2006/relationships";
QString metadataVarName(PageHeaderFooter::Slot slot)
{
    return slot == PageHeaderFooter::Slot::Header
        ? QStringLiteral("MedleyStewHeaderScript")
        : QStringLiteral("MedleyStewFooterScript");
}

QString slotLabel(PageHeaderFooter::Slot slot)
{
    return slot == PageHeaderFooter::Slot::Header ? QStringLiteral("页眉") : QStringLiteral("页脚");
}

bool isWord(const QXmlStreamReader& xml, QStringView name)
{
    return xml.namespaceUri() == WordNs && xml.name() == name;
}

bool enabledFlag(const QXmlStreamReader& xml)
{
    const auto value = xml.attributes().value(WordNs, u"val").toString();
    return value.isEmpty() || (value != u"0" && value != u"false" && value != u"off");
}

QString normalizeInstruction(QString text)
{
    return text.simplified();
}

void appendText(QList<Fragment>& fragments, const QString& text)
{
    if (text.isEmpty()) return;
    if (!fragments.isEmpty() && fragments.last().kind == FragmentKind::Text && fragments.last().supported) {
        fragments.last().text += text;
        return;
    }
    Fragment fragment;
    fragment.kind = FragmentKind::Text;
    fragment.text = text;
    fragments.append(std::move(fragment));
}

void addUnsupported(QList<Fragment>& fragments, const QString& reason)
{
    Fragment fragment;
    fragment.kind = FragmentKind::Unknown;
    fragment.supported = false;
    fragment.reason = reason;
    fragments.append(std::move(fragment));
}

QString fragmentCanonical(const Fragment& fragment)
{
    switch (fragment.kind) {
    case FragmentKind::Text:
        return QStringLiteral("T%1:%2").arg(fragment.text.size()).arg(fragment.text);
    case FragmentKind::Page:
        return QStringLiteral("P:%1").arg(fragment.formatSpec);
    case FragmentKind::TotalPages:
        return QStringLiteral("N:%1").arg(fragment.formatSpec);
    case FragmentKind::SectionPages:
        return QStringLiteral("S:%1").arg(fragment.formatSpec);
    case FragmentKind::Section:
        return QStringLiteral("C:%1").arg(fragment.formatSpec);
    case FragmentKind::Unknown:
        return QStringLiteral("U%1:%2").arg(fragment.text.size()).arg(fragment.text);
    }
    return {};
}

bool parsePictureSpec(const QString& raw, QString& spec)
{
    QString picture = raw.trimmed();
    if (picture.size() >= 2 && ((picture.front() == u'"' && picture.back() == u'"')
        || (picture.front() == u'\'' && picture.back() == u'\''))) {
        picture = picture.mid(1, picture.size() - 2);
    }
    if (picture.isEmpty() || picture.size() > 3
        || !std::all_of(picture.cbegin(), picture.cend(), [](QChar ch) { return ch == u'0'; })) {
        return false;
    }
    spec = QStringLiteral("0%1d").arg(picture.size());
    return true;
}

bool parseFormatName(const QString& token, bool allowDefault, QString& spec)
{
    if (token.compare(u"MERGEFORMAT", Qt::CaseInsensitive) == 0
        || token.compare(u"CHARFORMAT", Qt::CaseInsensitive) == 0) {
        return true;
    }
    if (token.compare(u"Arabic", Qt::CaseInsensitive) == 0) {
        spec = QStringLiteral("d");
        return true;
    }
    if (token.compare(u"roman", Qt::CaseInsensitive) == 0) {
        spec = token == u"ROMAN" ? QStringLiteral("ROMAN") : QStringLiteral("roman");
        return true;
    }
    Q_UNUSED(allowDefault);
    return false;
}

Fragment parseField(const QString& rawInstruction)
{
    Fragment fragment;
    const auto instruction = normalizeInstruction(rawInstruction);
    auto colon = instruction.indexOf(u' ');
    const auto name = (colon < 0 ? instruction : instruction.left(colon)).toUpper();
    if (name != u"PAGE" && name != u"NUMPAGES" && name != u"SECTIONPAGES" && name != u"SECTION") {
        fragment.kind = FragmentKind::Unknown;
        fragment.text = instruction;
        fragment.supported = false;
        fragment.reason = QStringLiteral("包含未知或复杂域");
        return fragment;
    }
    if (name == u"PAGE") fragment.kind = FragmentKind::Page;
    else if (name == u"NUMPAGES") fragment.kind = FragmentKind::TotalPages;
    else if (name == u"SECTIONPAGES") fragment.kind = FragmentKind::SectionPages;
    else fragment.kind = FragmentKind::Section;

    QString spec;
    if (colon < 0) {
        fragment.formatSpec = spec;
        return fragment;
    }
    qsizetype position = colon;
    while (position < instruction.size()) {
        while (position < instruction.size() && instruction.at(position).isSpace()) ++position;
        if (position >= instruction.size()) break;
        if (instruction.at(position) == u'\\' && position + 1 < instruction.size()) {
            const QChar switchKind = instruction.at(position + 1);
            position += 2;
            while (position < instruction.size() && instruction.at(position).isSpace()) ++position;
            if (switchKind == u'*' || switchKind == u'#') {
                QString token;
                if (position < instruction.size() && (instruction.at(position) == u'"' || instruction.at(position) == u'\'')) {
                    const QChar quote = instruction.at(position++);
                    while (position < instruction.size() && instruction.at(position) != quote) {
                        token += instruction.at(position++);
                    }
                    if (position < instruction.size()) ++position;
                } else {
                    const qsizetype start = position;
                    while (position < instruction.size() && !instruction.at(position).isSpace()) ++position;
                    token = instruction.mid(start, position - start);
                }
                if (switchKind == u'*') {
                    if (!parseFormatName(token, true, spec)) {
                        fragment.supported = false;
                        fragment.reason = QStringLiteral("包含不支持的 Word 域格式");
                        fragment.kind = FragmentKind::Unknown;
                        fragment.text = instruction;
                        return fragment;
                    }
                } else {
                    QString pictureSpec;
                    if (!parsePictureSpec(token, pictureSpec)) {
                        fragment.supported = false;
                        fragment.reason = QStringLiteral("包含不支持的 Word 域数字格式");
                        fragment.kind = FragmentKind::Unknown;
                        fragment.text = instruction;
                        return fragment;
                    }
                    spec = pictureSpec;
                }
            } else {
                fragment.supported = false;
                fragment.reason = QStringLiteral("包含不支持的 Word 域开关");
                fragment.kind = FragmentKind::Unknown;
                fragment.text = instruction;
                return fragment;
            }
        } else {
            fragment.supported = false;
            fragment.reason = QStringLiteral("包含未知或复杂域");
            fragment.kind = FragmentKind::Unknown;
            fragment.text = instruction;
            return fragment;
        }
    }
    fragment.formatSpec = spec;
    return fragment;
}

void parseRun(PageHeaderFooter::Slot slot, QXmlStreamReader& xml, QList<Fragment>& fragments,
    QList<QString>& fieldStack, QList<bool>& fieldResult, bool& supported, QString& reason)
{
    while (xml.readNextStartElement()) {
        if (isWord(xml, u"rPr")) {
            xml.skipCurrentElement();
        } else if (isWord(xml, u"t")) {
            const auto text = xml.readElementText();
            if (!fieldStack.isEmpty()) continue; // ignored cached field result / invalid instruction text
            appendText(fragments, text);
        } else if (isWord(xml, u"instrText")) {
            const auto text = xml.readElementText();
            if (!fieldStack.isEmpty() && !fieldResult.last()) {
                fieldStack.last() += text;
            } else {
                supported = false;
                if (reason.isEmpty()) reason = QStringLiteral("包含复杂域结构");
            }
        } else if (isWord(xml, u"fldChar")) {
            const auto type = xml.attributes().value(WordNs, u"fldCharType").toString();
            if (type == u"begin") {
                if (fieldStack.size() >= 4) {
                    supported = false;
                    if (reason.isEmpty()) reason = QStringLiteral("包含嵌套过深的域");
                }
                fieldStack.append(QString{});
                fieldResult.append(false);
            } else if (type == u"separate") {
                if (!fieldResult.isEmpty()) fieldResult.last() = true;
            } else if (type == u"end") {
                if (fieldStack.isEmpty()) {
                    supported = false;
                    if (reason.isEmpty()) reason = QStringLiteral("Word 域结构不完整");
                } else {
                    const auto instruction = fieldStack.takeLast();
                    fieldResult.removeLast();
                    const auto field = parseField(instruction);
                    if (!fieldStack.isEmpty()) {
                        if (!fieldResult.last()) {
                            fieldStack.last() += QStringLiteral("{") + normalizeInstruction(instruction) + u'}';
                        }
                    } else {
                        fragments.append(field);
                        if (!field.supported) {
                            supported = false;
                            if (reason.isEmpty()) reason = field.reason;
                        }
                    }
                }
            }
            xml.skipCurrentElement();
        } else if (isWord(xml, u"tab")) {
            if (fieldStack.isEmpty()) appendText(fragments, QStringLiteral("\t"));
            xml.skipCurrentElement();
        } else if (isWord(xml, u"br") || isWord(xml, u"cr")) {
            if (fieldStack.isEmpty()) {
                supported = false;
                if (reason.isEmpty()) reason = slotLabel(slot) + QStringLiteral("包含多行/换行内容");
                appendText(fragments, QStringLiteral("\n"));
            }
            xml.skipCurrentElement();
        } else if (isWord(xml, u"noBreakHyphen")) {
            if (fieldStack.isEmpty()) appendText(fragments, QStringLiteral("-"));
            xml.skipCurrentElement();
        } else if (isWord(xml, u"softHyphen") || isWord(xml, u"lastRenderedPageBreak")) {
            xml.skipCurrentElement();
        } else if (isWord(xml, u"drawing") || isWord(xml, u"pict") || isWord(xml, u"object")) {
            supported = false;
            if (reason.isEmpty()) reason = slotLabel(slot) + QStringLiteral("包含图片或图形");
            xml.skipCurrentElement();
        } else {
            supported = false;
            if (reason.isEmpty()) reason = slotLabel(slot) + QStringLiteral("包含未支持的元素");
            xml.skipCurrentElement();
        }
    }
}

void parseTabs(QXmlStreamReader& xml, QList<Qt::Alignment>& tabStops)
{
    while (xml.readNextStartElement()) {
        if (isWord(xml, u"tab")) {
            const auto value = xml.attributes().value(WordNs, u"val").toString();
            tabStops.append(value == u"center" ? Qt::AlignHCenter
                : value == u"right" || value == u"end" ? Qt::AlignRight : Qt::AlignLeft);
        }
        xml.skipCurrentElement();
    }
}

void parseParagraphProperties(QXmlStreamReader& xml, Paragraph& paragraph,
    bool& supported, QString& reason)
{
    while (xml.readNextStartElement()) {
        if (isWord(xml, u"jc")) {
            const auto value = xml.attributes().value(WordNs, u"val").toString();
            if (value == u"center") paragraph.alignment = Qt::AlignHCenter;
            else if (value == u"right" || value == u"end") paragraph.alignment = Qt::AlignRight;
            else if (value == u"left" || value == u"start") paragraph.alignment = Qt::AlignLeft;
            else paragraph.alignment = Qt::AlignLeft;
            xml.skipCurrentElement();
        } else if (isWord(xml, u"tabs")) {
            parseTabs(xml, paragraph.tabStops);
        } else if (isWord(xml, u"pBdr")) {
            while (xml.readNextStartElement()) {
                const bool top = isWord(xml, u"top");
                const bool bottom = isWord(xml, u"bottom");
                if (!top && !bottom) {
                    const auto value = xml.attributes().value(WordNs, u"val").toString();
                    if (!value.isEmpty() && value != u"nil" && value != u"none") {
                        supported = false;
                        if (reason.isEmpty()) reason = QStringLiteral("包含暂不支持的页眉页脚边框");
                    }
                    xml.skipCurrentElement();
                    continue;
                }
                const auto value = xml.attributes().value(WordNs, u"val").toString();
                if (value == u"nil" || value == u"none") {
                    xml.skipCurrentElement();
                    continue;
                }
                if (!value.isEmpty() && value != u"single") {
                    supported = false;
                    if (reason.isEmpty()) reason = QStringLiteral("包含暂不支持的页眉页脚边框样式");
                    xml.skipCurrentElement();
                    continue;
                }
                FooterExpression::BorderLine& line = top ? paragraph.borders.top : paragraph.borders.bottom;
                line.enabled = true;
                const auto sizeValue = xml.attributes().value(WordNs, u"sz").toString();
                if (!sizeValue.isEmpty()) {
                    bool ok = false;
                    const int size = sizeValue.toInt(&ok);
                    if (!ok || size < 2 || size > 96) {
                        supported = false;
                        if (reason.isEmpty()) reason = QStringLiteral("包含暂不支持的页眉页脚边框粗细");
                    } else {
                        line.width = size / 8.0;
                    }
                }
                const auto colorValue = xml.attributes().value(WordNs, u"color").toString();
                if (colorValue.isEmpty() || colorValue == u"auto") {
                    line.color = QStringLiteral("#000000");
                } else {
                    const QColor color(QStringLiteral("#") + colorValue);
                    if (!color.isValid()) {
                        supported = false;
                        if (reason.isEmpty()) reason = QStringLiteral("包含暂不支持的页眉页脚边框颜色");
                    } else {
                        line.color = color.name(QColor::HexRgb);
                    }
                }
                xml.skipCurrentElement();
            }
        } else {
            xml.skipCurrentElement();
        }
    }
}

void parseParagraph(PageHeaderFooter::Slot slot, QXmlStreamReader& xml, Content& content)
{
    Paragraph paragraph;
    bool supported = true;
    QString reason;
    QList<QString> fieldStack;
    QList<bool> fieldResult;
    while (xml.readNextStartElement()) {
        if (isWord(xml, u"pPr")) {
            parseParagraphProperties(xml, paragraph, supported, reason);
        } else if (isWord(xml, u"r")) {
            parseRun(slot, xml, paragraph.fragments, fieldStack, fieldResult, supported, reason);
        } else if (isWord(xml, u"fldSimple")) {
            const auto instruction = xml.attributes().value(WordNs, u"instr").toString();
            if (!fieldStack.isEmpty()) {
                supported = false;
                if (reason.isEmpty()) reason = QStringLiteral("包含复杂域结构");
            } else {
                const auto field = parseField(instruction);
                paragraph.fragments.append(field);
                if (!field.supported) {
                    supported = false;
                    if (reason.isEmpty()) reason = field.reason;
                }
            }
            xml.skipCurrentElement();
        } else if (isWord(xml, u"bookmarkStart") || isWord(xml, u"bookmarkEnd")
            || isWord(xml, u"proofErr") || isWord(xml, u"permStart") || isWord(xml, u"permEnd")) {
            xml.skipCurrentElement();
        } else if (isWord(xml, u"hyperlink") || isWord(xml, u"sdt") || isWord(xml, u"smartTag")
            || isWord(xml, u"ins") || isWord(xml, u"del")) {
            supported = false;
            if (reason.isEmpty()) reason = slotLabel(slot) + QStringLiteral("包含超链接或复杂内容");
            xml.skipCurrentElement();
        } else {
            supported = false;
            if (reason.isEmpty()) reason = slotLabel(slot) + QStringLiteral("包含未支持的元素");
            xml.skipCurrentElement();
        }
    }
    if (!fieldStack.isEmpty()) {
        supported = false;
        if (reason.isEmpty()) reason = QStringLiteral("Word 域结构不完整");
    }
    content.paragraphs.append(std::move(paragraph));
    if (!supported) {
        content.supported = false;
        if (content.reason.isEmpty()) content.reason = reason;
    }
}

Content parsePartXml(PageHeaderFooter::Slot slot, const QByteArray& bytes)
{
    Content content;
    QXmlStreamReader xml(bytes);
    while (!xml.atEnd() && !xml.isStartElement()) xml.readNext();
    if (!isWord(xml, slot == PageHeaderFooter::Slot::Header ? u"hdr" : u"ftr")) {
        content.supported = false;
        content.reason = QStringLiteral("无法读取 Word %1内容").arg(slotLabel(slot));
        return content;
    }
    while (xml.readNextStartElement()) {
        if (isWord(xml, u"p")) {
            parseParagraph(slot, xml, content);
        } else {
            content.supported = false;
            if (content.reason.isEmpty()) content.reason = QStringLiteral("%1包含非段落内容").arg(slotLabel(slot));
            xml.skipCurrentElement();
        }
    }
    if (content.paragraphs.size() > 1) {
        content.supported = false;
        if (content.reason.isEmpty()) content.reason = QStringLiteral("多段落%1").arg(slotLabel(slot));
    }
    if (xml.hasError()) {
        content.supported = false;
        content.reason = QStringLiteral("Word %1 XML 无法解析").arg(slotLabel(slot));
    }
    return content;
}

void parseSectPr(PageHeaderFooter::Slot slot, QXmlStreamReader& xml, SectionRefs& section)
{
    const auto referenceName = slot == PageHeaderFooter::Slot::Header ? u"headerReference" : u"footerReference";
    while (xml.readNextStartElement()) {
        if (isWord(xml, referenceName)) {
            const auto type = xml.attributes().value(WordNs, u"type").toString();
            const auto id = xml.attributes().value(RelationshipNs, u"id").toString();
            if (type == u"default") section.defaultRel = id;
            else if (type == u"first") section.firstRel = id;
            else if (type == u"even") section.evenRel = id;
            xml.skipCurrentElement();
        } else if (isWord(xml, u"pgNumType")) {
            const auto fmt = xml.attributes().value(WordNs, u"fmt").toString();
            if (fmt.isEmpty() || fmt == u"decimal") section.format = PageHeaderFooter::NumberFormat::Arabic;
            else if (fmt == u"lowerRoman") section.format = PageHeaderFooter::NumberFormat::LowerRoman;
            else if (fmt == u"upperRoman") section.format = PageHeaderFooter::NumberFormat::UpperRoman;
            else {
                section.supported = false;
                section.reason = QStringLiteral("包含暂不支持转换的 Word 页码格式");
            }
            if (xml.attributes().hasAttribute(WordNs, u"start")) {
                bool ok = false;
                const int start = xml.attributes().value(WordNs, u"start").toInt(&ok);
                if (!ok || start < 1 || start > 99999) {
                    section.supported = false;
                    section.reason = QStringLiteral("页码起始值无效或暂不支持");
                } else {
                    section.start = start;
                }
            }
            xml.skipCurrentElement();
        } else if (isWord(xml, u"titlePg")) {
            section.titlePage = enabledFlag(xml);
            xml.skipCurrentElement();
        } else {
            xml.skipCurrentElement();
        }
    }
}

QString resolvePartPath(const QString& target)
{
    const auto url = QUrl::fromEncoded(target.toUtf8());
    auto path = url.path();
    if (path.startsWith(u'/')) path = path.sliced(1);
    else path = QStringLiteral("word/") + path;
    path = QDir::cleanPath(path);
    if (!path.startsWith(QStringLiteral("word/")) || path.contains(QStringLiteral(".."))
        || path.size() > 200) {
        return {};
    }
    return path;
}

bool parseRelationships(PageHeaderFooter::Slot slot, const QByteArray& bytes, QMap<QString, QString>& partTargets)
{
    QXmlStreamReader xml(bytes);
    if (!xml.readNextStartElement() || xml.namespaceUri() != PackageRelationshipNs || xml.name() != u"Relationships") {
        return false;
    }
    while (xml.readNextStartElement()) {
        if (xml.namespaceUri() == PackageRelationshipNs && xml.name() == u"Relationship") {
            const auto type = xml.attributes().value(u"Type").toString();
            const auto suffix = slot == PageHeaderFooter::Slot::Header
                ? QStringLiteral("/header") : QStringLiteral("/footer");
            if (type.endsWith(suffix)
                && xml.attributes().value(u"TargetMode") != QStringLiteral("External")) {
                const auto target = resolvePartPath(xml.attributes().value(u"Target").toString());
                if (!target.isEmpty()) {
                    partTargets.insert(xml.attributes().value(u"Id").toString(), target);
                }
            }
        }
        xml.skipCurrentElement();
    }
    return !xml.hasError();
}

bool parseEvenAndOddHeaders(const QByteArray& bytes)
{
    QXmlStreamReader xml(bytes);
    bool result = false;
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement && isWord(xml, u"evenAndOddHeaders")) {
            result = enabledFlag(xml);
        }
    }
    return result;
}

bool zoneHasContent(const QList<Fragment>& zone)
{
    for (const auto& fragment : zone) {
        if (fragment.kind != FragmentKind::Text) return true;
        if (!fragment.text.isEmpty()) return true;
    }
    return false;
}

void addFragment(QList<Fragment>& target, const Fragment& fragment)
{
    if (fragment.kind == FragmentKind::Text) {
        appendText(target, fragment.text);
    } else {
        target.append(fragment);
    }
}

QString zoneCanonical(const QList<Fragment>& zone)
{
    QString result;
    for (const auto& fragment : zone) result += fragmentCanonical(fragment) + u'|';
    return result;
}

struct ZonedContent {
    QList<Fragment> left;
    QList<Fragment> middle;
    QList<Fragment> right;
    FooterExpression::LineStyle borders;
};

bool toZonedContent(const Content& content, ZonedContent& zoned, QString& reason)
{
    if (!content.supported) {
        reason = content.reason.isEmpty() ? QStringLiteral("Word 页眉或页脚包含暂不支持转换的内容") : content.reason;
        return false;
    }
    if (content.paragraphs.isEmpty() || content.isEmpty()) return true;
    if (content.paragraphs.size() > 1) {
        reason = QStringLiteral("多段落页眉或页脚");
        return false;
    }
    const auto& paragraph = content.paragraphs.first();
    zoned.borders = paragraph.borders;
    QList<QList<Fragment>> segments;
    QList<Fragment> current;
    for (const auto& fragment : paragraph.fragments) {
        if (fragment.kind != FragmentKind::Text) {
            current.append(fragment);
            continue;
        }
        const auto parts = fragment.text.split(u'\t');
        for (qsizetype index = 0; index < parts.size(); ++index) {
            if (!parts.at(index).isEmpty()) appendText(current, parts.at(index));
            if (index + 1 < parts.size()) {
                segments.append(std::move(current));
                current.clear();
            }
        }
    }
    segments.append(std::move(current));
    if (segments.size() > 3) {
        reason = QStringLiteral("页眉或页脚包含过多制表位");
        return false;
    }
    const auto addTo = [&](Qt::Alignment alignment, const QList<Fragment>& source) {
        QList<Fragment>* target = alignment == Qt::AlignLeft ? &zoned.left
            : alignment == Qt::AlignRight ? &zoned.right : &zoned.middle;
        for (const auto& fragment : source) addFragment(*target, fragment);
    };
    if (segments.size() == 1) {
        const auto alignment = paragraph.alignment == Qt::AlignHCenter ? Qt::AlignHCenter
            : paragraph.alignment == Qt::AlignRight ? Qt::AlignRight : Qt::AlignLeft;
        addTo(alignment, segments.first());
        return true;
    }
    if (!segments.first().isEmpty()) addTo(Qt::AlignLeft, segments.first());
    for (qsizetype index = 0; index + 1 < segments.size(); ++index) {
        Qt::Alignment target = index == 0 ? Qt::AlignHCenter : Qt::AlignRight;
        if (index < paragraph.tabStops.size()) target = paragraph.tabStops.at(index);
        if (!segments.at(index + 1).isEmpty()) addTo(target, segments.at(index + 1));
    }
    return true;
}

bool sameZones(const ZonedContent& left, const ZonedContent& right)
{
    return left.borders == right.borders
        && zoneCanonical(left.left) == zoneCanonical(right.left)
        && zoneCanonical(left.middle) == zoneCanonical(right.middle)
        && zoneCanonical(left.right) == zoneCanonical(right.right);
}

QString escapePlainString(QString text)
{
    text.replace(QChar(u'\\'), QStringLiteral("\\\\"));
    text.replace(QChar(u'"'), QStringLiteral("\\\""));
    text.replace(QChar(u'\n'), QStringLiteral("\\n"));
    text.replace(QChar(u'\r'), QStringLiteral("\\r"));
    text.replace(QChar(u'\t'), QStringLiteral("\\t"));
    return text;
}

QString escapeFString(QString text)
{
    text = escapePlainString(text);
    text.replace(QChar(u'{'), QStringLiteral("{{"));
    text.replace(QChar(u'}'), QStringLiteral("}}"));
    return text;
}

QString fieldExpression(const Fragment& fragment, PageHeaderFooter::NumberFormat sectionFormat)
{
    switch (fragment.kind) {
    case FragmentKind::Page:
        if (fragment.formatSpec.isEmpty()) {
            if (sectionFormat == PageHeaderFooter::NumberFormat::LowerRoman) return QStringLiteral("{PAGE:roman}");
            if (sectionFormat == PageHeaderFooter::NumberFormat::UpperRoman) return QStringLiteral("{PAGE:ROMAN}");
            return QStringLiteral("{PAGE}");
        }
        if (fragment.formatSpec == u"d") return QStringLiteral("{PAGE}");
        return QStringLiteral("{PAGE:%1}").arg(fragment.formatSpec);
    case FragmentKind::TotalPages:
        if (fragment.formatSpec.isEmpty() || fragment.formatSpec == u"d") return QStringLiteral("{PAGES}");
        return QStringLiteral("{PAGES:%1}").arg(fragment.formatSpec);
    case FragmentKind::SectionPages:
        if (fragment.formatSpec.isEmpty() || fragment.formatSpec == u"d") return QStringLiteral("{SECTION_PAGES}");
        return QStringLiteral("{SECTION_PAGES:%1}").arg(fragment.formatSpec);
    case FragmentKind::Section:
        if (fragment.formatSpec.isEmpty() || fragment.formatSpec == u"d") return QStringLiteral("{SECTION}");
        return QStringLiteral("{SECTION:%1}").arg(fragment.formatSpec);
    default:
        return {};
    }
}

bool zoneHasFields(const QList<Fragment>& zone)
{
    return std::ranges::any_of(zone, [](const Fragment& fragment) { return fragment.kind != FragmentKind::Text; });
}

QString zonePythonString(const QList<Fragment>& zone, PageHeaderFooter::NumberFormat sectionFormat)
{
    if (!zoneHasFields(zone)) {
        QString text;
        for (const auto& fragment : zone) if (fragment.kind == FragmentKind::Text) text += fragment.text;
        return u'"' + escapePlainString(text) + u'"';
    }
    QString result = QStringLiteral("f\"");
    for (const auto& fragment : zone) {
        if (fragment.kind == FragmentKind::Text) result += escapeFString(fragment.text);
        else result += fieldExpression(fragment, sectionFormat);
    }
    result += u'"';
    return result;
}

QString zoneTemplate(const QList<Fragment>& zone, PageHeaderFooter::NumberFormat sectionFormat)
{
    QString result;
    for (const auto& fragment : zone) {
        if (fragment.kind == FragmentKind::Text) {
            QString text = fragment.text;
            text.replace(QChar(u'{'), QStringLiteral("{{"));
            text.replace(QChar(u'}'), QStringLiteral("}}"));
            result += text;
        } else {
            result += fieldExpression(fragment, sectionFormat);
        }
    }
    return result.isEmpty() ? QStringLiteral("\"\"") : result;
}

QString layoutExpression(const ZonedContent& content, PageHeaderFooter::NumberFormat sectionFormat)
{
    QStringList parts;
    if (zoneHasContent(content.left)) parts.append(QStringLiteral("left(%1)").arg(zonePythonString(content.left, sectionFormat)));
    if (zoneHasContent(content.middle)) parts.append(QStringLiteral("middle(%1)").arg(zonePythonString(content.middle, sectionFormat)));
    if (zoneHasContent(content.right)) parts.append(QStringLiteral("right(%1)").arg(zonePythonString(content.right, sectionFormat)));
    return parts.isEmpty() ? QStringLiteral("left(\"\")") : parts.join(QStringLiteral(" + "));
}

QString contentExpression(const ZonedContent& content, bool layoutMode,
    PageHeaderFooter::NumberFormat sectionFormat, bool expressionOnly = false)
{
    if (layoutMode) return layoutExpression(content, sectionFormat);
    if (!expressionOnly && !zoneHasFields(content.middle)) return zonePythonString(content.middle, sectionFormat);
    if (!expressionOnly) return zoneTemplate(content.middle, sectionFormat);
    return zonePythonString(content.middle, sectionFormat);
}

QString joinConditional(const QString& whenTrue, const QString& condition, const QString& whenFalse)
{
    return QStringLiteral("(%1) if %2 else (%3)").arg(whenTrue, condition, whenFalse);
}

}

bool Content::isEmpty() const
{
    for (const auto& paragraph : paragraphs) {
        if (!paragraph.borders.isEmpty()) return false;
        for (const auto& fragment : paragraph.fragments) {
            if (fragment.kind != FragmentKind::Text || !fragment.text.isEmpty()) return false;
        }
    }
    return true;
}

QString Content::canonical() const
{
    QString result;
    for (const auto& paragraph : paragraphs) {
        result += QStringLiteral("p%1:").arg(static_cast<int>(paragraph.alignment));
        for (const auto& fragment : paragraph.fragments) {
            result += fragmentCanonical(fragment) + u'|';
        }
        const auto borderCanonical = [](const QChar side, const FooterExpression::BorderLine& line) {
            if (!line.enabled) return QString{};
            return QStringLiteral("%1%2:%3|").arg(side)
                .arg(QString::number(line.width, 'g', 4), line.color);
        };
        result += borderCanonical(u'T', paragraph.borders.top);
        result += borderCanonical(u'B', paragraph.borders.bottom);
        result += u';';
    }
    return result;
}

Content Parsed::effectiveContent(int sectionIndex, int variant) const
{
    if (sectionIndex < 0 || sectionIndex >= sections.size()) return {};
    for (int index = sectionIndex; index >= 0; --index) {
        const auto& section = sections.at(index);
        const auto& rel = variant == 0 ? section.defaultRel : variant == 1 ? section.firstRel : section.evenRel;
        if (rel.isEmpty()) continue;
        const auto found = partById.constFind(rel);
        if (found != partById.cend()) return found.value();
        Content missing;
        missing.supported = false;
        missing.reason = QStringLiteral("无法读取 Word 页眉或页脚部件");
        return missing;
    }
    return {};
}

QString Parsed::canonical() const
{
    QString result = QStringLiteral("E%1;N%2;").arg(evenAndOdd ? 1 : 0).arg(sections.size());
    for (int index = 0; index < sections.size(); ++index) {
        const auto& section = sections.at(index);
        result += QStringLiteral("S%1,%2,%3;").arg(static_cast<int>(section.format))
            .arg(section.start).arg(section.titlePage ? 1 : 0);
        result += QStringLiteral("D") + effectiveContent(index, 0).canonical() + u';';
        if (section.titlePage) {
            result += QStringLiteral("F") + effectiveContent(index, 1).canonical() + u';';
        }
        if (evenAndOdd) {
            result += QStringLiteral("V") + effectiveContent(index, 2).canonical() + u';';
        }
    }
    return result;
}

QString Parsed::fingerprint() const
{
    return QString::fromLatin1(QCryptographicHash::hash(canonical().toUtf8(), QCryptographicHash::Sha256).toHex());
}

std::optional<Parsed> parse(PageHeaderFooter::Slot slot, const QByteArray& documentXml,
    const QByteArray& settingsXml, const QByteArray& relationships,
    const std::function<QByteArray(const QString&)>& readPart, QString& error)
{
    Parsed parsed;
    parsed.evenAndOdd = parseEvenAndOddHeaders(settingsXml);
    QXmlStreamReader document(documentXml);
    while (!document.atEnd()) {
        if (document.readNext() == QXmlStreamReader::StartElement && isWord(document, u"sectPr")) {
            SectionRefs section;
            parseSectPr(slot, document, section);
            parsed.sections.append(std::move(section));
        }
    }
    if (document.hasError() || parsed.sections.isEmpty()) {
        error = QStringLiteral("无法读取 Word 文档的分节信息");
        return std::nullopt;
    }
    QMap<QString, QString> targets;
    if (!parseRelationships(slot, relationships, targets)) {
        error = QStringLiteral("无法读取 Word %1关系").arg(slotLabel(slot));
        return std::nullopt;
    }
    QSet<QString> needed;
    for (const auto& section : parsed.sections) {
        for (const auto& rel : {section.defaultRel, section.firstRel, section.evenRel}) {
            if (!rel.isEmpty()) needed.insert(rel);
        }
    }
    QMap<QString, Content> parsedByPath;
    for (const auto& rel : needed) {
        const auto target = targets.value(rel);
        Content content;
        if (target.isEmpty()) {
            content.supported = false;
            content.reason = QStringLiteral("缺少 Word %1关系").arg(slotLabel(slot));
        } else if (parsedByPath.contains(target)) {
            content = parsedByPath.value(target);
        } else {
            const auto bytes = readPart(target);
            content = parsePartXml(slot, bytes);
            parsedByPath.insert(target, content);
        }
        parsed.partById.insert(rel, std::move(content));
    }
    return parsed;
}

std::optional<QString> expression(const Parsed& parsed, QString* reason)
{
    if (parsed.sections.isEmpty()) {
        if (reason) *reason = QStringLiteral("文档没有分节信息");
        return std::nullopt;
    }
    for (const auto& section : parsed.sections) {
        if (!section.supported) {
            if (reason) *reason = section.reason;
            return std::nullopt;
        }
    }
    struct SectionZones {
        ZonedContent defaultZone;
        ZonedContent firstZone;
        ZonedContent evenZone;
    };
    QList<SectionZones> sectionZones;
    bool layoutMode = false;
    bool anyContent = false;
    FooterExpression::LineStyle commonStyle;
    bool haveStyle = false;
    const auto acceptStyle = [&](const ZonedContent& target) {
        if (!haveStyle) {
            commonStyle = target.borders;
            haveStyle = true;
            return true;
        }
        if (!(target.borders == commonStyle)) {
            if (reason) *reason = QStringLiteral("页眉页脚各页的边框样式不一致，暂不支持转换");
            return false;
        }
        return true;
    };
    for (int index = 0; index < parsed.sections.size(); ++index) {
        SectionZones zones;
        const auto convert = [&](int variant, ZonedContent& target) {
            const auto content = parsed.effectiveContent(index, variant);
            if (!content.supported) {
                if (reason) *reason = content.reason;
                return false;
            }
            if (!toZonedContent(content, target, *reason)) return false;
            if (!acceptStyle(target)) return false;
            if (!content.isEmpty()) anyContent = true;
            if (zoneHasContent(target.left) || zoneHasContent(target.right)) layoutMode = true;
            return true;
        };
        if (!convert(0, zones.defaultZone)) return std::nullopt;
        if (parsed.sections.at(index).titlePage && !convert(1, zones.firstZone)) return std::nullopt;
        if (parsed.evenAndOdd && !convert(2, zones.evenZone)) return std::nullopt;
        sectionZones.append(std::move(zones));
    }
    if (!anyContent) return QString{};
    const auto styleCall = [](const QString& name, const QString& inner,
                              const FooterExpression::BorderLine& line) {
        if (qFuzzyCompare(line.width, 0.5) && line.color == QStringLiteral("#000000")) {
            return QStringLiteral("%1(%2)").arg(name, inner);
        }
        return QStringLiteral("%1(%2, %3, \"%4\")")
            .arg(name, inner, QString::number(line.width, 'g', 4), line.color);
    };
    const auto wrapStyle = [&](QString expression) {
        if (commonStyle.bottom.enabled) expression = styleCall(QStringLiteral("line_below"), expression, commonStyle.bottom);
        if (commonStyle.top.enabled) expression = styleCall(QStringLiteral("line_above"), expression, commonStyle.top);
        return expression;
    };
    const bool expressionOnly = !commonStyle.isEmpty();

    QStringList expressions;
    for (int index = 0; index < parsed.sections.size(); ++index) {
        const auto& section = parsed.sections.at(index);
        const auto& zones = sectionZones.at(index);
        const auto def = contentExpression(zones.defaultZone, layoutMode, section.format, expressionOnly);
        const auto first = contentExpression(zones.firstZone, layoutMode, section.format, expressionOnly);
        const auto even = contentExpression(zones.evenZone, layoutMode, section.format, expressionOnly);
        const bool evenDiffers = parsed.evenAndOdd && !sameZones(zones.evenZone, zones.defaultZone);
        const bool firstDiffers = section.titlePage && !sameZones(zones.firstZone, zones.defaultZone);
        QString expr;
        if (section.titlePage && (firstDiffers || evenDiffers)) {
            QString nonFirst = evenDiffers
                ? joinConditional(even, QStringLiteral("PAGE % 2 == 0"), def)
                : def;
            expr = joinConditional(first, QStringLiteral("SECTION_PAGE_INDEX == 0"), nonFirst);
        } else if (evenDiffers) {
            expr = joinConditional(even, QStringLiteral("PAGE % 2 == 0"), def);
        } else {
            expr = def;
        }
        expressions.append(expr);
    }
    bool same = true;
    for (const auto& expr : expressions) {
        if (expr != expressions.first()) {
            same = false;
            break;
        }
    }
    if (same) return wrapStyle(expressions.first());
    QString result = expressions.last();
    for (int index = int(expressions.size()) - 2; index >= 0; --index) {
        result = QStringLiteral("(%1) if SECTION == %2 else (%3)")
            .arg(expressions.at(index)).arg(index + 1).arg(result);
    }
    return wrapStyle(result);
}

std::optional<Metadata> readMetadata(PageHeaderFooter::Slot slot, const QByteArray& settingsXml)
{
    QXmlStreamReader xml(settingsXml);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement && isWord(xml, u"docVar")
            && xml.attributes().value(WordNs, u"name") == metadataVarName(slot)) {
            const auto encoded = xml.attributes().value(WordNs, u"val").toString();
            const auto json = QJsonDocument::fromJson(QByteArray::fromBase64(encoded.toLatin1()));
            if (!json.isObject()) return std::nullopt;
            const auto object = json.object();
            if (object.value("version").toInt() != 1) return std::nullopt;
            Metadata metadata;
            metadata.expression = object.value("expression").toString();
            metadata.fingerprint = object.value("fingerprint").toString();
            return metadata;
        }
    }
    return std::nullopt;
}

std::optional<QByteArray> writeMetadata(PageHeaderFooter::Slot slot, const QByteArray& settingsXml,
    const Metadata& metadata)
{
    const QJsonObject object{
        {"expression", metadata.expression},
        {"fingerprint", metadata.fingerprint},
        {"version", 1},
    };
    const auto encoded = QString::fromLatin1(QJsonDocument(object).toJson(QJsonDocument::Compact).toBase64());
    const auto varName = metadataVarName(slot);
    const auto tag = QStringLiteral("<w:docVar w:name=\"%1\" w:val=\"%2\"/>")
        .arg(varName, encoded);
    QString xml = QString::fromUtf8(settingsXml);
    const QRegularExpression existingDocVar(QStringLiteral(
        R"(<w:docVar\b[^>]*w:name="%1"[^>]*/>)").arg(QRegularExpression::escape(varName)));
    xml.remove(existingDocVar);
    static const QRegularExpression docVars(QStringLiteral(
        R"(<w:docVars\b[^>]*>([\s\S]*?)</w:docVars>)"));
    auto match = docVars.match(xml);
    if (match.hasMatch()) {
        xml.insert(match.capturedStart() + match.capturedLength() - int(QStringLiteral("</w:docVars>").size()), tag);
    } else {
        const qsizetype end = xml.lastIndexOf(QStringLiteral("</w:settings>"));
        if (end < 0) return std::nullopt;
        xml.insert(end, QStringLiteral("<w:docVars>") + tag + QStringLiteral("</w:docVars>"));
    }
    return xml.toUtf8();
}

}
