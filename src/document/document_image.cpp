#include "document_image.h"

#include "note_styles.h"
#include "formats/medley_file.h"

#include <QBuffer>
#include <QImageReader>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextImageFormat>
#include <QTextList>
#include <QUrl>

namespace {

constexpr int Width = QTextFormat::UserProperty + 20;
constexpr int Alignment = QTextFormat::UserProperty + 21;
constexpr int Extent = QTextFormat::UserProperty + 22;
const QString ImageScheme = QStringLiteral("medley:/");
constexpr qreal MaxHeight = 0.94;

}

QImage DocumentImage::decode(const QByteArray& bytes, QByteArray* extension, bool thumbnail)
{
    QBuffer input;
    input.setData(bytes);
    input.open(QIODevice::ReadOnly);
    QImageReader reader(&input);
    const auto format = reader.format();
    if (format != "png" && format != "jpeg") {
        return {};
    }
    const auto size = reader.size();
    if (!size.isValid() || size.isEmpty() || qint64(size.width()) * size.height() > 40'000'000) {
        return {};
    }
    if (thumbnail && qMax(size.width(), size.height()) > 1600) {
        reader.setScaledSize(size.scaled(1600, 1600, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
    }
    auto image = reader.read();
    if (extension && !image.isNull()) {
        *extension = format == "jpeg" ? "jpg" : "png";
    }
    return image;
}

std::optional<DocumentImage> DocumentImage::fromFormat(const QTextCharFormat& format)
{
    if (!format.isImageFormat() || !format.hasProperty(Width)) {
        return {};
    }
    const auto name = format.toImageFormat().name();
    return DocumentImage{name.mid(ImageScheme.size()), format.intProperty(Width),
        Qt::Alignment(format.intProperty(Alignment)), format.property(Extent).toSize()};
}

std::optional<DocumentImage> DocumentImage::standalone(const QTextBlock& block)
{
    if (!block.isValid() || block.length() != 2) {
        return {};
    }
    const auto fragment = block.begin().fragment();
    return fromFormat(fragment.charFormat());
}

QTextImageFormat DocumentImage::selectedFormat(const QTextCursor& cursor)
{
    if (cursor.selectionEnd() - cursor.selectionStart() != 1) {
        return {};
    }
    auto end = cursor;
    end.setPosition(cursor.selectionEnd());
    const auto format = end.charFormat();
    return fromFormat(format) ? format.toImageFormat() : QTextImageFormat{};
}

void DocumentImage::insert(QTextCursor& cursor, const QImage& image) const
{
    cursor.document()->addResource(QTextDocument::ImageResource, QUrl(ImageScheme + path), image);
    cursor.insertImage(format(image, cursor.blockFormat()));
}

QTextImageFormat DocumentImage::format(const QImage& image, const QTextBlockFormat& paragraph) const
{
    const auto size = QSizeF(wordExtent(image)) / EmuPerPixel;
    const auto limit = displayLimit(paragraph);
    const qreal scale = qMin(1.0, qMin(limit.width() / size.width(), limit.height() / size.height()));
    QTextImageFormat format;
    format.setName(ImageScheme + path);
    format.setWidth(size.width() * scale);
    format.setHeight(size.height() * scale);
    format.setProperty(Width, width);
    format.setProperty(Alignment, int(alignment));
    if (!extent.isEmpty()) {
        format.setProperty(Extent, extent);
    }
    return format;
}

QSizeF DocumentImage::displayLimit(const QTextBlockFormat& paragraph)
{
    const auto page = NoteStyles::pageLayout();
    const qreal availableWidth = qMax(1.0, (page.width - 2 * page.margin) * 4 / 3
        - paragraph.leftMargin() - paragraph.rightMargin() - qMax(0.0, paragraph.textIndent()));
    const qreal availableHeight = (page.height - 2 * page.margin) * 4 / 3 * MaxHeight;
    return {availableWidth, availableHeight};
}

QSize DocumentImage::wordExtent(const QImage& image) const
{
    if (!extent.isEmpty()) {
        return extent;
    }
    const auto page = NoteStyles::pageLayout();
    const qreal targetWidth = (page.width - 2 * page.margin) * EmuPerPoint * width / 100;
    const qreal heightLimit = (page.height - 2 * page.margin) * EmuPerPoint * MaxHeight;
    const qreal ratio = qreal(image.width()) / image.height();
    const qreal displayWidth = qMin(targetWidth, heightLimit * ratio);
    return QSize(qMax(1, qRound(displayWidth)), qMax(1, qRound(displayWidth / ratio)));
}

void DocumentImage::alignBlock(QTextCursor cursor) const
{
    if (auto* list = cursor.currentList()) {
        list->remove(cursor.block());
    }
    auto format = cursor.blockFormat();
    format.setProperty(LegacyLayout, true);
    format.setAlignment(alignment);
    format.setIndent(0);
    format.setTextIndent(0);
    format.setLeftMargin(0);
    format.setRightMargin(0);
    format.setTopMargin(0);
    format.setBottomMargin(0);
    format.setHeadingLevel(0);
    format.setLineHeight(0, QTextBlockFormat::SingleHeight);
    cursor.setBlockFormat(format);
}

QString DocumentImage::latex(bool standalone) const
{
    const QChar align = alignment == Qt::AlignLeft ? u'l' : alignment == Qt::AlignRight ? u'r' : u'c';
    if (!extent.isEmpty()) {
        return QStringLiteral("\\%1{%2}{%3}{%4}{%5}")
            .arg(standalone ? QStringLiteral("MedleySizedImage") : QStringLiteral("MedleySizedPicture"))
            .arg(extent.width()).arg(extent.height()).arg(align).arg(path);
    }
    return QStringLiteral("\\%1{%2}{%3}{%4}")
        .arg(standalone ? QStringLiteral("MedleyImage") : QStringLiteral("MedleyPicture"))
        .arg(width).arg(align).arg(path);
}

std::optional<DocumentImage> DocumentImage::readLatex(QStringView& input, bool standalone)
{
    static const QRegularExpression pattern(QStringLiteral(
        R"(\A\\Medley(Sized)?(Image|Picture)\{([1-9][0-9]{0,9})\}(?:\{([1-9][0-9]{0,9})\})?\{([lcr])\}\{([^{}]+)\})"));
    const auto match = pattern.match(input.left(ProjectStorage::MaxPathLength + 60).toString());
    if (!match.hasMatch() || (match.captured(2) == QStringLiteral("Image")) != standalone) {
        return {};
    }
    const bool sized = match.hasCaptured(1);
    const int width = match.captured(3).toInt();
    const int height = match.captured(4).toInt();
    const auto path = match.captured(6);
    if (width <= 0 || (sized ? height <= 0 : width > 100 || match.hasCaptured(4)) || !MedleyFile::isResourcePath(path)) {
        return {};
    }
    const auto align = match.captured(5);
    input = input.sliced(match.capturedEnd());
    return DocumentImage{path, sized ? 60 : width, align == QStringLiteral("l") ? Qt::AlignLeft
        : align == QStringLiteral("r") ? Qt::AlignRight : Qt::AlignHCenter, sized ? QSize(width, height) : QSize{}};
}

const QString& DocumentImage::latexDefinitions()
{
    static const auto definitions = QStringLiteral(
        "\\usepackage{graphicx}\n"
        "\\newcommand{\\MedleyPicture}[3]{\\includegraphics[width=\\dimexpr\\textwidth*#1/100\\relax,height=.94\\textheight,keepaspectratio]{#3}}\n"
        "\\newcommand{\\MedleyImage}[3]{\\par\\noindent\\makebox[\\textwidth][#2]{\\MedleyPicture{#1}{#2}{#3}}\\par}\n");
    return definitions;
}

const QString& DocumentImage::sizedLatexDefinitions()
{
    static const auto definitions = QStringLiteral(
        "\\newcommand{\\MedleySizedPicture}[4]{\\includegraphics[width=\\dimexpr1bp*#1/12700\\relax,height=\\dimexpr1bp*#2/12700\\relax]{#4}}\n"
        "\\newcommand{\\MedleySizedImage}[4]{\\par\\noindent\\makebox[\\textwidth][#3]{\\MedleySizedPicture{#1}{#2}{#3}{#4}}\\par}\n");
    return definitions;
}
