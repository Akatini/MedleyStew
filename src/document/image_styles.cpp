#include "image_styles.h"

#include "document_break.h"
#include "document_image.h"
#include "formats/word_note.h"
#include "note_styles.h"
#include "style_order.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>
#include <QUuid>

#include <algorithm>

namespace {

constexpr int LibraryProperty = QTextFormat::UserProperty + 25;
constexpr int StyleProperty = QTextFormat::UserProperty + 26;
constexpr int OverridesProperty = QTextFormat::UserProperty + 27;
constexpr int LayoutSplitProperty = QTextFormat::UserProperty + 30;
constexpr int InlineOffsetProperty = QTextFormat::UserProperty + 31;
constexpr int OrderProperty = QTextFormat::UserProperty + 34;
constexpr int OverrideMask = ImageStyles::Alignment | ImageStyles::Spacing;

ImageStyles::Library factoryStyles()
{
    return {
        {ImageStyles::InlinePreset, {QCoreApplication::translate("ImageStyles", "行内小图"), ImageStyle::Inline}},
        {ImageStyles::ParagraphPreset, {QCoreApplication::translate("ImageStyles", "正文插图"), ImageStyle::Paragraph, Qt::AlignHCenter}},
        {3, {QCoreApplication::translate("ImageStyles", "右侧环绕"), ImageStyle::Wrap, Qt::AlignRight, 8}},
    };
}

bool valid(const ImageStyle& style)
{
    return !style.name.trimmed().isEmpty() && style.name.size() <= 48
        && (style.layout == ImageStyle::Inline || style.layout == ImageStyle::Paragraph || style.layout == ImageStyle::Wrap)
        && style.spacing >= 0 && style.spacing <= 36
        && (style.alignment == Qt::AlignLeft || style.alignment == Qt::AlignRight
            || (style.layout != ImageStyle::Wrap && style.alignment == Qt::AlignHCenter)
            || (style.layout == ImageStyle::Inline && !style.alignment));
}

QJsonArray styleFields(int id, const ImageStyle& style)
{
    return {id, style.name, int(style.layout), int(style.alignment), style.spacing};
}

QJsonArray encode(const ImageStyles::Library& styles)
{
    QJsonArray result;
    for (auto it = styles.cbegin(); it != styles.cend(); ++it) {
        result.append(styleFields(it.key(), it.value()));
    }
    return result;
}

ImageStyles::Library decode(const QJsonArray& items)
{
    ImageStyles::Library result;
    if (items.size() > 256) {
        return result;
    }
    for (const auto& value : items) {
        const auto item = value.toArray();
        const bool legacy = item.size() == 6;
        if (!legacy && item.size() != 5) {
            return {};
        }
        const int id = item.at(0).toInt();
        const auto layout = ImageStyle::Layout(item.at(2).toInt(-1));
        const auto alignment = legacy && layout == ImageStyle::Inline ? Qt::Alignment{}
            : Qt::Alignment(item.at(legacy ? 4 : 3).toInt(-1));
        const ImageStyle style{item.at(1).toString(), layout, alignment, item.last().toInt(-1)};
        if (id <= 0 || id > 256 || result.contains(id) || !valid(style)) {
            return {};
        }
        result.insert(id, style);
    }
    return result;
}

void store(QTextDocument& document, const ImageStyles::Library& styles)
{
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    format.setProperty(LibraryProperty, QJsonDocument(encode(styles)).toJson(QJsonDocument::Compact));
    root->setFrameFormat(format);
}

struct Occurrence {
    int position;
    QString path;
    QTextImageFormat format;
};

QTextBlock wrapAnchor(QTextCursor cursor)
{
    const auto split = DocumentImage::selectedFormat(cursor).stringProperty(LayoutSplitProperty);
    const auto pictureBlock = cursor.block();
    if (!split.isEmpty() && pictureBlock.blockFormat().stringProperty(LayoutSplitProperty) == split
        && !PageBreak::instance().isBefore(pictureBlock)) {
        const auto previous = pictureBlock.previous();
        if (previous.isValid() && !previous.textList() && !previous.text().trimmed().isEmpty()) return previous;
    }
    for (auto block = cursor.block(); block.isValid(); block = block.next()) {
        if (block.textList()) return {};
        auto text = block.text();
        text.remove(QChar::ObjectReplacementCharacter);
        if (!text.trimmed().isEmpty()) return block;
    }
    return {};
}

QList<Occurrence> occurrences(const QTextDocument& document)
{
    QList<Occurrence> result;
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto format = fragment.charFormat();
            if (const auto image = DocumentImage::fromFormat(format)) {
                for (int offset = 0; offset < fragment.length(); ++offset) {
                    result.append({fragment.position() + offset, image->path, format.toImageFormat()});
                }
            }
        }
    }
    return result;
}

bool joinable(const QTextBlock& right, const QString& split)
{
    // Only rejoin a boundary inserted when this image was separated from its text.
    return right.isValid() && right.previous().isValid() && !PageBreak::instance().isBefore(right)
        && right.blockFormat().stringProperty(LayoutSplitProperty) == split;
}

QTextCursor rejoinPictureParagraph(QTextCursor image, const QString& split)
{
    auto* document = image.document();
    auto block = document->findBlock(image.selectionStart());
    if (split.isEmpty() || !DocumentImage::standalone(block)) return image;

    const bool joinedBefore = joinable(block, split);
    if (joinedBefore) {
        const auto previous = block.previous();
        const auto precedingFormat = previous.blockFormat();
        auto boundary = QTextCursor(previous);
        boundary.movePosition(QTextCursor::EndOfBlock);
        boundary.deleteChar();
        boundary.setBlockFormat(precedingFormat);
        image = DocumentImage::selectAt(document, boundary.position());
        block = boundary.block();
    }

    const auto next = block.next();
    if (joinable(next, split)) {
        auto paragraph = joinedBefore ? block.blockFormat() : next.blockFormat();
        if (!joinedBefore) {
            const auto leading = block.blockFormat();
            paragraph.setPageBreakPolicy(leading.pageBreakPolicy());
            paragraph.setProperty(LayoutSplitProperty, leading.property(LayoutSplitProperty));
        }
        auto boundary = QTextCursor(block);
        boundary.movePosition(QTextCursor::EndOfBlock);
        boundary.deleteChar();
        boundary.setBlockFormat(paragraph);
    }
    return image;
}

QTextCursor separatePicture(QTextCursor image, QString& split)
{
    auto* document = image.document();
    const auto block = document->findBlock(image.selectionStart());
    auto cursor = image;
    cursor.setPosition(image.selectionStart());
    const bool hasLeadingText = !cursor.atBlockStart();
    const bool hasFollowingText = image.selectionEnd() < block.position() + block.length() - 1;
    const auto paragraph = cursor.blockFormat();
    const auto text = cursor.blockCharFormat();
    auto separated = paragraph;
    if (hasLeadingText || hasFollowingText) {
        split = QUuid::createUuid().toString(QUuid::Id128);
        separated.setProperty(LayoutSplitProperty, split);
    }
    if (hasLeadingText) {
        cursor.insertBlock(separated, text);
        PageBreak::instance().setBefore(cursor, false);
    }
    const int position = cursor.position();
    if (hasFollowingText) {
        cursor.setPosition(position + 1);
        cursor.insertBlock(separated, text);
        PageBreak::instance().setBefore(cursor, false);
        if (hasLeadingText) WordNote::clearParagraphLink(cursor);
    }
    auto pictureBlock = QTextCursor(document->findBlock(position));
    if (hasLeadingText || hasFollowingText) WordNote::clearParagraphLink(pictureBlock);
    auto layoutFormat = pictureBlock.blockFormat();
    layoutFormat.clearProperty(DocumentImage::LegacyLayout);
    pictureBlock.setBlockFormat(layoutFormat);
    const auto pictureParagraph = document->findBlock(position);
    if (hasLeadingText) NoteStyles::updatePictureParagraph(pictureParagraph.previous());
    if (hasFollowingText) NoteStyles::updatePictureParagraph(pictureParagraph.next());
    return DocumentImage::selectAt(document, position);
}

QTextCursor applyStyle(QTextCursor selection, int id, const ImageStyle& style, int overrides, bool anchorHere = false)
{
    const auto original = DocumentImage::selectedFormat(selection);
    auto image = DocumentImage::fromFormat(original);
    if (!image) {
        return selection;
    }
    const auto preview = image->preview(*selection.document());
    if (preview.isNull()) {
        return selection;
    }
    if (!(overrides & ImageStyles::Spacing)) image->spacing = style.spacing;
    const bool wasIndependent = image->independent || selection.blockFormat().boolProperty(DocumentImage::LegacyLayout);
    const bool wasWrapped = image->wrapped;
    image->independent = style.layout == ImageStyle::Paragraph;
    image->wrapped = style.layout == ImageStyle::Wrap;
    const auto currentAlignment = wasWrapped || wasIndependent ? image->alignment : image->inlineAlignment;
    auto alignment = overrides & ImageStyles::Alignment ? currentAlignment : style.alignment;
    if (image->wrapped && alignment != Qt::AlignLeft && alignment != Qt::AlignRight) alignment = style.alignment;
    image->alignment = (image->independent || image->wrapped) && alignment ? alignment : Qt::AlignHCenter;
    image->inlineAlignment = style.layout == ImageStyle::Inline ? alignment : Qt::Alignment{};
    if (image->wrapped) {
        image->extent = image->wordExtent(preview);
        image->width = 60;
    }

    QTextCursor edit(selection.document());
    edit.beginEditBlock();
    auto* document = selection.document();
    auto split = original.stringProperty(LayoutSplitProperty);
    int inlineOffset = original.intProperty(InlineOffsetProperty);
    if (wasIndependent && !image->independent) {
        selection = rejoinPictureParagraph(selection, split);
        split.clear();
        auto paragraph = selection.blockFormat();
        paragraph.clearProperty(DocumentImage::LegacyLayout);
        selection.setBlockFormat(paragraph);
    }
    if (wasWrapped && !image->wrapped && inlineOffset > 0) {
        const auto block = document->findBlock(selection.selectionStart());
        auto target = QTextCursor(block);
        const int offset = qMin(inlineOffset + 1, block.length() - 1);
        target.setPosition(block.position() + offset);
        const auto text = block.text();
        if (offset < text.size() && text.at(offset).isLowSurrogate()) target.setPosition(target.position() - 1);
        selection.removeSelectedText();
        const int restored = target.position();
        target.insertImage(image->format(preview, target.blockFormat(), document));
        selection = DocumentImage::selectAt(document, restored);
    }
    const auto source = selection.block();
    const auto destination = image->wrapped && !wasWrapped ? (anchorHere ? source : wrapAnchor(selection)) : QTextBlock{};
    if (image->independent) selection = separatePicture(selection, split);
    auto format = image->format(preview, selection.blockFormat(), document);
    if (id > 0) {
        const auto preset = ImageStyles::library(*document).value(id);
        const auto effectiveAlignment = image->wrapped || image->independent ? image->alignment : image->inlineAlignment;
        if (effectiveAlignment != preset.alignment) overrides |= ImageStyles::Alignment;
        if (image->spacing != preset.spacing) overrides |= ImageStyles::Spacing;
        format.setProperty(StyleProperty, id);
        format.setProperty(OverridesProperty, overrides & OverrideMask);
    }
    if (!split.isEmpty()) format.setProperty(LayoutSplitProperty, split);
    if (image->wrapped && !wasWrapped) inlineOffset = source == destination ? selection.selectionStart() - source.position() : 0;
    if (image->wrapped && inlineOffset > 0) format.setProperty(InlineOffsetProperty, inlineOffset);
    if (image->wrapped && !wasWrapped && destination.isValid() && selection.selectionStart() != destination.position()) {
        selection.removeSelectedText();
        const int anchor = destination.position();
        selection.setPosition(anchor);
        DocumentImage::insertFormat(selection, format);
        selection = DocumentImage::selectAt(selection.document(), anchor);
    } else {
        DocumentImage::replace(selection, format);
    }
    if (image->wrapped && source.isValid() && source != selection.block()) {
        NoteStyles::updatePictureParagraph(source);
    }
    if (wasIndependent || image->independent) {
        const auto block = selection.block();
        NoteStyles::applyStyle(QTextCursor(block), NoteStyles::styleOf(block), NoteStyles::wordStyleOf(block), NoteStyles::styleIdOf(block));
    }
    NoteStyles::updatePictureParagraph(selection.block());
    edit.endEditBlock();
    return selection;
}

}

ImageStyles::Library ImageStyles::library(const QTextDocument& document)
{
    const auto data = document.rootFrame()->frameFormat().property(LibraryProperty).toByteArray();
    return data.isEmpty() ? factoryStyles() : decode(QJsonDocument::fromJson(data).array());
}

ImageStyle ImageStyles::current(const QTextCursor& cursor)
{
    ImageStyle result;
    if (const auto image = DocumentImage::fromFormat(DocumentImage::selectedFormat(cursor))) {
        result.layout = image->wrapped ? ImageStyle::Wrap
            : image->independent || cursor.blockFormat().boolProperty(DocumentImage::LegacyLayout) ? ImageStyle::Paragraph : ImageStyle::Inline;
        result.alignment = result.layout == ImageStyle::Inline ? image->inlineAlignment : image->alignment;
        result.spacing = image->spacing;
    }
    return result;
}

int ImageStyles::styleId(const QTextCursor& image)
{
    return DocumentImage::selectedFormat(image).intProperty(StyleProperty);
}

bool ImageStyles::canApply(const QTextCursor& cursor, const ImageStyle& style)
{
    if (cursor.isNull()) return false;
    if (style.layout != ImageStyle::Wrap) return true;
    const auto block = cursor.block();
    const auto image = DocumentImage::fromFormat(DocumentImage::selectedFormat(cursor));
    if (!image) return false;
    if (block.textList()) return false;
    if (image->wrapped) return true;
    const auto anchor = wrapAnchor(cursor);
    if (!anchor.isValid()) return false;
    for (const auto& run : NoteStyles::runsOf(anchor)) {
        if (run.image && run.image->wrapped) return false;
    }
    return true;
}

int ImageStyles::save(QTextDocument& document, int id, const ImageStyle& style)
{
    if (!valid(style)) {
        return 0;
    }
    auto styles = library(document);
    if (id <= 0) {
        id = 1;
        while (styles.contains(id)) ++id;
    }
    if (id > 256) {
        return 0;
    }
    if (styles.contains(id) && styles.value(id) == style) {
        return id;
    }
    const auto images = occurrences(document);
    QSet<int> wrapAnchors;
    for (const auto& occurrence : images) {
        if (occurrence.format.intProperty(StyleProperty) != id) continue;
        const auto selection = DocumentImage::selectAt(&document, occurrence.position);
        if (!canApply(selection, style)) return 0;
        if (style.layout == ImageStyle::Wrap) {
            const auto current = DocumentImage::fromFormat(occurrence.format);
            const int anchor = current->wrapped ? selection.block().position() : wrapAnchor(selection).position();
            if (wrapAnchors.contains(anchor)) return 0;
            wrapAnchors.insert(anchor);
        }
    }
    const auto previous = styles.value(id);
    QTextCursor transaction(&document);
    transaction.beginEditBlock();
    styles.insert(id, style);
    store(document, styles);
    if (previous.layout != style.layout || previous.alignment != style.alignment
        || previous.spacing != style.spacing) {
        for (auto it = images.crbegin(); it != images.crend(); ++it) {
            if (it->format.intProperty(StyleProperty) == id) {
                applyStyle(DocumentImage::selectAt(&document, it->position), id, style, it->format.intProperty(OverridesProperty));
            }
        }
    }
    transaction.endEditBlock();
    return id;
}

QTextCursor ImageStyles::apply(QTextCursor image, int id)
{
    if (image.isNull()) return image;
    const auto styles = library(*image.document());
    const auto style = styles.constFind(id);
    return style == styles.cend() || !canApply(image, style.value()) ? image : applyStyle(image, id, style.value(), 0);
}

QTextCursor ImageStyles::applyLayout(QTextCursor image, const ImageStyle& style)
{
    if (!canApply(image, style)) return image;
    const int id = styleId(image);
    const auto preset = library(*image.document()).value(id);
    const int binding = id > 0 && style.layout == preset.layout ? id : 0;
    return applyStyle(image, binding, style, 0);
}

QTextCursor ImageStyles::insert(QTextCursor cursor, DocumentImage image, const QImage& preview,
    const ImageStyle& layout, int styleId)
{
    auto* document = cursor.document();
    const auto originalBlock = document->findBlock(cursor.selectionStart());
    cursor.beginEditBlock();
    cursor.removeSelectedText();
    if (layout.layout == ImageStyle::Wrap) {
        const auto block = cursor.block();
        const auto runs = NoteStyles::runsOf(block);
        if (block.textList() || std::ranges::any_of(runs, [](const NoteStyles::Run& run) {
                return run.image && (run.image->wrapped || run.image->independent);
            }) || block.blockFormat().boolProperty(DocumentImage::LegacyLayout)) {
            cursor.movePosition(QTextCursor::EndOfBlock);
            cursor.insertBlock(QTextBlockFormat{}, QTextCharFormat{});
            NoteStyles::applyStyle(cursor, NoteStyles::Style::Body);
            WordNote::clearParagraphLink(cursor);
        }
        cursor.movePosition(QTextCursor::StartOfBlock);
    }
    image.wrapped = image.independent = false;
    image.inlineAlignment = {};
    const int position = cursor.position();
    image.insert(cursor, preview);
    const auto selected = DocumentImage::selectAt(document, position);
    const auto result = applyStyle(selected, styleId, layout, 0, true);
    if (originalBlock != result.block()) NoteStyles::updatePictureParagraph(originalBlock);
    cursor.endEditBlock();
    return result;
}

QList<int> ImageStyles::order(const QTextDocument& document)
{
    return StyleOrder::apply(document.rootFrame()->frameFormat().property(OrderProperty).value<QList<int>>(),
        library(document).keys());
}

void ImageStyles::setOrder(QTextDocument& document, const QList<int>& ids)
{
    const auto natural = library(document).keys();
    const auto ordered = StyleOrder::apply(ids, natural);
    if (ordered == order(document)) return;
    auto* root = document.rootFrame();
    auto format = root->frameFormat();
    if (ordered == natural) format.clearProperty(OrderProperty);
    else format.setProperty(OrderProperty, QVariant::fromValue(ordered));
    root->setFrameFormat(format);
}

int ImageStyles::importStyle(QTextDocument& document, ImageStyle style)
{
    const auto styles = library(document);
    const auto name = style.name;
    for (int number = 2; ; ++number) {
        auto match = std::find_if(styles.cbegin(), styles.cend(), [&](const ImageStyle& current) {
            return current.name.compare(style.name, Qt::CaseInsensitive) == 0;
        });
        if (match == styles.cend()) break;
        if (match.value() == style) return match.key();
        const auto suffix = QStringLiteral(" (%1)").arg(number);
        style.name = name.left(48 - suffix.size()) + suffix;
    }
    return save(document, 0, style);
}

QByteArray ImageStyles::encodeStyle(const ImageStyle& style)
{
    return QJsonDocument(styleFields(1, style)).toJson(QJsonDocument::Compact);
}

std::optional<ImageStyle> ImageStyles::decodeStyle(const QByteArray& data)
{
    const auto style = decode(QJsonArray{QJsonDocument::fromJson(data).array()});
    return style.isEmpty() ? std::nullopt : std::optional{style.first()};
}

void ImageStyles::clear(QTextCursor image)
{
    auto format = DocumentImage::selectedFormat(image);
    if (!format.name().isEmpty() && format.hasProperty(StyleProperty)) {
        format.clearProperty(StyleProperty);
        format.clearProperty(OverridesProperty);
        image.setCharFormat(format);
    }
}

void ImageStyles::carryBinding(const QTextImageFormat& original, QTextImageFormat& updated)
{
    if (original.hasProperty(StyleProperty)) {
        updated.setProperty(StyleProperty, original.intProperty(StyleProperty));
        updated.setProperty(OverridesProperty, original.intProperty(OverridesProperty) & OverrideMask);
    }
    for (int property : {LayoutSplitProperty, InlineOffsetProperty}) {
        if (original.hasProperty(property)) updated.setProperty(property, original.property(property));
    }
}

void ImageStyles::clearLayoutTransition(QTextImageFormat& image)
{
    image.clearProperty(LayoutSplitProperty);
    image.clearProperty(InlineOffsetProperty);
}

void ImageStyles::clearLayoutTransition(QTextCursor paragraph)
{
    auto format = paragraph.blockFormat();
    if (!format.hasProperty(LayoutSplitProperty)) return;
    format.clearProperty(LayoutSplitProperty);
    paragraph.setBlockFormat(format);
}

QJsonObject ImageStyles::snapshot(const QTextDocument& document)
{
    const auto styles = library(document);
    const auto images = occurrences(document);
    QMap<QString, int> totals;
    for (const auto& image : images) ++totals[image.path];
    QMap<QString, int> seen;
    QJsonArray links;
    for (const auto& image : images) {
        const int ordinal = seen[image.path]++;
        const int id = image.format.intProperty(StyleProperty);
        if (styles.contains(id)) {
            links.append(QJsonArray{image.path, ordinal, totals.value(image.path), id, image.format.intProperty(OverridesProperty)});
        }
    }
    const auto ordered = order(document);
    const bool reordered = ordered != styles.keys();
    if (links.isEmpty() && !reordered && styles == factoryStyles()) return {};
    QJsonObject data{{QStringLiteral("styles"), encode(styles)}, {QStringLiteral("links"), links}};
    if (reordered) data.insert(QStringLiteral("order"), StyleOrder::encode(ordered));
    return data;
}

void ImageStyles::restore(QTextDocument& document, const QJsonObject& data)
{
    if (data.isEmpty()) return;
    const auto styles = decode(data.value(QStringLiteral("styles")).toArray());
    if (styles.isEmpty()) return;

    QTextCursor transaction(&document);
    transaction.beginEditBlock();
    store(document, styles);
    setOrder(document, StyleOrder::decode(data.value(QStringLiteral("order")).toArray()));
    QMap<QString, QList<Occurrence>> images;
    for (const auto& image : occurrences(document)) images[image.path].append(image);
    for (const auto& value : data.value(QStringLiteral("links")).toArray()) {
        const auto link = value.toArray();
        if (link.size() != 5) continue;
        const auto group = images.constFind(link.at(0).toString());
        const int ordinal = link.at(1).toInt(-1);
        const int count = link.at(2).toInt();
        const int id = link.at(3).toInt();
        if (group == images.cend() || group->size() != count || ordinal < 0 || ordinal >= count || !styles.contains(id)) continue;
        const auto& image = group->at(ordinal);
        auto format = image.format;
        format.setProperty(StyleProperty, id);
        int overrides = link.at(4).toInt() & OverrideMask;
        auto selection = DocumentImage::selectAt(&document, image.position);
        const auto actual = current(selection);
        const auto& preset = styles[id];
        if (actual.layout != preset.layout) continue;
        if (actual.alignment != preset.alignment) overrides |= Alignment;
        if (actual.spacing != preset.spacing) overrides |= Spacing;
        format.setProperty(OverridesProperty, overrides);
        selection.setCharFormat(format);
    }
    transaction.endEditBlock();
}
