#include "image_clipboard.h"

#include <QJsonDocument>
#include <QMimeData>
#include <QTextBlock>
#include <QTextImageFormat>

namespace {

const auto Format = QStringLiteral("application/x-medleystew-picture");

}

void ImageClipboard::write(QMimeData& data, const QTextCursor& selection)
{
    auto image = DocumentImage::fromFormat(DocumentImage::selectedFormat(selection));
    if (!image) return;
    if (selection.blockFormat().boolProperty(DocumentImage::LegacyLayout) && DocumentImage::standalone(selection.block())) {
        image->independent = true;
    }
    QJsonObject metadata{{QStringLiteral("image"), image->latex(false)}};
    const auto styles = ImageStyles::library(*selection.document());
    const auto preset = styles.constFind(ImageStyles::styleId(selection));
    if (preset != styles.cend()) {
        metadata.insert(QStringLiteral("style"), QString::fromUtf8(ImageStyles::encodeStyle(preset.value())));
    }
    data.setData(Format, QJsonDocument(metadata).toJson(QJsonDocument::Compact));
}

std::optional<ImageClipboard> ImageClipboard::read(const QMimeData& data)
{
    const auto bytes = data.data(Format);
    if (bytes.isEmpty() || bytes.size() > 4096) return {};
    const auto metadata = QJsonDocument::fromJson(bytes).object();
    const auto source = metadata.value(QStringLiteral("image")).toString();
    QStringView input(source);
    auto image = DocumentImage::readWrappedLatex(input);
    if (!image) {
        image = DocumentImage::readLatex(input, false);
        if (!image || !input.isEmpty()) return {};
    }
    auto preset = ImageStyles::decodeStyle(metadata.value(QStringLiteral("style")).toString().toUtf8());
    const auto layout = image->wrapped ? ImageStyle::Wrap : image->independent ? ImageStyle::Paragraph : ImageStyle::Inline;
    if (preset && preset->layout != layout) preset.reset();
    return ImageClipboard{std::move(*image), std::move(preset)};
}
