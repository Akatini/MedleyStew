#include "word_images.h"

#include "medley_file.h"

#include <QDir>
#include <QUrl>
#include <QUuid>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <limits>

namespace {

constexpr auto DrawingNs = u"http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing";
constexpr auto GraphicsNs = u"http://schemas.openxmlformats.org/drawingml/2006/main";
constexpr auto PictureNs = u"http://schemas.openxmlformats.org/drawingml/2006/picture";
constexpr auto RelationshipNs = u"http://schemas.openxmlformats.org/officeDocument/2006/relationships";
constexpr auto PackageRelationshipNs = u"http://schemas.openxmlformats.org/package/2006/relationships";
constexpr auto ImageRelationship = u"http://schemas.openxmlformats.org/officeDocument/2006/relationships/image";
constexpr auto RelationshipsPart = u"word/_rels/document.xml.rels";
constexpr auto ContentTypesPart = u"[Content_Types].xml";

}

WordImageReader::WordImageReader(const QByteArray& relationships, ReadPart readPart)
    : readPart_(std::move(readPart))
{
    QXmlStreamReader xml(relationships);
    if (!xml.readNextStartElement() || xml.namespaceUri() != PackageRelationshipNs || xml.name() != u"Relationships") {
        return;
    }
    while (xml.readNextStartElement()) {
        const auto attributes = xml.attributes();
        if (xml.namespaceUri() == PackageRelationshipNs && xml.name() == u"Relationship"
            && attributes.value(u"Type") == ImageRelationship && attributes.value(u"TargetMode") != u"External") {
            const auto url = QUrl::fromEncoded(attributes.value(u"Target").toUtf8());
            const auto path = url.path();
            const auto part = QDir::cleanPath(path.startsWith(u'/') ? path.sliced(1) : QStringLiteral("word/") + path);
            if (url.isRelative() && url.authority().isEmpty() && !url.hasQuery() && !url.hasFragment()
                && ProjectStorage::isRelativePath(part)) {
                targets_.insert(attributes.value(u"Id").toString(), part);
            }
        }
        xml.skipCurrentElement();
    }
    if (xml.hasError()) {
        targets_.clear();
    }
}

std::optional<DocumentImage> WordImageReader::readDrawing(QXmlStreamReader& xml)
{
    QSize extent;
    QString relationship;
    bool inlineDrawing = false;
    bool anchor = false;
    bool column = false;
    bool paragraph = false;
    bool square = false;
    bool atParagraphTop = false;
    Qt::Alignment side;
    int spacing = 0;
    int depth = 1;
    while (depth > 0 && !xml.atEnd()) {
        xml.readNext();
        if (xml.isEndElement()) {
            --depth;
        } else if (xml.isStartElement()) {
            ++depth;
            if (depth == 2 && xml.namespaceUri() == DrawingNs && (xml.name() == u"inline" || xml.name() == u"anchor")) {
                inlineDrawing = xml.name() == u"inline";
                anchor = !inlineDrawing && xml.attributes().value(u"behindDoc") == u"0"
                    && xml.attributes().value(u"simplePos") == u"0"
                    && xml.attributes().value(u"distT").toInt() == 0 && xml.attributes().value(u"distB").toInt() == 0;
                const auto left = xml.attributes().value(u"distL").toInt();
                const auto right = xml.attributes().value(u"distR").toInt();
                if (left == right && left % DocumentImage::EmuPerPoint == 0) {
                    spacing = qBound(0, left / DocumentImage::EmuPerPoint, 36);
                }
            } else if (depth == 3 && xml.namespaceUri() == DrawingNs && xml.name() == u"extent") {
                extent = {xml.attributes().value(u"cx").toInt(), xml.attributes().value(u"cy").toInt()};
            } else if (depth == 3 && xml.namespaceUri() == DrawingNs && xml.name() == u"positionH") {
                column = xml.attributes().value(u"relativeFrom") == u"column";
            } else if (depth == 3 && xml.namespaceUri() == DrawingNs && xml.name() == u"positionV") {
                paragraph = xml.attributes().value(u"relativeFrom") == u"paragraph";
            } else if (depth == 3 && xml.namespaceUri() == DrawingNs && xml.name() == u"wrapSquare") {
                square = xml.attributes().value(u"wrapText") == u"bothSides";
            } else if (depth == 4 && xml.namespaceUri() == DrawingNs && xml.name() == u"align" && column && !paragraph) {
                const auto align = xml.readElementText();
                if (align == u"left") side = Qt::AlignLeft;
                if (align == u"right") side = Qt::AlignRight;
                --depth;
            } else if (depth == 4 && xml.namespaceUri() == DrawingNs && xml.name() == u"posOffset" && paragraph) {
                atParagraphTop = xml.readElementText() == u"0";
                --depth;
            } else if (xml.namespaceUri() == GraphicsNs && xml.name() == u"blip") {
                relationship = xml.attributes().value(RelationshipNs, u"embed").toString();
            }
        }
    }
    const auto target = targets_.constFind(relationship);
    const bool wrap = anchor && column && paragraph && side && square && atParagraphTop;
    if ((!inlineDrawing && !wrap) || extent.isEmpty() || target == targets_.cend() || resources_.size() >= ProjectStorage::MaxFiles - 4) {
        return {};
    }
    auto bytes = readPart_(target.value());
    if (bytes.size() > MedleyFile::MaxResourceSize || totalSize_ + bytes.size() > ProjectStorage::MaxTotalSize - MedleyFile::MaxResourceSize) {
        return {};
    }
    QByteArray extension;
    auto preview = DocumentImage::decode(bytes, &extension);
    if (preview.isNull()) {
        return {};
    }
    const auto path = QStringLiteral("images/word-%1.%2").arg(resources_.size() + 1).arg(QString::fromLatin1(extension));
    totalSize_ += bytes.size();
    resources_.insert(path, std::move(bytes));
    previews_.insert(path, std::move(preview));
    return DocumentImage{path, 60, wrap ? side : Qt::Alignment(Qt::AlignHCenter), extent, spacing, wrap};
}

const ProjectFiles& WordImageReader::resources() const { return resources_; }
const QMap<QString, QImage>& WordImageReader::previews() const { return previews_; }

WordImageWriter::WordImageWriter(const ProjectFiles& resources, QByteArray relationships, QByteArray contentTypes, int drawingId)
    : resources_(resources), relationships_(std::move(relationships)), contentTypes_(std::move(contentTypes)), drawingId_(drawingId)
{
}

bool WordImageWriter::write(QXmlStreamWriter& xml, const DocumentImage& image)
{
    const auto found = resources_.constFind(image.path);
    QByteArray extension;
    if (found == resources_.cend() || drawingId_ == std::numeric_limits<int>::max()) {
        return false;
    }
    const auto decoded = DocumentImage::decode(found.value(), &extension);
    if (decoded.isNull()) {
        return false;
    }
    auto relationship = relationshipIds_.value(image.path);
    if (relationship.isEmpty()) {
        const auto relEnd = relationships_.lastIndexOf("</Relationships>");
        const auto typesEnd = contentTypes_.lastIndexOf("</Types>");
        if (relEnd < 0 || typesEnd < 0) {
            return false;
        }
        const auto index = QUuid::createUuid().toString(QUuid::Id128).toLatin1();
        const auto name = "medley-picture-" + index + '.' + extension;
        const auto id = "rIdMedleyPicture" + index;
        relationships_.insert(relEnd, "<Relationship Id=\"" + id + "\" Type=\""
            + QString(ImageRelationship).toUtf8() + "\" Target=\"media/" + name + "\"/>");
        contentTypes_.insert(typesEnd, "<Override PartName=\"/word/media/" + name + "\" ContentType=\"image/"
            + (extension == "jpg" ? QByteArray("jpeg") : extension) + "\"/>");
        media_.insert(QString::fromLatin1("word/media/" + name), found.value());
        relationship = QString::fromLatin1(id);
        relationshipIds_.insert(image.path, relationship);
    }

    const auto size = image.wordExtent(decoded);
    const auto width = QString::number(size.width());
    const auto height = QString::number(size.height());
    const auto label = QStringLiteral("图片 %1").arg(++drawingId_);
    xml.writeStartElement(QStringLiteral("w:drawing"));
    xml.writeStartElement(image.wrapped ? QStringLiteral("wp:anchor") : QStringLiteral("wp:inline"));
    xml.writeNamespace(QString(DrawingNs), QStringLiteral("wp"));
    const auto gap = QString::number(image.spacing * DocumentImage::EmuPerPoint);
    const bool horizontalGap = !image.independent && image.spacing > 0;
    if (horizontalGap) {
        xml.writeAttribute(QStringLiteral("distL"), gap);
        xml.writeAttribute(QStringLiteral("distR"), gap);
    }
    if (image.wrapped) {
        xml.writeAttribute(QStringLiteral("distT"), QStringLiteral("0"));
        xml.writeAttribute(QStringLiteral("distB"), QStringLiteral("0"));
        xml.writeAttribute(QStringLiteral("simplePos"), QStringLiteral("0"));
        xml.writeAttribute(QStringLiteral("relativeHeight"), QStringLiteral("0"));
        xml.writeAttribute(QStringLiteral("behindDoc"), QStringLiteral("0"));
        xml.writeAttribute(QStringLiteral("locked"), QStringLiteral("0"));
        xml.writeAttribute(QStringLiteral("layoutInCell"), QStringLiteral("1"));
        xml.writeAttribute(QStringLiteral("allowOverlap"), QStringLiteral("0"));
        xml.writeEmptyElement(QStringLiteral("wp:simplePos"));
        xml.writeAttribute(QStringLiteral("x"), QStringLiteral("0"));
        xml.writeAttribute(QStringLiteral("y"), QStringLiteral("0"));
        xml.writeStartElement(QStringLiteral("wp:positionH"));
        xml.writeAttribute(QStringLiteral("relativeFrom"), QStringLiteral("column"));
        xml.writeTextElement(QStringLiteral("wp:align"), image.alignment == Qt::AlignLeft ? QStringLiteral("left") : QStringLiteral("right"));
        xml.writeEndElement();
        xml.writeStartElement(QStringLiteral("wp:positionV"));
        xml.writeAttribute(QStringLiteral("relativeFrom"), QStringLiteral("paragraph"));
        xml.writeTextElement(QStringLiteral("wp:posOffset"), QStringLiteral("0"));
        xml.writeEndElement();
    }
    xml.writeEmptyElement(QStringLiteral("wp:extent"));
    xml.writeAttribute(QStringLiteral("cx"), width);
    xml.writeAttribute(QStringLiteral("cy"), height);
    if (horizontalGap) {
        // The floating frame in the editor reserves the outer margin as well as the text-side gap.
        xml.writeEmptyElement(QStringLiteral("wp:effectExtent"));
        xml.writeAttribute(QStringLiteral("l"), !image.wrapped || image.alignment == Qt::AlignLeft ? gap : QStringLiteral("0"));
        xml.writeAttribute(QStringLiteral("t"), QStringLiteral("0"));
        xml.writeAttribute(QStringLiteral("r"), !image.wrapped || image.alignment == Qt::AlignRight ? gap : QStringLiteral("0"));
        xml.writeAttribute(QStringLiteral("b"), QStringLiteral("0"));
    }
    if (image.wrapped) {
        xml.writeEmptyElement(QStringLiteral("wp:wrapSquare"));
        xml.writeAttribute(QStringLiteral("wrapText"), QStringLiteral("bothSides"));
    }
    xml.writeEmptyElement(QStringLiteral("wp:docPr"));
    xml.writeAttribute(QStringLiteral("id"), QString::number(drawingId_));
    xml.writeAttribute(QStringLiteral("name"), label);
    xml.writeStartElement(QStringLiteral("a:graphic"));
    xml.writeNamespace(QString(GraphicsNs), QStringLiteral("a"));
    xml.writeStartElement(QStringLiteral("a:graphicData"));
    xml.writeAttribute(QStringLiteral("uri"), QString(PictureNs));
    xml.writeStartElement(QStringLiteral("pic:pic"));
    xml.writeNamespace(QString(PictureNs), QStringLiteral("pic"));
    xml.writeStartElement(QStringLiteral("pic:nvPicPr"));
    xml.writeEmptyElement(QStringLiteral("pic:cNvPr"));
    xml.writeAttribute(QStringLiteral("id"), QStringLiteral("0"));
    xml.writeAttribute(QStringLiteral("name"), label);
    xml.writeEmptyElement(QStringLiteral("pic:cNvPicPr"));
    xml.writeEndElement();
    xml.writeStartElement(QStringLiteral("pic:blipFill"));
    xml.writeEmptyElement(QStringLiteral("a:blip"));
    xml.writeNamespace(QString(RelationshipNs), QStringLiteral("r"));
    xml.writeAttribute(QStringLiteral("r:embed"), relationship);
    xml.writeStartElement(QStringLiteral("a:stretch"));
    xml.writeEmptyElement(QStringLiteral("a:fillRect"));
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeStartElement(QStringLiteral("pic:spPr"));
    xml.writeStartElement(QStringLiteral("a:xfrm"));
    xml.writeEmptyElement(QStringLiteral("a:off"));
    xml.writeAttribute(QStringLiteral("x"), QStringLiteral("0"));
    xml.writeAttribute(QStringLiteral("y"), QStringLiteral("0"));
    xml.writeEmptyElement(QStringLiteral("a:ext"));
    xml.writeAttribute(QStringLiteral("cx"), width);
    xml.writeAttribute(QStringLiteral("cy"), height);
    xml.writeEndElement();
    xml.writeStartElement(QStringLiteral("a:prstGeom"));
    xml.writeAttribute(QStringLiteral("prst"), QStringLiteral("rect"));
    xml.writeEmptyElement(QStringLiteral("a:avLst"));
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndElement();
    return !xml.hasError();
}

void WordImageWriter::addParts(ProjectFiles& parts) const
{
    if (!media_.isEmpty()) {
        parts.insert(QString(RelationshipsPart), relationships_);
        parts.insert(QString(ContentTypesPart), contentTypes_);
        parts.insert(media_);
    }
}
