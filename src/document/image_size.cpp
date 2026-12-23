#include "image_size.h"

#include "document_image.h"
#include "image_styles.h"

#include <QTextBlock>
#include <QTextDocument>
#include <QTextImageFormat>

#include <cmath>

namespace {

constexpr qreal EmuPerCentimetre = 360000.0;
constexpr qreal MinimumPixels = 8.0;

struct SelectedImage {
    int position = 0;
    QTextImageFormat format;
    DocumentImage image;
    QImage preview;
    QTextBlockFormat paragraph;
    QSizeF pixels;
    QSizeF limit;
};

QSizeF pixelSizeOf(const DocumentImage& image, const QTextImageFormat& format, const QImage& preview)
{
    if (!image.extent.isEmpty()) {
        return QSizeF(image.extent) / DocumentImage::EmuPerPixel;
    }
    if (!preview.isNull()) {
        return QSizeF(image.wordExtent(preview)) / DocumentImage::EmuPerPixel;
    }
    const qreal inset = 2 * DocumentImage::previewInset(format);
    return QSizeF(qMax(1.0, format.width() - inset), qMax(1.0, format.height()));
}

QList<SelectedImage> selectedImages(const QTextCursor& cursor)
{
    QList<SelectedImage> result;
    if (!cursor.document() || !cursor.hasSelection()) {
        return result;
    }
    const int start = cursor.selectionStart();
    const int end = cursor.selectionEnd();
    auto* document = cursor.document();
    for (auto block = document->findBlock(start);
         block.isValid() && block.position() < end; block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const int from = qMax(fragment.position(), start);
            const int to = qMin(fragment.position() + fragment.length(), end);
            if (to <= from) continue;
            const auto format = fragment.charFormat();
            const auto image = DocumentImage::fromFormat(format);
            if (!image) continue;
            const auto imageFormat = format.toImageFormat();
            const QImage preview = image->preview(*document);
            const qreal inset = 2 * DocumentImage::previewInset(imageFormat);
            QSizeF limit = DocumentImage::displayLimit(block.blockFormat());
            limit.setWidth(qMax(1.0, limit.width() - inset));
            limit.setHeight(qMax(1.0, limit.height()));
            const QSizeF pixels = pixelSizeOf(*image, imageFormat, preview);
            for (int position = from; position < to; ++position) {
                result.append({position, imageFormat, *image, preview,
                    block.blockFormat(), pixels, limit});
            }
        }
    }
    return result;
}

QSizeF fitLocked(qreal ratio, qreal desiredWidth, const QSizeF& limit)
{
    ratio = ratio > 0 && std::isfinite(ratio) ? ratio : 1.0;
    const qreal maxWidth = qMin(limit.width(), limit.height() * ratio);
    const qreal upper = qMax(1.0, maxWidth);
    qreal width = desiredWidth;
    if (!(width > 0) || !std::isfinite(width)) {
        width = upper;
    }
    width = qBound(qMin(MinimumPixels, upper), width, upper);
    qreal height = width / ratio;
    if (height < MinimumPixels) {
        const qreal candidate = MinimumPixels * ratio;
        if (candidate <= upper) {
            width = candidate;
            height = MinimumPixels;
        }
    }
    return {width, height};
}

qreal clampedPixels(qreal desired, qreal limit)
{
    const qreal upper = qMax(1.0, limit);
    if (!(desired > 0) || !std::isfinite(desired)) {
        return upper;
    }
    return qBound(qMin(MinimumPixels, upper), desired, upper);
}

qreal centimetresToPixels(qreal centimetres)
{
    return centimetres * EmuPerCentimetre / DocumentImage::EmuPerPixel;
}

qreal pixelsToCentimetres(qreal pixels)
{
    return pixels * DocumentImage::EmuPerPixel / EmuPerCentimetre;
}

}

SelectionContent ImageSize::selectionContent(const QTextCursor& cursor)
{
    SelectionContent result;
    if (!cursor.document() || !cursor.hasSelection()) {
        return result;
    }
    const int start = cursor.selectionStart();
    const int end = cursor.selectionEnd();
    for (auto block = cursor.document()->findBlock(start);
         block.isValid() && block.position() < end; block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const int from = qMax(fragment.position(), start);
            const int to = qMin(fragment.position() + fragment.length(), end);
            if (to <= from) continue;
            const auto format = fragment.charFormat();
            if (DocumentImage::fromFormat(format)) {
                result.images += to - from;
                continue;
            }
            const QString text = fragment.text();
            for (int offset = from - fragment.position(); offset < to - fragment.position() && offset < text.size(); ++offset) {
                if (text.at(offset) != QChar::ObjectReplacementCharacter) {
                    ++result.textCharacters;
                }
            }
        }
    }
    return result;
}

ImageSizeState ImageSize::selectionState(const QTextCursor& cursor)
{
    const auto images = selectedImages(cursor);
    ImageSizeState state;
    state.imageCount = images.size();
    if (images.isEmpty()) {
        return state;
    }
    const QSizeF first = images.first().pixels;
    const int firstWidth = qRound(pixelsToCentimetres(first.width()) * 100);
    const int firstHeight = qRound(pixelsToCentimetres(first.height()) * 100);
    state.widthCm = pixelsToCentimetres(first.width());
    state.heightCm = pixelsToCentimetres(first.height());
    state.uniform = true;
    for (const auto& item : images) {
        if (qRound(pixelsToCentimetres(item.pixels.width()) * 100) != firstWidth
            || qRound(pixelsToCentimetres(item.pixels.height()) * 100) != firstHeight) {
            state.uniform = false;
            break;
        }
    }
    return state;
}

QTextCursor ImageSize::resize(QTextCursor cursor, std::optional<qreal> widthCm, std::optional<qreal> heightCm, bool lockRatio)
{
    if ((!widthCm || *widthCm <= 0) && (!heightCm || *heightCm <= 0)) {
        return cursor;
    }
    const auto images = selectedImages(cursor);
    if (images.isEmpty()) {
        return cursor;
    }

    struct Pending {
        int position;
        QTextImageFormat format;
    };
    QList<Pending> pending;
    for (const auto& item : images) {
        const qreal ratio = item.pixels.height() > 0 ? item.pixels.width() / item.pixels.height() : 1.0;
        qreal desiredWidth = item.pixels.width();
        qreal desiredHeight = item.pixels.height();
        if (lockRatio) {
            if (widthCm && *widthCm > 0) {
                desiredWidth = centimetresToPixels(*widthCm);
            } else if (heightCm && *heightCm > 0) {
                desiredWidth = centimetresToPixels(*heightCm) * ratio;
            }
            const auto fitted = fitLocked(ratio, desiredWidth, item.limit);
            desiredWidth = fitted.width();
            desiredHeight = fitted.height();
        } else {
            if (widthCm && *widthCm > 0) {
                desiredWidth = clampedPixels(centimetresToPixels(*widthCm), item.limit.width());
            }
            if (heightCm && *heightCm > 0) {
                desiredHeight = clampedPixels(centimetresToPixels(*heightCm), item.limit.height());
            }
        }

        auto image = item.image;
        image.extent = QSize(qMax(1, qRound(desiredWidth * DocumentImage::EmuPerPixel)),
                             qMax(1, qRound(desiredHeight * DocumentImage::EmuPerPixel)));
        image.width = 60;
        auto updated = image.format(item.preview, item.paragraph, cursor.document());
        ImageStyles::carryBinding(item.format, updated);
        if (updated != item.format) {
            pending.append({item.position, updated});
        }
    }
    if (pending.isEmpty()) {
        return cursor;
    }

    const int start = cursor.selectionStart();
    const int end = cursor.selectionEnd();
    cursor.beginEditBlock();
    for (const auto& item : pending) {
        auto selection = DocumentImage::selectAt(cursor.document(), item.position);
        DocumentImage::replace(selection, item.format);
    }
    cursor.endEditBlock();
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    return cursor;
}
