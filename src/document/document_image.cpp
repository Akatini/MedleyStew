#include "document_image.h"

#include "note_styles.h"
#include "formats/medley_file.h"

#include <QAbstractTextDocumentLayout>
#include <QBuffer>
#include <QImageReader>
#include <QPainter>
#include <QPointer>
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
constexpr int Spacing = QTextFormat::UserProperty + 24;
constexpr int Wrapped = QTextFormat::UserProperty + 28;
constexpr int Independent = QTextFormat::UserProperty + 29;
constexpr int PreviewInset = QTextFormat::UserProperty + 32;
constexpr int InlineAlignment = QTextFormat::UserProperty + 33;
const QString ImageScheme = QStringLiteral("medley:/");
constexpr qreal MaxHeight = 0.94;

class SpacedImageRenderer final : public QObject, public QTextObjectInterface {
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    static void install(QAbstractTextDocumentLayout& layout)
    {
        auto* handler = layout.handlerForObject(QTextFormat::ImageObject);
        if (handler && !dynamic_cast<SpacedImageRenderer*>(handler)) {
            layout.registerHandler(QTextFormat::ImageObject, new SpacedImageRenderer(layout, *handler));
        }
    }

    QSizeF intrinsicSize(QTextDocument* document, int position, const QTextFormat& format) override
    {
        return original_.intrinsicSize(document, position, format);
    }

    void drawObject(QPainter* painter, const QRectF& rect, QTextDocument* document, int position,
        const QTextFormat& format) override
    {
        if (format.hasProperty(PreviewInset)) {
            const auto picture = format.toImageFormat();
            const auto image = document->resource(QTextDocument::ImageResource, QUrl(picture.name())).value<QImage>();
            if (!image.isNull()) {
                DocumentImage::drawPreview(*painter, rect, picture, image);
                return;
            }
        }
        original_.drawObject(painter, rect, document, position, format);
    }

private:
    SpacedImageRenderer(QAbstractTextDocumentLayout& layout, QTextObjectInterface& original)
        : QObject(&layout), original_(original)
    {
    }

    QTextObjectInterface& original_;
};

void trackFloatingFrames(QTextDocument& document)
{
    constexpr auto tracking = "medleyTracksFloatingImages";
    if (document.property(tracking).toBool()) return;
    document.documentLayout();
    document.setProperty(tracking, true);
    QObject::connect(&document, &QTextDocument::contentsChange, &document,
        [&document, previous = QList<QPointer<QTextFrame>>{}](int position, int, int added) mutable {
            const auto changed = document.findBlock(position);
            bool reflowFollowingText = false;
            for (const auto& frame : previous) {
                if (frame && !frame->parentFrame()) {
                    // Qt can keep detached frames alive for undo and still reserve their cached width.
                    frame->setLayoutData(nullptr);
                }
            }
            previous.clear();
            for (auto* frame : document.rootFrame()->childFrames()) {
                if (frame->frameFormat().position() == QTextFrameFormat::InFlow) continue;
                previous.append(frame);
                const int anchor = frame->firstPosition() - 1;
                reflowFollowingText |= anchor >= changed.position();
            }
            const int end = document.characterCount();
            if (reflowFollowingText && position + added < end) {
                // Qt may move cached text lines after an edit without repositioning their floating images.
                // Include the following blocks because they can wrap alongside the moved image.
                document.markContentsDirty(position, end - position);
            }
        });
}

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
    auto name = format.toImageFormat().name();
    if (const auto query = name.indexOf(u'?'); query >= 0) {
        name.truncate(query);
    }
    return DocumentImage{name.mid(ImageScheme.size()), format.intProperty(Width),
        Qt::Alignment(format.intProperty(Alignment)), format.property(Extent).toSize(), format.intProperty(Spacing),
        format.boolProperty(Wrapped), format.boolProperty(Independent), Qt::Alignment(format.intProperty(InlineAlignment))};
}

std::optional<DocumentImage> DocumentImage::standalone(const QTextBlock& block)
{
    if (!block.isValid() || block.length() != 2) {
        return {};
    }
    const auto fragment = block.begin().fragment();
    return fromFormat(fragment.charFormat());
}

QTextCursor DocumentImage::selectAt(QTextDocument* document, int position)
{
    QTextCursor cursor(document);
    cursor.setPosition(position);
    cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
    return cursor;
}

QTextCursor DocumentImage::currentSelection(QTextCursor cursor)
{
    if (!selectedFormat(cursor).name().isEmpty()) {
        return cursor;
    }
    if (!cursor.hasSelection() && standalone(cursor.block())) {
        return selectAt(cursor.document(), cursor.block().position());
    }
    return {};
}

QTextImageFormat DocumentImage::selectedFormat(const QTextCursor& cursor)
{
    if (cursor.selectionEnd() - cursor.selectionStart() != 1) {
        return {};
    }
    const int position = cursor.selectionStart();
    const auto block = cursor.document()->findBlock(position);
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const auto fragment = it.fragment();
        if (fragment.position() <= position && position < fragment.position() + fragment.length()) {
            const auto format = fragment.charFormat();
            return fromFormat(format) ? format.toImageFormat() : QTextImageFormat{};
        }
    }
    return {};
}

void DocumentImage::insertFormat(QTextCursor& cursor, QTextImageFormat format)
{
    format.setObjectIndex(-1);
    if (format.boolProperty(Wrapped)) {
        trackFloatingFrames(*cursor.document());
        cursor.insertImage(format, format.intProperty(Alignment) == Qt::AlignLeft
            ? QTextFrameFormat::FloatLeft : QTextFrameFormat::FloatRight);
    } else {
        cursor.insertImage(format);
    }
}

void DocumentImage::replace(QTextCursor& selection, QTextImageFormat format)
{
    const auto original = selectedFormat(selection);
    if (original.boolProperty(Wrapped) == format.boolProperty(Wrapped)
        && (!format.boolProperty(Wrapped) || original.intProperty(Alignment) == format.intProperty(Alignment))) {
        format.setObjectIndex(original.objectIndex());
        if (format != original) selection.setCharFormat(format);
        return;
    }
    const int position = selection.selectionStart();
    insertFormat(selection, format);
    selection = selectAt(selection.document(), position);
}

void DocumentImage::insert(QTextCursor& cursor, const QImage& image) const
{
    cursor.document()->addResource(QTextDocument::ImageResource, QUrl(ImageScheme + path), image);
    insertFormat(cursor, format(image, cursor.blockFormat(), cursor.document()));
}

QImage DocumentImage::preview(const QTextDocument& document) const
{
    return document.resource(QTextDocument::ImageResource, QUrl(ImageScheme + path)).value<QImage>();
}

qreal DocumentImage::previewInset(const QTextImageFormat& format)
{
    return format.doubleProperty(PreviewInset);
}

void DocumentImage::drawPreview(QPainter& painter, const QRectF& rect, const QTextImageFormat& format, const QImage& image)
{
    const qreal inset = previewInset(format) * rect.width() / format.width();
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(rect.adjusted(inset, 0, -inset, 0), image);
    painter.restore();
}

QTextImageFormat DocumentImage::format(const QImage& image, const QTextBlockFormat& paragraph, QTextDocument* document) const
{
    const auto size = QSizeF(wordExtent(image)) / EmuPerPixel;
    const auto limit = displayLimit(paragraph);
    const auto gap = independent ? 0.0 : qBound(0.0, spacing * 4.0 / 3.0, (limit.width() - 1) / 2);
    const qreal scale = qMin(1.0, qMin((limit.width() - 2 * gap) / size.width(), limit.height() / size.height()));
    const QSizeF display = size * scale;
    QTextImageFormat format;
    format.setName(ImageScheme + path);
    format.setWidth(display.width() + 2 * gap);
    format.setHeight(display.height());
    if (gap > 0) {
        // Reserve space in the layout while keeping the source pixels for painting.
        format.setProperty(PreviewInset, gap);
        SpacedImageRenderer::install(*document->documentLayout());
    }
    format.setProperty(Width, width);
    format.setProperty(Alignment, int(alignment));
    if (inlineAlignment) format.setProperty(InlineAlignment, int(inlineAlignment));
    if (spacing > 0) {
        format.setProperty(Spacing, spacing);
    }
    if (wrapped) {
        format.setProperty(Wrapped, true);
    }
    if (independent) {
        format.setProperty(Independent, true);
    }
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

QSize DocumentImage::initialExtent(const QImage& image, const QTextBlockFormat& paragraph, bool inlinePicture)
{
    const QSizeF limit = displayLimit(paragraph) * (inlinePicture ? 0.5 : 0.9);
    const QSizeF pixels = image.size();
    const qreal scale = qMin(1.0, qMin(limit.width() / pixels.width(), limit.height() / pixels.height()));
    return (pixels * (scale * EmuPerPixel)).toSize().expandedTo(QSize(1, 1));
}

Qt::Alignment DocumentImage::paragraphAlignment(const QTextBlock& block)
{
    Qt::Alignment alignment;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        if (const auto image = fromFormat(it.fragment().charFormat());
            image && !image->independent && !image->wrapped && image->inlineAlignment) {
            alignment = image->inlineAlignment;
        }
    }
    return alignment;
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
    if (wrapped) {
        return QStringLiteral("\\MedleyWrap{%1}{%2}{%3}{%4}{%5}")
            .arg(alignment == Qt::AlignLeft ? u'l' : u'r').arg(spacing).arg(extent.width()).arg(extent.height()).arg(path);
    }
    const QChar align = alignment == Qt::AlignLeft ? u'l' : alignment == Qt::AlignRight ? u'r' : u'c';
    if (inlineAlignment && !standalone) {
        auto plain = *this;
        plain.inlineAlignment = {};
        const QChar flow = inlineAlignment == Qt::AlignLeft ? u'l' : inlineAlignment == Qt::AlignRight ? u'r' : u'c';
        return QStringLiteral("\\MedleyInlineAligned{%1}{%2}").arg(flow).arg(plain.latex(false));
    }
    if (independent && !standalone) {
        auto plain = *this;
        plain.independent = false;
        plain.spacing = 0;
        return QStringLiteral("\\MedleyAlignedPicture{%1}{%2}{%3}").arg(align).arg(spacing).arg(plain.latex(false));
    }
    if (spacing > 0) {
        auto plain = *this;
        plain.spacing = 0;
        return QStringLiteral("\\%1{%2}{%3}")
            .arg(standalone ? QStringLiteral("MedleyImageSpacing") : QStringLiteral("MedleyPictureSpacing"))
            .arg(spacing).arg(plain.latex(standalone));
    }
    if (!extent.isEmpty()) {
        return QStringLiteral("\\%1{%2}{%3}{%4}{%5}")
            .arg(standalone ? QStringLiteral("MedleySizedImage") : QStringLiteral("MedleySizedPicture"))
            .arg(extent.width()).arg(extent.height()).arg(align).arg(path);
    }
    return QStringLiteral("\\%1{%2}{%3}{%4}")
        .arg(standalone ? QStringLiteral("MedleyImage") : QStringLiteral("MedleyPicture"))
        .arg(width).arg(align).arg(path);
}

std::optional<DocumentImage> DocumentImage::readWrappedLatex(QStringView input)
{
    static const QRegularExpression pattern(QStringLiteral(
        R"(\A\\MedleyWrap\{([lr])\}\{([0-9]{1,2})\}\{([1-9][0-9]{0,9})\}\{([1-9][0-9]{0,9})\}\{([^{}]+)\}\z)"));
    if (input.size() > ProjectStorage::MaxPathLength + 60) return {};
    const auto match = pattern.match(input.toString());
    const auto path = match.captured(5);
    const int spacing = match.captured(2).toInt();
    const QSize size(match.captured(3).toInt(), match.captured(4).toInt());
    if (!match.hasMatch() || size.isEmpty() || spacing > 36 || !MedleyFile::isResourcePath(path)) {
        return {};
    }
    return DocumentImage{path, 60, match.captured(1) == u"l" ? Qt::AlignLeft : Qt::AlignRight, size, spacing, true};
}

std::optional<DocumentImage> DocumentImage::readLatex(QStringView& input, bool standalone)
{
    constexpr auto inlinePrefix = QStringView(u"\\MedleyInlineAligned{");
    if (!standalone && input.startsWith(inlinePrefix)) {
        auto inner = input.sliced(inlinePrefix.size());
        if (inner.size() < 3 || !QStringView(u"lcr").contains(inner.front()) || inner.sliced(1, 2) != u"}{") return {};
        const auto align = inner.front();
        inner = inner.sliced(3);
        if (inner.startsWith(inlinePrefix)) return {};
        auto image = readLatex(inner, false);
        if (!image || image->independent || !inner.startsWith(u'}')) return {};
        image->inlineAlignment = align == u'l' ? Qt::AlignLeft : align == u'r' ? Qt::AlignRight : Qt::AlignHCenter;
        input = inner.sliced(1);
        return image;
    }
    const auto prefix = standalone ? QStringView(u"\\MedleyImageSpacing{") : QStringView(u"\\MedleyPictureSpacing{");
    QStringView picture = input;
    const auto alignmentPrefix = QStringView(u"\\MedleyAlignedPicture{");
    const bool independent = !standalone && picture.startsWith(alignmentPrefix);
    QChar alignment;
    int spacing = 0;
    if (independent) {
        picture = picture.sliced(alignmentPrefix.size());
        if (picture.size() < 3 || !QStringView(u"lcr").contains(picture.front()) || picture.sliced(1, 2) != u"}{") {
            return {};
        }
        alignment = picture.front();
        picture = picture.sliced(3);
        const auto end = picture.indexOf(u'}');
        bool ok = false;
        spacing = picture.left(end).toInt(&ok);
        if (!ok || end < 1 || end > 2 || spacing < 0 || spacing > 36 || !picture.sliced(end).startsWith(u"}{")) {
            return {};
        }
        picture = picture.sliced(end + 2);
    }
    const bool padded = !independent && picture.startsWith(prefix);
    if (padded) {
        picture = picture.sliced(prefix.size());
        const auto end = picture.indexOf(u'}');
        if (end < 1 || end > 2 || end + 1 >= picture.size() || picture.at(end + 1) != u'{') {
            return {};
        }
        spacing = picture.first(end).toInt();
        if (spacing < 1 || spacing > 36) {
            return {};
        }
        picture = picture.sliced(end + 2);
    }
    static const QRegularExpression pattern(QStringLiteral(
        R"(\A\\Medley(Sized)?(Image|Picture)\{([1-9][0-9]{0,9})\}(?:\{([1-9][0-9]{0,9})\})?\{([lcr])\}\{([^{}]+)\})"));
    const auto match = pattern.match(picture.left(ProjectStorage::MaxPathLength + 60).toString());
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
    picture = picture.sliced(match.capturedEnd());
    const int closings = int(padded || independent);
    if ((independent && align.front() != alignment) || (closings && !picture.startsWith(u'}'))) {
        return {};
    }
    input = picture.sliced(closings);
    return DocumentImage{path, sized ? 60 : width, align == QStringLiteral("l") ? Qt::AlignLeft
        : align == QStringLiteral("r") ? Qt::AlignRight : Qt::AlignHCenter, sized ? QSize(width, height) : QSize{}, spacing, false, independent};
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

const QString& DocumentImage::spacingLatexDefinitions()
{
    static const auto definitions = QStringLiteral(
        "\\newcommand{\\MedleyPictureSpacing}[2]{\\leavevmode\\hbox{\\hskip#1bp#2\\hskip#1bp}}\n"
        "\\newcommand{\\MedleyImageSpacing}[2]{\\par\\addvspace{#1bp}#2\\addvspace{#1bp}}\n");
    return definitions;
}

const QString& DocumentImage::wrapLatexDefinitions()
{
    static const auto definitions = QStringLiteral(
        "\\usepackage{wrapfig}\n"
        "\\newcommand{\\MedleyWrap}[5]{%\n"
        "  \\setlength{\\columnsep}{#2bp}\\setlength{\\intextsep}{0bp}%\n"
        "  \\begin{wrapfigure}{#1}{\\dimexpr1bp*#3/12700\\relax}%\n"
        "    \\noindent\\includegraphics[width=\\dimexpr1bp*#3/12700\\relax,height=\\dimexpr1bp*#4/12700\\relax]{#5}%\n"
        "  \\end{wrapfigure}}\n");
    return definitions;
}

const QString& DocumentImage::alignmentLatexDefinitions()
{
    static const auto definitions = QStringLiteral(
        "\\newcommand{\\MedleyAlignedPicture}[3]{\\nobreak\\hskip-\\parindent\\makebox[\\dimexpr\\linewidth-\\leftskip-\\rightskip\\relax][#1]{\\raisebox{0pt}[\\dimexpr\\height+#2bp\\relax][\\dimexpr\\depth+#2bp\\relax]{#3}}}\n");
    return definitions;
}

const QString& DocumentImage::inlineAlignmentLatexDefinitions()
{
    static const auto definitions = QStringLiteral(
        "\\newcommand{\\MedleyInlineAligned}[2]{%\n"
        "  \\leftskip=\\dimexpr\\leftskip\\relax\\rightskip=\\dimexpr\\rightskip\\relax\\parfillskip=0pt\\relax%\n"
        "  \\if l#1\\advance\\rightskip by 0pt plus 1fil\\relax\\fi%\n"
        "  \\if r#1\\advance\\leftskip by 0pt plus 1fil\\relax\\fi%\n"
        "  \\if c#1\\advance\\leftskip by 0pt plus 1fil\\relax\\advance\\rightskip by 0pt plus 1fil\\relax\\fi #2}\n");
    return definitions;
}

#include "document_image.moc"
