#include "page_header_footer.h"

#include <QAbstractTextDocumentLayout>
#include <QFont>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>

#include <algorithm>

namespace PageHeaderFooter {
namespace {

constexpr auto FooterLatexBegin = "% MedleyStew footer begin";
constexpr auto FooterLatexEnd = "% MedleyStew footer end";

QString alignmentName(Qt::Alignment alignment)
{
    if (alignment.testFlag(Qt::AlignLeft)) return QStringLiteral("left");
    if (alignment.testFlag(Qt::AlignRight)) return QStringLiteral("right");
    return QStringLiteral("center");
}

Qt::Alignment alignmentFromName(const QString& name)
{
    if (name == u"left") return Qt::AlignLeft;
    if (name == u"right") return Qt::AlignRight;
    return Qt::AlignHCenter;
}

QJsonObject contentToJson(const Content& content)
{
    QJsonArray runs;
    for (const auto& run : content.runs) {
        QJsonObject entry;
        switch (run.type) {
        case RunType::Text:
            entry.insert("t", "text");
            entry.insert("v", run.text);
            break;
        case RunType::PageNumber:
            entry.insert("t", "page");
            break;
        case RunType::TotalPages:
            entry.insert("t", "total");
            break;
        }
        runs.append(entry);
    }
    return QJsonObject{
        {"align", alignmentName(content.alignment)},
        {"runs", runs},
    };
}

std::optional<Content> contentFromJson(const QJsonObject& object)
{
    Content content;
    content.alignment = alignmentFromName(object.value("align").toString("center"));
    const auto runs = object.value("runs");
    if (!runs.isUndefined() && !runs.isArray()) return std::nullopt;
    const auto entries = runs.toArray();
    if (entries.size() > 128) return std::nullopt;
    qsizetype textSize = 0;
    for (const auto& value : entries) {
        if (!value.isObject()) return std::nullopt;
        const auto entry = value.toObject();
        const auto type = entry.value("t").toString();
        Run run;
        if (type == u"text") {
            run.type = RunType::Text;
            run.text = entry.value("v").toString();
            textSize += run.text.size();
            if (textSize > 8192) return std::nullopt;
        } else if (type == u"page") {
            run.type = RunType::PageNumber;
        } else if (type == u"total") {
            run.type = RunType::TotalPages;
        } else {
            return std::nullopt;
        }
        content.runs.append(std::move(run));
    }
    return content;
}

QJsonObject slotToJson(const Slot& slot)
{
    return QJsonObject{
        {"content", contentToJson(slot.content)},
        {"default", slot.linkedToDefault},
        {"previous", slot.linkedToPrevious},
    };
}

std::optional<Slot> slotFromJson(const QJsonObject& object)
{
    Slot slot;
    slot.linkedToPrevious = object.value("previous").toBool(false);
    slot.linkedToDefault = object.value("default").toBool(false);
    const auto content = object.value("content");
    if (!content.isUndefined()) {
        if (!content.isObject()) return std::nullopt;
        const auto decoded = contentFromJson(content.toObject());
        if (!decoded) return std::nullopt;
        slot.content = *decoded;
    }
    return slot;
}

QString numberFormatName(NumberFormat format)
{
    switch (format) {
    case NumberFormat::Arabic: return QStringLiteral("arabic");
    case NumberFormat::LowerRoman: return QStringLiteral("lowerRoman");
    case NumberFormat::UpperRoman: return QStringLiteral("upperRoman");
    }
    return QStringLiteral("arabic");
}

std::optional<NumberFormat> numberFormatFromName(const QString& name)
{
    if (name == u"arabic") return NumberFormat::Arabic;
    if (name == u"lowerRoman") return NumberFormat::LowerRoman;
    if (name == u"upperRoman") return NumberFormat::UpperRoman;
    return std::nullopt;
}

QByteArray sectionProperty(const QTextBlock& block)
{
    return block.blockFormat().property(SectionSettingsProperty).toByteArray();
}

QByteArray sectionProperty(const QTextDocument& document)
{
    return document.rootFrame()->frameFormat().property(SectionSettingsProperty).toByteArray();
}

QString romanNumber(int number, bool upper)
{
    static const std::pair<int, const char*> values[] = {
        {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"},
        {50, "L"}, {40, "XL"}, {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"},
    };
    if (number <= 0 || number > 3999) return QString::number(number);
    QString result;
    for (const auto& [value, symbol] : values) {
        while (number >= value) {
            result += QString::fromLatin1(symbol);
            number -= value;
        }
    }
    return upper ? result : result.toLower();
}

QString latexText(const QString& text)
{
    QString result;
    result.reserve(text.size() + 16);
    for (const QChar ch : text) {
        switch (ch.unicode()) {
        case '\\': result += QStringLiteral("\\textbackslash{}"); break;
        case '{': result += QStringLiteral("\\{"); break;
        case '}': result += QStringLiteral("\\}"); break;
        case '$': result += QStringLiteral("\\$"); break;
        case '&': result += QStringLiteral("\\&"); break;
        case '#': result += QStringLiteral("\\#"); break;
        case '%': result += QStringLiteral("\\%"); break;
        case '_': result += QStringLiteral("\\_"); break;
        case '~': result += QStringLiteral("\\textasciitilde{}"); break;
        case '^': result += QStringLiteral("\\textasciicircum{}"); break;
        default: result += ch; break;
        }
    }
    return result;
}

QString sectionSuffix(int sectionIndex)
{
    QString suffix;
    int value = sectionIndex;
    do {
        suffix.prepend(QChar('A' + value % 26));
        value = value / 26 - 1;
    } while (value >= 0);
    return suffix;
}

QString contentLatex(const Content& content, bool* needsTotalPages)
{
    QString body;
    for (const auto& run : content.runs) {
        switch (run.type) {
        case RunType::Text:
            body += latexText(run.text);
            break;
        case RunType::PageNumber:
            body += QStringLiteral("\\thepage");
            break;
        case RunType::TotalPages:
            body += QStringLiteral("\\pageref{MedleyLastPage}");
            if (needsTotalPages) *needsTotalPages = true;
            break;
        }
    }
    return QStringLiteral("\\makebox[\\textwidth][%1]{%2}")
        .arg(content.alignment.testFlag(Qt::AlignLeft) ? QStringLiteral("l")
            : content.alignment.testFlag(Qt::AlignRight) ? QStringLiteral("r") : QStringLiteral("c"),
            body);
}

QList<QTextBlock> sectionBreakBlocks(const QTextDocument& document)
{
    QList<QTextBlock> blocks;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (isSectionBreak(block)) {
            blocks.append(block);
        }
    }
    return blocks;
}

Content effectiveFooter(const QTextDocument& document, const QList<Section>& all,
    int sectionIndex, Variant variant, int depth = 0)
{
    if (sectionIndex < 0 || sectionIndex >= all.size() || depth > all.size() + 2) {
        return {};
    }
    const auto& current = all.at(sectionIndex);
    const Slot* slot = &current.footer;
    if (variant == Variant::First) slot = &current.footerFirst;
    else if (variant == Variant::Even) slot = &current.footerEven;
    if (sectionIndex > 0 && slot->linkedToPrevious) {
        return effectiveFooter(document, all, sectionIndex - 1, variant, depth + 1);
    }
    if (variant != Variant::Default && slot->linkedToDefault) {
        return effectiveFooter(document, all, sectionIndex, Variant::Default, depth + 1);
    }
    Q_UNUSED(document);
    return slot->content;
}

QString slotPreview(const Section& section, Variant variant)
{
    const Slot* slot = &section.footer;
    if (variant == Variant::First) slot = &section.footerFirst;
    else if (variant == Variant::Even) slot = &section.footerEven;
    return slot->content.templateText();
}

}

bool Content::isEmpty() const
{
    for (const auto& run : runs) {
        if (run.type != RunType::Text || !run.text.isEmpty()) {
            return false;
        }
    }
    return true;
}

QString Content::plainText(int pageNumber, int totalPages, NumberFormat format) const
{
    QString text;
    for (const auto& run : runs) {
        switch (run.type) {
        case RunType::Text:
            text += run.text;
            break;
        case RunType::PageNumber:
            text += formatPageNumber(pageNumber, format);
            break;
        case RunType::TotalPages:
            text += formatPageNumber(totalPages, format);
            break;
        }
    }
    return text;
}

QString Content::templateText() const
{
    QString text;
    for (const auto& run : runs) {
        switch (run.type) {
        case RunType::Text:
            text += run.text;
            break;
        case RunType::PageNumber:
            text += QStringLiteral("{PAGE}");
            break;
        case RunType::TotalPages:
            text += QStringLiteral("{NUMPAGES}");
            break;
        }
    }
    return text;
}

Section defaultSection()
{
    Section section;
    section.footer.content.runs.append(Run{RunType::PageNumber, {}});
    section.footerFirst.linkedToDefault = true;
    section.footerEven.linkedToDefault = true;
    return section;
}

Section blankSection()
{
    Section section;
    section.numbering.enabled = false;
    section.footerFirst.linkedToDefault = true;
    section.footerEven.linkedToDefault = true;
    return section;
}

Section newSectionAfter(const Section& previous)
{
    Section section;
    section.differentFirstPage = previous.differentFirstPage;
    section.differentOddEven = previous.differentOddEven;
    section.numbering.enabled = previous.numbering.enabled;
    section.numbering.start = 0;
    section.numbering.format = previous.numbering.format;
    section.footer.linkedToPrevious = true;
    section.footerFirst.linkedToPrevious = true;
    section.footerEven.linkedToPrevious = true;
    return section;
}

int sectionCount(const QTextDocument& document)
{
    int count = 1;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (isSectionBreak(block)) ++count;
    }
    return count;
}

int sectionIndexAt(const QTextDocument& document, int position)
{
    const auto target = document.findBlock(qBound(0, position, qMax(0, document.characterCount() - 1)));
    if (!target.isValid()) return 0;
    int index = 0;
    for (auto block = document.begin(); block.isValid() && block.position() <= target.position(); block = block.next()) {
        if (isSectionBreak(block)) ++index;
    }
    return index;
}

Section section(const QTextDocument& document, int index)
{
    if (index <= 0) {
        const auto data = sectionProperty(document);
        if (data.isEmpty()) return defaultSection();
        return decodeSection(data).value_or(defaultSection());
    }
    int current = 0;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (!isSectionBreak(block)) continue;
        ++current;
        if (current == index) {
            const auto data = sectionProperty(block);
            if (data.isEmpty()) return newSectionAfter(defaultSection());
            return decodeSection(data).value_or(newSectionAfter(defaultSection()));
        }
    }
    return defaultSection();
}

QList<Section> sections(const QTextDocument& document)
{
    QList<Section> result;
    result.append(section(document, 0));
    int index = 0;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (!isSectionBreak(block)) continue;
        ++index;
        result.append(section(document, index));
    }
    return result;
}

void setSection(QTextDocument& document, int index, const Section& value)
{
    const auto data = encodeSection(value);
    if (index <= 0) {
        auto* root = document.rootFrame();
        auto format = root->frameFormat();
        if (format.property(SectionSettingsProperty).toByteArray() == data) return;
        format.setProperty(SectionSettingsProperty, data);
        root->setFrameFormat(format);
        return;
    }
    int current = 0;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        if (!isSectionBreak(block)) continue;
        ++current;
        if (current != index) continue;
        auto format = block.blockFormat();
        if (format.property(SectionSettingsProperty).toByteArray() == data) return;
        format.setProperty(SectionSettingsProperty, data);
        QTextCursor cursor(block);
        cursor.setBlockFormat(format);
        return;
    }
}

void setInitialSection(QTextDocument& document, const Section& value)
{
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    format.setProperty(SectionSettingsProperty, encodeSection(value));
    root->setFrameFormat(format);
}

bool isSectionBreak(const QTextBlock& block)
{
    return block.isValid() && block.blockFormat().boolProperty(SectionBreakProperty);
}

bool isBlankSectionSetup(const Section& value)
{
    return value == blankSection();
}

bool hasSectionsOrPageSetup(const QTextDocument& document)
{
    return sectionCount(document) > 1 || !isBlankSectionSetup(section(document, 0));
}

Content effectiveFooterContent(const QTextDocument& document, int sectionIndex, Variant variant)
{
    auto all = sections(document);
    return effectiveFooter(document, all, sectionIndex, variant);
}

QList<PageInfo> pageInfos(const QTextDocument& document)
{
    const int count = qMax(1, document.pageCount());
    const auto all = sections(document);
    const auto breaks = sectionBreakBlocks(document);
    QList<int> startPages{0};
    const qreal stride = document.pageSize().height();
    auto* layout = document.documentLayout();
    for (const auto& block : breaks) {
        int page = 0;
        if (stride > 0) {
            const qreal top = layout->blockBoundingRect(block).top();
            page = qBound(0, int(top / stride), count - 1);
        }
        startPages.append(qMax(startPages.last(), page));
    }
    QList<PageInfo> infos;
    const bool enabled = all.isEmpty() ? true : all.first().numbering.enabled;
    for (int page = 0; page < count; ++page) {
        infos.append(PageInfo{0, 0, page + 1, all.value(0).numbering.format, enabled});
    }
    int previousNumber = 0;
    for (int index = 0; index < all.size(); ++index) {
        const auto& current = all.at(index);
        const int first = startPages.value(index, count - 1);
        const int next = index + 1 < startPages.size() ? startPages.at(index + 1) : count;
        const int last = qMin(count, next);
        if (first >= last) continue;
        int number = current.numbering.start > 0 ? current.numbering.start
            : index == 0 ? 1 : previousNumber + 1;
        for (int page = first; page < last; ++page) {
            infos[page] = PageInfo{index, first, number, current.numbering.format, enabled};
            previousNumber = number;
            ++number;
        }
    }
    return infos;
}

Content pageFooter(const QTextDocument& document, int pageIndex)
{
    const auto all = sections(document);
    if (all.isEmpty()) return {};
    const auto first = all.first();
    if (!first.numbering.enabled) return {};
    const auto infos = pageInfos(document);
    if (pageIndex < 0 || pageIndex >= infos.size()) return {};
    const auto info = infos.at(pageIndex);
    Variant variant = Variant::Default;
    if (first.differentFirstPage && pageIndex == info.sectionFirstPage) {
        variant = Variant::First;
    } else if (first.differentOddEven && info.pageNumber % 2 == 0) {
        variant = Variant::Even;
    }
    return effectiveFooter(document, all, info.sectionIndex, variant);
}

void paintFooter(QPainter& painter, const QTextDocument& document, int pageIndex,
    const QRectF& paperRect, qreal margin, qreal pixelsPerPoint)
{
    const auto content = pageFooter(document, pageIndex);
    if (content.isEmpty()) return;
    const auto infos = pageInfos(document);
    if (pageIndex < 0 || pageIndex >= infos.size()) return;
    const auto& info = infos.at(pageIndex);
    const int total = qMax(1, document.pageCount());
    const QString text = content.plainText(info.pageNumber, total, info.format);
    if (text.isEmpty()) return;

    QFont font;
    font.setFamilies({QStringLiteral("Times New Roman"), QStringLiteral("SimSun")});
    font.setPointSizeF(10.5);
    const QFontMetricsF metrics(font, painter.device());
    const qreal available = qMax(0.0, paperRect.width() - 2.0 * margin);
    const qreal x = content.alignment.testFlag(Qt::AlignLeft) ? paperRect.left() + margin
        : content.alignment.testFlag(Qt::AlignRight) ? paperRect.left() + margin + available - metrics.horizontalAdvance(text)
        : paperRect.left() + margin + (available - metrics.horizontalAdvance(text)) / 2.0;
    const qreal baseline = paperRect.bottom() - 42.0 * pixelsPerPoint;
    painter.save();
    painter.setClipRect(paperRect);
    painter.setFont(font);
    painter.setPen(QColor(QStringLiteral("#202a27")));
    painter.drawText(QPointF(x, baseline), text);
    painter.restore();
}

QString formatPageNumber(int number, NumberFormat format)
{
    switch (format) {
    case NumberFormat::Arabic:
        return QString::number(number);
    case NumberFormat::LowerRoman:
        return romanNumber(number, false);
    case NumberFormat::UpperRoman:
        return romanNumber(number, true);
    }
    return QString::number(number);
}

QString footerLatex(const QTextDocument& document)
{
    const auto all = sections(document);
    if (all.isEmpty() || !all.first().numbering.enabled) return {};
    bool any = false;
    bool needsTotal = false;
    QList<Content> defaults;
    QList<Content> firsts;
    QList<Content> evens;
    for (int index = 0; index < all.size(); ++index) {
        auto def = effectiveFooter(document, all, index, Variant::Default);
        auto first = effectiveFooter(document, all, index, Variant::First);
        auto even = effectiveFooter(document, all, index, Variant::Even);
        any |= !def.isEmpty() || !first.isEmpty() || !even.isEmpty();
        defaults.append(def);
        firsts.append(first);
        evens.append(even);
    }
    if (!any) return {};

    QString result;
    result += QString::fromLatin1(FooterLatexBegin) + u'\n';
    result += QStringLiteral("\\makeatletter\n");
    result += QStringLiteral("\\providecommand\\MedleyFooterDefault{}\n");
    result += QStringLiteral("\\providecommand\\MedleyFooterFirst{}\n");
    result += QStringLiteral("\\providecommand\\MedleyFooterEven{}\n");
    for (int index = 0; index < all.size(); ++index) {
        const auto suffix = sectionSuffix(index);
        result += QStringLiteral("\\newcommand\\MedleyFootD%1{%2}\n")
            .arg(suffix, contentLatex(defaults.at(index), &needsTotal));
        result += QStringLiteral("\\newcommand\\MedleyFootF%1{%2}\n")
            .arg(suffix, contentLatex(firsts.at(index), &needsTotal));
        result += QStringLiteral("\\newcommand\\MedleyFootE%1{%2}\n")
            .arg(suffix, contentLatex(evens.at(index), &needsTotal));
    }
    result += QStringLiteral(
        "\\def\\ps@Medley{\\let\\@mkboth\\@gobbletwo\\def\\@oddhead{}\\let\\@evenhead\\@oddhead"
        "\\def\\@oddfoot{\\MedleyFooterDefault}\\def\\@evenfoot{\\MedleyFooterEven}}\n"
        "\\def\\ps@MedleyFirst{\\let\\@mkboth\\@gobbletwo\\def\\@oddhead{}\\let\\@evenhead\\@oddhead"
        "\\def\\@oddfoot{\\MedleyFooterFirst}\\let\\@evenfoot\\@oddfoot}\n"
        "\\makeatother\n"
        "\\pagestyle{Medley}\n");
    for (int index = 0; index < all.size(); ++index) {
        const auto& current = all.at(index);
        const auto suffix = sectionSuffix(index);
        result += QStringLiteral("\\newcommand\\MedleySection%1{%\n").arg(suffix);
        if (current.numbering.start > 0) {
            result += QStringLiteral("  \\setcounter{page}{%1}%\n").arg(current.numbering.start);
        }
        const auto pageCommand = current.numbering.format == NumberFormat::LowerRoman ? QStringLiteral("\\roman{page}")
            : current.numbering.format == NumberFormat::UpperRoman ? QStringLiteral("\\Roman{page}")
            : QStringLiteral("\\arabic{page}");
        result += QStringLiteral("  \\renewcommand\\thepage{%1}%\n").arg(pageCommand);
        result += QStringLiteral("  \\let\\MedleyFooterDefault\\MedleyFootD%1%\n").arg(suffix);
        result += QStringLiteral("  \\let\\MedleyFooterFirst\\MedleyFootF%1%\n").arg(suffix);
        result += QStringLiteral("  \\let\\MedleyFooterEven\\MedleyFootE%1%\n").arg(suffix);
        if (all.first().differentFirstPage) {
            result += QStringLiteral("  \\thispagestyle{MedleyFirst}%\n");
        }
        result += QStringLiteral("}\n");
    }
    result += QString::fromLatin1(FooterLatexEnd) + u'\n';
    Q_UNUSED(needsTotal);
    return result;
}

bool needsLastPageLabel(const QTextDocument& document)
{
    const auto all = sections(document);
    if (all.isEmpty() || !all.first().numbering.enabled) return false;
    const auto hasTotal = [](const Content& content) {
        return std::ranges::any_of(content.runs, [](const Run& run) { return run.type == RunType::TotalPages; });
    };
    for (int index = 0; index < all.size(); ++index) {
        if (hasTotal(effectiveFooter(document, all, index, Variant::Default))
            || hasTotal(effectiveFooter(document, all, index, Variant::First))
            || hasTotal(effectiveFooter(document, all, index, Variant::Even))) {
            return true;
        }
    }
    return false;
}

QString sectionLatexCommand(int sectionIndex)
{
    return QStringLiteral("\\MedleySection") + sectionSuffix(qMax(0, sectionIndex));
}

QString lastPageLabelLatex()
{
    return QStringLiteral("\\label{MedleyLastPage}\n");
}

QByteArray encodeSection(const Section& value)
{
    const QJsonObject object{
        {"differentFirstPage", value.differentFirstPage},
        {"differentOddEven", value.differentOddEven},
        {"footer", slotToJson(value.footer)},
        {"footerEven", slotToJson(value.footerEven)},
        {"footerFirst", slotToJson(value.footerFirst)},
        {"numbering", QJsonObject{
            {"enabled", value.numbering.enabled},
            {"format", numberFormatName(value.numbering.format)},
            {"start", value.numbering.start},
        }},
    };
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

std::optional<Section> decodeSection(const QByteArray& data)
{
    const auto document = QJsonDocument::fromJson(data);
    if (!document.isObject()) return std::nullopt;
    const auto object = document.object();
    Section result;
    result.differentFirstPage = object.value("differentFirstPage").toBool(false);
    result.differentOddEven = object.value("differentOddEven").toBool(false);
    const auto numbering = object.value("numbering");
    if (!numbering.isObject()) return std::nullopt;
    const auto numberObject = numbering.toObject();
    result.numbering.enabled = numberObject.value("enabled").toBool(true);
    const auto format = numberFormatFromName(numberObject.value("format").toString("arabic"));
    if (!format) return std::nullopt;
    result.numbering.format = *format;
    const int start = numberObject.value("start").toInt(0);
    if (start < 0 || start > 99999) return std::nullopt;
    result.numbering.start = start;
    for (const auto* key : {"footer", "footerFirst", "footerEven"}) {
        const auto value = object.value(QLatin1String(key));
        if (!value.isObject()) return std::nullopt;
        const auto slot = slotFromJson(value.toObject());
        if (!slot) return std::nullopt;
        if (qstrcmp(key, "footer") == 0) result.footer = *slot;
        else if (qstrcmp(key, "footerFirst") == 0) result.footerFirst = *slot;
        else result.footerEven = *slot;
    }
    return result;
}

QString encodeSectionBase64(const Section& value)
{
    return QString::fromLatin1(encodeSection(value).toBase64());
}

std::optional<Section> decodeSectionBase64(QStringView text)
{
    const auto bytes = QByteArray::fromBase64(text.toLatin1());
    if (bytes.size() > 64 * 1024) return std::nullopt;
    return decodeSection(bytes);
}

}
