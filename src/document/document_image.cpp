#include "document_image.h"

#include "note_styles.h"
#include "formats/medley/medley_file.h"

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
const QString ImageScheme = QStringLiteral("medley:/");
constexpr qreal MaxHeight = 0.94;

}

QImage DocumentImage::decode(const QByteArray& bytes, QByteArray* extension)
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
    if (qMax(size.width(), size.height()) > 1600) {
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
    return DocumentImage{name.mid(ImageScheme.size()), format.intProperty(Width), Qt::Alignment(format.intProperty(Alignment))};
}

std::optional<DocumentImage> DocumentImage::standalone(const QTextBlock& block)
{
    if (!block.isValid() || block.length() != 2) {
        return {};
    }
    const auto fragment = block.begin().fragment();
    return fromFormat(fragment.charFormat());
}

void DocumentImage::insert(QTextCursor& cursor, const QImage& image) const
{
    const auto name = ImageScheme + path;
    cursor.document()->addResource(QTextDocument::ImageResource, QUrl(name), image);
    const auto page = NoteStyles::pageLayout();
    const qreal targetWidth = (page.width - 2 * page.margin) * 4 / 3 * width / 100;
    const qreal heightLimit = (page.height - 2 * page.margin) * 4 / 3 * MaxHeight;
    const qreal ratio = qreal(image.width()) / image.height();
    const qreal displayWidth = qMin(targetWidth, heightLimit * ratio);
    QTextImageFormat format;
    format.setName(name);
    format.setWidth(displayWidth);
    format.setHeight(displayWidth / ratio);
    format.setProperty(Width, width);
    format.setProperty(Alignment, int(alignment));
    cursor.insertImage(format);
}

void DocumentImage::alignBlock(QTextCursor cursor) const
{
    if (auto* list = cursor.currentList()) {
        list->remove(cursor.block());
    }
    auto format = cursor.blockFormat();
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
    return QStringLiteral("\\%1{%2}{%3}{%4}")
        .arg(standalone ? QStringLiteral("MedleyImage") : QStringLiteral("MedleyPicture"))
        .arg(width).arg(align).arg(path);
}

std::optional<DocumentImage> DocumentImage::readLatex(QStringView& input, bool standalone)
{
    static const QRegularExpression pattern(QStringLiteral(R"(\A\\(MedleyImage|MedleyPicture)\{([1-9][0-9]{0,2})\}\{([lcr])\}\{([^{}]+)\})"));
    const auto match = pattern.match(input.left(230).toString());
    if (!match.hasMatch() || (match.captured(1) == QStringLiteral("MedleyImage")) != standalone) {
        return {};
    }
    const int width = match.captured(2).toInt();
    const auto path = match.captured(4);
    if (width > 100 || !MedleyFile::isResourcePath(path)) {
        return {};
    }
    const auto align = match.captured(3);
    input = input.sliced(match.capturedEnd());
    return DocumentImage{path, width, align == QStringLiteral("l") ? Qt::AlignLeft
        : align == QStringLiteral("r") ? Qt::AlignRight : Qt::AlignHCenter};
}

const QString& DocumentImage::latexDefinitions()
{
    static const auto definitions = QStringLiteral(
        "\\usepackage{graphicx}\n"
        "\\newcommand{\\MedleyPicture}[3]{\\includegraphics[width=\\dimexpr\\textwidth*#1/100\\relax,height=.94\\textheight,keepaspectratio]{#3}}\n"
        "\\newcommand{\\MedleyImage}[3]{\\par\\noindent\\makebox[\\textwidth][#2]{\\MedleyPicture{#1}{#2}{#3}}\\par}\n");
    return definitions;
}
