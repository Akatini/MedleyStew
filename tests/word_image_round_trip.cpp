#include "document/document_image.h"
#include "document/note_styles.h"
#include "formats/medley_file.h"
#include "formats/word_note.h"

#include <QApplication>
#include <QBuffer>
#include <QFile>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextImageFormat>

#include <cstdlib>
#include <cstdio>

namespace {

void require(bool condition, const QString& message)
{
    if (!condition) {
        std::fprintf(stderr, "%s\n", message.toUtf8().constData());
        std::exit(EXIT_FAILURE);
    }
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), file.errorString());
    return file.readAll();
}

void requirePictureLineSpacing(const QByteArray& docx)
{
    QString error;
    const auto parts = ProjectStorage::readZip(docx, error);
    require(parts.has_value(), error);
    const auto xml = parts->value(QStringLiteral("word/document.xml"));
    auto paragraph = xml.indexOf("<w:p>");
    int pictures = 0;
    while (paragraph >= 0) {
        const auto end = xml.indexOf("</w:p>", paragraph);
        require(end > paragraph, QStringLiteral("Exported paragraph is incomplete"));
        const auto contents = xml.mid(paragraph, end - paragraph);
        const bool hasPicture = contents.contains("<w:drawing>");
        const bool hasMinimum = contents.contains("w:lineRule=\"atLeast\"");
        require(hasMinimum == hasPicture, QStringLiteral("Only paragraphs with inline pictures should override the inherited line spacing"));
        pictures += hasPicture;
        paragraph = xml.indexOf("<w:p>", end);
    }
    require(pictures > 0, QStringLiteral("No picture paragraphs to check"));
}

QByteArray makeWordFixture(const QTemporaryDir& temporary, const QByteArray& image)
{
    QString error;
    auto parts = ProjectStorage::readZip(readFile(QStringLiteral(":/sample.docx")), error);
    require(parts.has_value(), error);
    auto& document = (*parts)[QStringLiteral("word/document.xml")];
    const auto body = document.indexOf("<w:body>") + 8;
    const auto section = document.lastIndexOf("<w:sectPr");
    require(body >= 8 && section > body, QStringLiteral("Invalid test template"));
    document.replace(body, section - body, R"xml(
<w:p><w:r><w:t>Before the picture</w:t></w:r></w:p>
<w:p><w:pPr><w:spacing w:before="240" w:after="180"/><w:ind w:left="100" w:right="120"/><w:jc w:val="center"/></w:pPr>
<w:r><w:rPr><w:noProof/></w:rPr><w:drawing><wp:inline distT="0" distB="0" distL="0" distR="0">
<wp:extent cx="1676401" cy="838201"/><wp:docPr id="218" name="Round trip" descr="An embedded picture"/>
<a:graphic xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"><a:graphicData uri="http://schemas.openxmlformats.org/drawingml/2006/picture">
<pic:pic xmlns:pic="http://schemas.openxmlformats.org/drawingml/2006/picture">
<pic:nvPicPr><pic:cNvPr id="0" name="fixture.png"/><pic:cNvPicPr/></pic:nvPicPr>
<pic:blipFill><a:blip r:embed="rIdRoundTrip"/><a:srcRect l="1000"/><a:stretch><a:fillRect/></a:stretch></pic:blipFill>
<pic:spPr><a:xfrm><a:off x="0" y="0"/><a:ext cx="1676401" cy="838201"/></a:xfrm><a:prstGeom prst="rect"><a:avLst/></a:prstGeom></pic:spPr>
</pic:pic></a:graphicData></a:graphic></wp:inline></w:drawing></w:r></w:p>
<w:p><w:r><w:t>After the picture</w:t></w:r></w:p>
)xml");
    auto& rels = (*parts)[QStringLiteral("word/_rels/document.xml.rels")];
    const auto relEnd = rels.lastIndexOf("</Relationships>");
    require(relEnd >= 0, QStringLiteral("Invalid test relationships"));
    rels.insert(relEnd, R"(<Relationship Id="rIdRoundTrip" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/image" Target="media/fixture.png"/>)");
    auto& types = (*parts)[QStringLiteral("[Content_Types].xml")];
    if (!types.contains("Extension=\"png\"")) {
        types.insert(types.lastIndexOf("</Types>"), R"(<Default Extension="png" ContentType="image/png"/>)");
    }
    parts->insert(QStringLiteral("word/media/fixture.png"), image);
    const auto path = temporary.filePath(QStringLiteral("input.docx"));
    require(ProjectStorage::writeZip(path, *parts, error), error);
    return readFile(path);
}

}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    const QTemporaryDir temporary;
    require(temporary.isValid(), QStringLiteral("Could not create test directory"));

    QImage pixels(40, 20, QImage::Format_ARGB32);
    pixels.fill(QColor(34, 107, 85, 230));
    QByteArray imageBytes;
    QBuffer buffer(&imageBytes);
    buffer.open(QIODevice::WriteOnly);
    require(pixels.save(&buffer, "PNG"), QStringLiteral("Could not create test image"));
    const auto input = makeWordFixture(temporary, imageBytes);

    QString error;
    QTextDocument document;
    auto original = WordNote::open(input, document, error);
    require(bool(original), error);
    auto picture = document.findBlockByNumber(1);
    const auto imported = DocumentImage::standalone(picture);
    require(imported.has_value(), QStringLiteral("Word picture was not imported as an editable image"));
    require(imported->extent == QSize(1676401, 838201), QStringLiteral("DOCX picture extent changed on import"));
    require(original->imageResources().value(imported->path) == imageBytes, QStringLiteral("Original PNG bytes were changed"));
    require(!original->hasUnmappedContent(), QStringLiteral("Supported image paragraph was treated as opaque"));
    const auto format = picture.blockFormat();
    require(format.topMargin() == 16 && format.bottomMargin() == 12 && format.alignment() == Qt::AlignHCenter,
        QStringLiteral("Direct image paragraph format was not imported"));

    MedleyFile medley{NoteStyles::toLatex(document), original->imageResources()};
    medley.wordOrigin = MedleyWordOrigin{original->originalBytes(), original->paragraphLinks(document)};
    const auto medleyPath = temporary.filePath(QStringLiteral("middle.medley"));
    require(medley.save(medleyPath, error), error);
    const auto saved = MedleyFile::open(readFile(medleyPath), error);
    require(saved && saved->wordOrigin.has_value(), error);
    QTextDocument originalAgain;
    original = WordNote::open(saved->wordOrigin->document, originalAgain, error);
    require(bool(original), error);
    QTextDocument reopened;
    require(NoteStyles::fromLatex(reopened, saved->source, false, nullptr, saved->resources),
        QStringLiteral("Saved image document could not be loaded back into page editing"));
    require(NoteStyles::toLatex(reopened) == medley.source, QStringLiteral("Saved image document changed on reopen"));
    require(DocumentImage::standalone(reopened.findBlockByNumber(1)) == imported,
        QStringLiteral("Image metadata changed in Medley round trip"));
    original->restoreParagraphLinks(reopened, saved->wordOrigin->paragraphLinks);
    auto output = original->save(reopened, error);
    require(!output.isEmpty(), error);
    require(output == input, QStringLiteral("Unedited DOCX should round trip byte for byte"));

    output = WordNote::exportWithTemplate(reopened, error, saved->resources);
    require(!output.isEmpty(), error);
    requirePictureLineSpacing(output);
    QTextDocument exported;
    const auto word = WordNote::open(output, exported, error);
    require(bool(word), error);
    const auto exportedImage = DocumentImage::standalone(exported.findBlockByNumber(1));
    require(exportedImage && exportedImage->extent == imported->extent, QStringLiteral("New DOCX picture extent changed"));
    require(word->imageResources().value(exportedImage->path) == imageBytes, QStringLiteral("Export changed the image bytes"));
    require(exported.findBlockByNumber(1).blockFormat().topMargin() == format.topMargin(),
        QStringLiteral("Export changed image paragraph spacing"));

    auto source = saved->source;
    const auto lineStart = source.lastIndexOf(u'\n', source.indexOf(QStringLiteral("\\MedleySizedPicture{1676401"))) + 1;
    const auto lineEnd = source.indexOf(u'\n', lineStart) + 1;
    const auto nextEnd = source.indexOf(u'\n', lineEnd) + 1;
    auto movedImage = source.mid(lineStart, lineEnd - lineStart);
    movedImage.replace(QStringLiteral("{1676401}{838201}"), QStringLiteral("{1905000}{952500}"));
    source.replace(lineStart, nextEnd - lineStart, source.mid(lineEnd, nextEnd - lineEnd) + movedImage);
    QTextDocument moved;
    require(NoteStyles::fromLatex(moved, source, false, nullptr, saved->resources), QStringLiteral("Could not load edited image"));
    original->restoreParagraphLinks(moved, {1, 3, 2});
    output = original->save(moved, error);
    require(!output.isEmpty(), error);
    const auto outputParts = ProjectStorage::readZip(output, error);
    require(outputParts.has_value(), error);
    const auto documentXml = outputParts->value(QStringLiteral("word/document.xml"));
    require(documentXml.indexOf("After the picture") < documentXml.indexOf("<wp:extent cx=\"1905000\" cy=\"952500\""),
        QStringLiteral("Resized image did not move to the requested paragraph"));
    require(documentXml.contains("descr=\"An embedded picture\"") && documentXml.contains("<a:srcRect l=\"1000\"/>"),
        QStringLiteral("Edited export discarded original drawing properties"));
    require(outputParts->value(QStringLiteral("word/media/fixture.png")) == imageBytes,
        QStringLiteral("Editing the image changed the original media bytes"));

    auto withNewPicture = source;
    withNewPicture.insert(withNewPicture.lastIndexOf(QStringLiteral("\\end{document}")),
        QStringLiteral("\\MedleyImage{45}{c}{images/extra.jpg}\n"));
    QByteArray jpegBytes;
    QBuffer jpeg(&jpegBytes);
    jpeg.open(QIODevice::WriteOnly);
    require(pixels.save(&jpeg, "JPEG"), QStringLiteral("Could not create a JPEG picture"));
    auto media = saved->resources;
    media.insert(QStringLiteral("images/extra.jpg"), jpegBytes);
    QTextDocument expanded;
    require(NoteStyles::fromLatex(expanded, withNewPicture, false, nullptr, media),
        QStringLiteral("Could not load the document with an added picture"));
    original->restoreParagraphLinks(expanded, {1, 3, 2, 0});
    output = original->save(expanded, error, media);
    require(!output.isEmpty(), error);
    QTextDocument withAddedImage;
    const auto edited = WordNote::open(output, withAddedImage, error);
    require(bool(edited), error);
    require(withAddedImage.blockCount() == 4 && DocumentImage::standalone(withAddedImage.findBlockByNumber(2))
        && DocumentImage::standalone(withAddedImage.findBlockByNumber(3)), QStringLiteral("Original DOCX lost a picture on insertion"));
    const auto originalPicture = DocumentImage::standalone(withAddedImage.findBlockByNumber(2));
    const auto addedPicture = DocumentImage::standalone(withAddedImage.findBlockByNumber(3));
    require(edited->imageResources().value(originalPicture->path) == imageBytes
        && edited->imageResources().value(addedPicture->path) == jpegBytes, QStringLiteral("Original PNG or added JPEG changed"));
    output = WordNote::exportWithTemplate(expanded, error, media);
    require(!output.isEmpty(), error);
    requirePictureLineSpacing(output);
    return EXIT_SUCCESS;
}
