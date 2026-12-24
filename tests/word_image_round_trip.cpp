#include "document/document_break.h"
#include "document/document_image.h"
#include "document/image_size.h"
#include "document/image_styles.h"
#include "document/note_styles.h"
#include "document/table_clipboard.h"
#include "document/table_styles.h"
#include "editor/image_clipboard.h"
#include "editor/image_selection.h"
#include "editor/paged_editor.h"
#include "formats/medley_file.h"
#include "formats/word_note.h"

#include <QApplication>
#include <QAbstractTextDocumentLayout>
#include <QBuffer>
#include <QClipboard>
#include <QFile>
#include <QJsonArray>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextFrame>
#include <QTextImageFormat>
#include <QTextTable>

#include <algorithm>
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

void checkHeadingEnter(PageMode mode, int following = NoteStyles::StyleSettings::AutomaticNextStyle, int expected = 0)
{
    const ProjectFiles resources;
    PagedEditor editor(resources);
    editor.resize(806, 700);
    editor.show();
    NoteStyles::loadJournal(*editor.document(), QStringLiteral("First page\nHeading on page two"));
    auto settings = NoteStyles::styleSettings(*editor.document(), 112);
    settings.nextStyleId = following;
    NoteStyles::saveStyle(*editor.document(), 112, settings);
    auto heading = QTextCursor(editor.document()->lastBlock());
    PageBreak::instance().setBefore(heading, true);
    NoteStyles::applyStyle(heading, NoteStyles::Style::Body, {}, 112);
    heading.movePosition(QTextCursor::EndOfBlock);
    editor.setPageMode(mode);
    editor.showPage(1);
    editor.setTextCursor(heading);
    QApplication::processEvents();
    const auto scrollPosition = editor.verticalScrollBar()->value();
    require(editor.visiblePage() == 2, QStringLiteral("The heading fixture should be visible on page two"));

    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    QApplication::sendEvent(&editor, &enter);
    QApplication::processEvents();
    const auto caret = editor.textCursor();
    require(caret.blockNumber() == 2 && NoteStyles::styleIdOf(caret.block()) == expected
        && NoteStyles::styleIdOf(caret.block().previous()) == 112
        && editor.cursorRect().top() >= 0 && editor.cursorRect().bottom() < editor.viewport()->height()
        && editor.visiblePage() == 2 && editor.verticalScrollBar()->value() == scrollPosition,
        QStringLiteral("Enter after a heading should show the configured paragraph style on the same page"));
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), file.errorString());
    return file.readAll();
}

void checkFollowingStyleRoundTrip(const QTemporaryDir& temporary)
{
    QTextDocument document;
    NoteStyles::loadJournal(document, QStringLiteral("Heading\nBody"));
    auto heading = NoteStyles::styleSettings(document, 112);
    heading.nextStyleId = 113;
    NoteStyles::saveStyle(document, 112, heading);
    NoteStyles::applyStyle(QTextCursor(document.firstBlock()), heading.base, {}, 112);
    auto thirdLevel = NoteStyles::styleSettings(document, 113);
    thirdLevel.nextStyleId = NoteStyles::StyleSettings::SameNextStyle;
    NoteStyles::saveStyle(document, 113, thirdLevel);
    auto firstLevel = NoteStyles::styleSettings(document, 111);
    firstLevel.nextStyleId = NoteStyles::StyleSettings::FirstNextStyle;
    NoteStyles::saveStyle(document, 111, firstLevel);
    NoteStyles::setStyleOrder(document, {112});
    const MedleyFile note{NoteStyles::toLatex(document), {}};
    QString error;
    const auto path = temporary.filePath(QStringLiteral("following-style.medley"));
    require(note.save(path, error), error);
    const auto reopened = MedleyFile::open(readFile(path), error);
    QTextDocument restored;
    require(reopened && NoteStyles::fromLatex(restored, reopened->source), QStringLiteral("Could not reopen following styles"));
    require(NoteStyles::styleSettings(restored, 112).nextStyleId == 113
        && NoteStyles::styleSettings(restored, 113).nextStyleId == NoteStyles::StyleSettings::SameNextStyle
        && NoteStyles::styleSettings(restored, 111).nextStyleId == NoteStyles::StyleSettings::FirstNextStyle
        && NoteStyles::toLatex(restored) == note.source, QStringLiteral("Medley lost the following paragraph style"));
    NoteStyles::setStyleOrder(restored, {113});

    const auto docx = WordNote::exportWithTemplate(restored, error);
    require(!docx.isEmpty(), error);
    QTextDocument imported;
    const auto origin = WordNote::open(docx, imported, error);
    require(bool(origin), error);
    const auto settings = NoteStyles::styleSettings(imported, NoteStyles::styleIdOf(imported.firstBlock()));
    const auto next = NoteStyles::styleSettings(imported, settings.nextStyleId);
    require(next.sourceWordId == u"MedleyStyle113" && next.nextStyleId == NoteStyles::StyleSettings::SameNextStyle
        && origin->save(imported, error) == docx, QStringLiteral("Word lost the following paragraph style"));
    const auto importedStyles = NoteStyles::documentStyles(imported);
    const auto first = std::find_if(importedStyles.cbegin(), importedStyles.cend(), [](const auto& style) {
        return style.sourceWordId == u"MedleyStyle111";
    });
    require(first != importedStyles.cend() && first->nextStyleId == settings.nextStyleId,
        QStringLiteral("Word did not use the current first paragraph style as the continuation"));
}

void checkInlineFormatRoundTrip(const QTemporaryDir& temporary)
{
    QTextDocument document;
    NoteStyles::loadJournal(document, QStringLiteral("Body text"));
    const auto block = document.lastBlock();
    const QColor color(QStringLiteral("#c0392b"));
    const QColor background(QStringLiteral("#fff3a8"));
    QTextCursor selection(block);
    selection.setPosition(block.position());
    selection.setPosition(block.position() + 4, QTextCursor::KeepAnchor);
    selection = NoteStyles::transformInlineOverrides(selection, [&](InlineOverride& overrides) {
        overrides.bold = false;
        overrides.italic = true;
        overrides.underline = true;
        overrides.strike = true;
        overrides.color = color;
        overrides.background = background;
    });
    const auto state = NoteStyles::inlineFormatState(selection);
    require(state.hasSelection && state.hasOverride
        && state.bold == InlineFormatState::Toggle::Off
        && state.italic == InlineFormatState::Toggle::On
        && state.underline == InlineFormatState::Toggle::On
        && state.strike == InlineFormatState::Toggle::On
        && state.color == color && state.background == background,
        QStringLiteral("Inline format state did not report the applied overrides"));

    QTextCursor superscript(block);
    superscript.setPosition(block.position() + 5);
    superscript.setPosition(block.position() + 9, QTextCursor::KeepAnchor);
    superscript = NoteStyles::transformInlineOverrides(superscript, [](InlineOverride& overrides) {
        overrides.vertical = InlineOverride::Vertical::Superscript;
    });
    const auto superscriptState = NoteStyles::inlineFormatState(superscript);
    require(superscriptState.vertical == InlineFormatState::Vertical::Superscript,
        QStringLiteral("Superscript state was not reported"));

    const auto source = NoteStyles::toLatex(document);
    require(source.contains(QStringLiteral("\\textmd{"))
        && source.contains(QStringLiteral("\\textcolor[HTML]{C0392B}"))
        && source.contains(QStringLiteral("\\colorbox[HTML]{FFF3A8}"))
        && source.contains(QStringLiteral("\\textsuperscript{")),
        QStringLiteral("LaTeX export did not write inline overrides"));
    QTextDocument reopened;
    require(NoteStyles::fromLatex(reopened, source, false) && NoteStyles::toLatex(reopened) == source,
        QStringLiteral("Inline overrides did not survive the LaTeX round trip"));
    const auto runs = NoteStyles::runsOf(reopened.lastBlock());
    const auto bodyRun = std::find_if(runs.cbegin(), runs.cend(), [](const NoteStyles::Run& run) {
        return run.text == QStringLiteral("Body");
    });
    require(bodyRun != runs.cend() && bodyRun->inlineFormat.bold == false
        && bodyRun->inlineFormat.italic == true && bodyRun->inlineFormat.underline == true
        && bodyRun->inlineFormat.strike == true && bodyRun->inlineFormat.color == color
        && bodyRun->inlineFormat.background == background,
        QStringLiteral("LaTeX import did not restore inline overrides"));

    QString error;
    const auto docx = WordNote::exportWithTemplate(reopened, error);
    require(!docx.isEmpty(), error);
    QTextDocument imported;
    const auto word = WordNote::open(docx, imported, error);
    require(bool(word), error);
    const auto wordRuns = NoteStyles::runsOf(imported.lastBlock());
    const auto wordBody = std::find_if(wordRuns.cbegin(), wordRuns.cend(), [](const NoteStyles::Run& run) {
        return run.text == QStringLiteral("Body");
    });
    require(wordBody != wordRuns.cend() && wordBody->inlineFormat == bodyRun->inlineFormat,
        QStringLiteral("Word round trip did not preserve inline overrides"));
    QTextCursor wordSelection(imported.lastBlock());
    wordSelection.setPosition(imported.lastBlock().position());
    wordSelection.setPosition(imported.lastBlock().position() + 4, QTextCursor::KeepAnchor);
    const QColor wordBackground(QStringLiteral("#cfe9f7"));
    wordSelection = NoteStyles::transformInlineOverrides(wordSelection, [&](InlineOverride& overrides) {
        overrides.background = wordBackground;
    });
    const auto editedDocx = word->save(imported, error);
    require(!editedDocx.isEmpty(), error);
    QTextDocument editedWordDocument;
    require(bool(WordNote::open(editedDocx, editedWordDocument, error)), error);
    const auto editedWordRuns = NoteStyles::runsOf(editedWordDocument.lastBlock());
    const auto editedWordBody = std::find_if(editedWordRuns.cbegin(), editedWordRuns.cend(), [](const NoteStyles::Run& run) {
        return run.text == QStringLiteral("Body");
    });
    require(editedWordBody != editedWordRuns.cend()
        && editedWordBody->inlineFormat.background == wordBackground,
        QStringLiteral("Saving a Word original lost the changed inline override"));

    QTextCursor cleared = NoteStyles::clearInlineOverrides(selection);
    const auto clearedState = NoteStyles::inlineFormatState(cleared);
    require(clearedState.hasSelection && !clearedState.hasOverride,
        QStringLiteral("Clearing local formatting left inline overrides behind"));
    auto& savedDocument = *cleared.document();
    const MedleyFile note{NoteStyles::toLatex(savedDocument), {}};
    const auto path = temporary.filePath(QStringLiteral("inline-format.medley"));
    require(note.save(path, error), error);
    const auto opened = MedleyFile::open(readFile(path), error);
    QTextDocument restored;
    require(opened && NoteStyles::fromLatex(restored, opened->source), error);
    const auto restoredRuns = NoteStyles::runsOf(restored.lastBlock());
    bool foundRestoredBody = false;
    for (const auto& run : restoredRuns) {
        if (run.text.startsWith(QStringLiteral("Body"))) {
            foundRestoredBody = true;
            require(!run.inlineFormat.hasAny(),
                QStringLiteral("Cleared local formatting returned after reopening"));
        }
    }
    require(foundRestoredBody, QStringLiteral("Reopened document lost its body text"));

    QTextDocument undoDocument;
    NoteStyles::loadJournal(undoDocument, QStringLiteral("Undo"));
    QTextCursor undoCursor(undoDocument.firstBlock());
    undoCursor.setPosition(0);
    undoCursor.setPosition(4, QTextCursor::KeepAnchor);
    undoCursor = NoteStyles::transformInlineOverrides(undoCursor, [](InlineOverride& overrides) {
        overrides.bold = true;
    });
    require(undoDocument.isUndoAvailable() && NoteStyles::runsOf(undoDocument.firstBlock()).first().inlineFormat.bold == true,
        QStringLiteral("Inline overrides did not create undo history"));
    undoDocument.undo();
    require(!NoteStyles::runsOf(undoDocument.firstBlock()).first().inlineFormat.bold.has_value(),
        QStringLiteral("Undo did not restore the original inline format"));

    QTextDocument clearStyleDocument;
    NoteStyles::loadJournal(clearStyleDocument, QStringLiteral("Keep"));
    NoteStyles::applyStyle(QTextCursor(clearStyleDocument.firstBlock()), NoteStyles::Style::Heading, {}, int(NoteStyles::Style::Heading));
    QTextCursor clearStyleCursor(clearStyleDocument.firstBlock());
    clearStyleCursor.setPosition(0);
    clearStyleCursor.setPosition(4, QTextCursor::KeepAnchor);
    clearStyleCursor = NoteStyles::transformInlineOverrides(clearStyleCursor, [](InlineOverride& overrides) {
        overrides.italic = true;
    });
    NoteStyles::clearStyle(clearStyleCursor);
    const auto clearStyleRun = NoteStyles::runsOf(clearStyleDocument.firstBlock()).first();
    require(clearStyleRun.inlineFormat.italic == true
        && NoteStyles::styleIdOf(clearStyleDocument.firstBlock()) == int(NoteStyles::Style::Body),
        QStringLiteral("Clearing paragraph style should keep inline overrides"));
}

void checkTableRoundTrip(const QTemporaryDir& temporary)
{
    using namespace NoteStyles;
    QTextDocument document;
    loadJournal(document, QStringLiteral("Before\nAfter"));
    TableData data;
    data.rows = 3;
    data.columns = 3;
    data.headerRows = 1;
    data.styleId = TableStyles::ThreeLinePreset;
    data.columnWidths = {2.0, 1.0, 1.0};
    const auto addCell = [&](int row, int column, int rowSpan, int columnSpan, const QString& text, bool colored = false) {
        TableCellData cell;
        cell.row = row;
        cell.column = column;
        cell.rowSpan = rowSpan;
        cell.columnSpan = columnSpan;
        TableParagraph paragraph;
        TableRun run;
        run.text = text;
        if (colored) {
            run.inlineFormat.bold = true;
            run.inlineFormat.color = QColor(QStringLiteral("#c0392b"));
        }
        paragraph.runs.append(run);
        cell.paragraphs.append(paragraph);
        data.cells.append(cell);
    };
    addCell(0, 0, 1, 1, QStringLiteral("A"), true);
    addCell(0, 1, 1, 1, QStringLiteral("B"));
    addCell(0, 2, 1, 1, QStringLiteral("C"));
    addCell(1, 0, 1, 1, QStringLiteral("1"));
    addCell(1, 1, 1, 1, QStringLiteral("2"));
    addCell(1, 2, 2, 1, QStringLiteral("R"));
    addCell(2, 0, 1, 2, QStringLiteral("M"));
    QTextCursor insert(&document);
    insert.setPosition(document.findBlockByNumber(1).position());
    TableStyles::insertData(document, insert, data, TableStyles::ThreeLinePreset);
    require(document.rootFrame()->childFrames().size() == 1, QStringLiteral("Table was not inserted"));
    auto* table = qobject_cast<QTextTable*>(document.rootFrame()->childFrames().first());
    require(table && table->rows() == 3 && table->columns() == 3 && table->format().headerRowCount() == 1
        && TableStyles::styleIdOf(*table) == TableStyles::ThreeLinePreset,
        QStringLiteral("Inserted table structure or style was wrong"));
    const auto merged = table->cellAt(1, 2);
    require(merged.rowSpan() == 2 && table->cellAt(2, 0).columnSpan() == 2,
        QStringLiteral("Merged cells were not preserved on insert"));
    const auto firstCellRuns = runsOf(document.findBlock(table->cellAt(0, 0).firstPosition()));
    require(!firstCellRuns.isEmpty() && firstCellRuns.first().text == QStringLiteral("A")
        && firstCellRuns.first().inlineFormat.color == QColor(QStringLiteral("#c0392b")),
        QStringLiteral("Cell inline formatting was not inserted"));

    auto customStyle = TableStyles::style(document, TableStyles::ThreeLinePreset);
    customStyle.name = QStringLiteral("自定义三线");
    customStyle.innerVertical = 0.5;
    const int savedStyle = TableStyles::save(document, -1, customStyle);
    require(savedStyle >= 100, QStringLiteral("Could not create a custom table style"));
    TableStyles::assignStyle(*table, savedStyle);
    const auto source = toLatex(document);
    require(source.contains(QStringLiteral("\\begin{MedleyTable}"))
        && source.contains(QStringLiteral("\\MedleyCell{"))
        && source.contains(QStringLiteral("MedleyStew table styles")),
        QStringLiteral("Table was not written to LaTeX"));
    QTextDocument reopened;
    require(fromLatex(reopened, source, false) && toLatex(reopened) == source,
        QStringLiteral("Table did not survive the LaTeX round trip"));
    require(reopened.rootFrame()->childFrames().size() == 1,
        QStringLiteral("LaTeX round trip lost the table"));
    auto* reopenedTable = qobject_cast<QTextTable*>(reopened.rootFrame()->childFrames().first());
    require(reopenedTable && reopenedTable->rows() == 3 && reopenedTable->columns() == 3
        && reopenedTable->format().headerRowCount() == 1
        && TableStyles::styleIdOf(*reopenedTable) == savedStyle
        && reopenedTable->cellAt(1, 2).rowSpan() == 2 && reopenedTable->cellAt(2, 0).columnSpan() == 2,
        QStringLiteral("LaTeX round trip lost table structure or style binding"));
    const auto reopenedRuns = runsOf(reopened.findBlock(reopenedTable->cellAt(0, 0).firstPosition()));
    require(!reopenedRuns.isEmpty() && reopenedRuns.first().text == QStringLiteral("A")
        && reopenedRuns.first().inlineFormat.color == QColor(QStringLiteral("#c0392b")),
        QStringLiteral("LaTeX round trip lost cell inline formatting"));
    require(TableStyles::style(reopened, savedStyle).name == QStringLiteral("自定义三线")
        && qAbs(TableStyles::style(reopened, savedStyle).innerVertical - 0.5) < 0.001,
        QStringLiteral("LaTeX round trip lost the custom table style"));
    require(reopened.firstBlock().text().startsWith(QStringLiteral("Before"))
        && reopened.lastBlock().text() == QStringLiteral("After"),
        QStringLiteral("Text around the table changed order on round trip"));

    QString error;
    const MedleyFile note{source, {}};
    const auto path = temporary.filePath(QStringLiteral("table.medley"));
    require(note.save(path, error), error);
    const auto opened = MedleyFile::open(readFile(path), error);
    QTextDocument restored;
    require(opened && fromLatex(restored, opened->source), error);
    require(restored.rootFrame()->childFrames().size() == 1 && toLatex(restored) == source,
        QStringLiteral("Saved Medley table changed on reopen"));

    QMimeData html;
    html.setHtml(QStringLiteral("<table><tr><th>A</th><th>B</th></tr>"
        "<tr><td rowspan='2' style='color:#c0392b'><b>X</b></td><td>Y</td></tr>"
        "<tr><td>Z</td></tr></table>"));
    const auto parsed = TableClipboard::read(html);
    require(parsed && parsed->rows == 3 && parsed->columns == 2 && parsed->headerRows == 1,
        QStringLiteral("HTML table clipboard was not parsed"));
    const auto findCell = [&](const TableData& value, int row, int column) {
        return std::find_if(value.cells.cbegin(), value.cells.cend(), [&](const TableCellData& cell) {
            return cell.row == row && cell.column == column;
        });
    };
    const auto htmlX = findCell(*parsed, 1, 0);
    require(htmlX != parsed->cells.cend() && htmlX->rowSpan == 2
        && !htmlX->paragraphs.isEmpty() && !htmlX->paragraphs.first().runs.isEmpty()
        && htmlX->paragraphs.first().runs.first().text == QStringLiteral("X")
        && htmlX->paragraphs.first().runs.first().inlineFormat.bold == true
        && htmlX->paragraphs.first().runs.first().inlineFormat.color == QColor(QStringLiteral("#c0392b")),
        QStringLiteral("HTML table cells lost spans or inline formatting"));
    QMimeData tsv;
    tsv.setText(QStringLiteral("a\tb\nc\td\n"));
    const auto tsvData = TableClipboard::read(tsv);
    require(tsvData && tsvData->rows == 2 && tsvData->columns == 2,
        QStringLiteral("TSV table clipboard was not parsed"));

    PagedEditor editor({});
    NoteStyles::loadJournal(*editor.document(), QString{});
    auto* clipboard = new QMimeData;
    clipboard->setHtml(QStringLiteral("<table><tr><th>H1</th><th>H2</th></tr>"
        "<tr><td style='color:#c0392b'><b>V1</b></td><td>V2</td></tr></table>"));
    QApplication::clipboard()->setMimeData(clipboard);
    editor.paste();
    QApplication::processEvents();
    require(editor.document()->rootFrame()->childFrames().size() == 1,
        QStringLiteral("Pasting an HTML table into the editor did not create a table"));
    auto* pasted = qobject_cast<QTextTable*>(editor.document()->rootFrame()->childFrames().first());
    require(pasted && pasted->rows() == 2 && pasted->columns() == 2
        && TableStyles::styleIdOf(*pasted) == TableStyles::defaultStyleId(*editor.document()),
        QStringLiteral("Pasted table has the wrong structure or default style"));
    const auto pastedRuns = runsOf(editor.document()->findBlock(pasted->cellAt(1, 0).firstPosition()));
    require(!pastedRuns.isEmpty() && pastedRuns.first().text == QStringLiteral("V1")
        && pastedRuns.first().inlineFormat.bold == true
        && pastedRuns.first().inlineFormat.color == QColor(QStringLiteral("#c0392b")),
        QStringLiteral("Pasted table cell lost inline formatting"));
    editor.setTableGuidesVisible(false);
    require(!editor.tableGuidesVisible(), QStringLiteral("Table guides visible flag did not change"));
    editor.setTableGuidesVisible(true);

    const auto docx = WordNote::exportWithTemplate(reopened, error);
    require(!docx.isEmpty(), error);
    const auto docxParts = ProjectStorage::readZip(docx, error);
    require(docxParts && docxParts->value(QStringLiteral("word/document.xml")).contains("<w:tbl>")
        && docxParts->value(QStringLiteral("word/document.xml")).contains("<w:tblGrid>")
        && docxParts->value(QStringLiteral("word/document.xml")).contains("w:gridSpan")
        && docxParts->value(QStringLiteral("word/document.xml")).contains("w:vMerge"),
        QStringLiteral("DOCX template export did not write table structure"));
}

void checkImageSizeAdjustment(const QImage& pixels)
{
    QTextDocument document;
    NoteStyles::loadJournal(document, QString{});
    DocumentImage image;
    image.path = QStringLiteral("images/size.png");
    image.width = 60;
    image.extent = QSize(qRound(8.25 * 360000), qRound(6.19 * 360000));
    const auto paragraphStyle = ImageStyles::library(document).value(ImageStyles::ParagraphPreset);
    QTextCursor insert(&document);
    insert.setPosition(0);
    const auto selection = ImageStyles::insert(insert, image, pixels, paragraphStyle, ImageStyles::ParagraphPreset);
    const auto content = ImageSize::selectionContent(selection);
    require(content.images == 1 && !content.hasText(), QStringLiteral("Image-only selection was not recognized"));
    auto state = ImageSize::selectionState(selection);
    require(state.uniform && qAbs(state.widthCm - 8.25) < 0.02 && qAbs(state.heightCm - 6.19) < 0.02,
        QStringLiteral("Image size was not read in centimetres"));
    const auto resized = ImageSize::resize(selection, 5.0, std::nullopt, true);
    state = ImageSize::selectionState(resized);
    require(state.uniform && qAbs(state.widthCm - 5.0) < 0.02
        && qAbs(state.heightCm - 5.0 * 6.19 / 8.25) < 0.03,
        QStringLiteral("Locked width adjustment did not preserve the aspect ratio"));
    require(document.isUndoAvailable(), QStringLiteral("Image resize did not create undo history"));
    document.undo();
    state = ImageSize::selectionState(DocumentImage::selectAt(&document, 0));
    require(qAbs(state.widthCm - 8.25) < 0.02 && qAbs(state.heightCm - 6.19) < 0.02,
        QStringLiteral("Undo did not restore the image size"));
    const auto byHeight = ImageSize::resize(DocumentImage::selectAt(&document, 0), std::nullopt, 2.0, false);
    state = ImageSize::selectionState(byHeight);
    require(qAbs(state.widthCm - 8.25) < 0.02 && qAbs(state.heightCm - 2.0) < 0.02,
        QStringLiteral("Unlocked height adjustment changed the width"));

    NoteStyles::loadJournal(document, QStringLiteral("Hello "));
    QTextCursor inlineInsert(&document);
    inlineInsert.movePosition(QTextCursor::End);
    DocumentImage inlineImage = image;
    inlineImage.extent = QSize(qRound(4.0 * 360000), qRound(3.0 * 360000));
    const auto inlineStyle = ImageStyles::library(document).value(ImageStyles::InlinePreset);
    ImageStyles::insert(inlineInsert, inlineImage, pixels, inlineStyle, ImageStyles::InlinePreset);
    QTextCursor mixed(&document);
    mixed.setPosition(0);
    mixed.setPosition(document.characterCount() - 1, QTextCursor::KeepAnchor);
    const auto mixedContent = ImageSize::selectionContent(mixed);
    require(mixedContent.hasText() && mixedContent.images == 1,
        QStringLiteral("Mixed text and image selection was not recognized"));
}

void checkStyleOrderAndPictureContinuation(const QTemporaryDir& temporary, const QImage& pixels, const QByteArray& bytes)
{
    using namespace NoteStyles;
    const QString imagePath = QStringLiteral("images/continuation.png");
    const ProjectFiles resources{{imagePath, bytes}};
    PagedEditor editor(resources);
    auto& document = *editor.document();
    const auto enter = [&] {
        QKeyEvent key(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
        QApplication::sendEvent(&editor, &key);
    };
    const auto appendPicture = [&](int styleId) {
        QTextCursor cursor(&document);
        cursor.movePosition(QTextCursor::End);
        if (!cursor.block().text().isEmpty()) cursor.insertBlock();
        const auto style = ImageStyles::library(document).value(styleId);
        editor.setTextCursor(ImageStyles::insert(cursor, DocumentImage{imagePath}, pixels, style, styleId));
    };
    loadJournal(document, QStringLiteral("Heading"));
    auto heading = styleSettings(document, 112);
    heading.nextStyleId = 113;
    saveStyle(document, 112, heading);
    applyStyle(QTextCursor(document.firstBlock()), heading.base, {}, 112);
    document.clearUndoRedoStacks();
    setStyleOrder(document, {111});
    ImageStyles::setOrder(document, {ImageStyles::ParagraphPreset});
    document.undo();
    require(ImageStyles::order(document).first() == ImageStyles::InlinePreset,
        QStringLiteral("Undo did not restore the picture order"));
    document.undo();
    require(defaultStyleId(document) == 0, QStringLiteral("Undo did not restore the paragraph order"));
    document.redo();
    document.redo();
    appendPicture(ImageStyles::order(document).first());
    QTextCursor blank(&document);
    blank.movePosition(QTextCursor::End);
    blank.insertBlock();
    blank.insertText(QStringLiteral("  "));
    appendPicture(ImageStyles::order(document).first());
    enter();
    require(styleIdOf(editor.textCursor().block()) == 113 && DocumentImage::standalone(editor.textCursor().block().previous()),
        QStringLiteral("Following an independent picture should skip blank and image-only paragraphs and keep the picture"));
    require(styleIdOf(document.firstBlock()) == 112, QStringLiteral("Changing the default restyled existing text"));

    const auto source = toLatex(document);
    MedleyFile project{source, resources};
    project.imageStyles = ImageStyles::snapshot(document);
    QString error;
    const auto path = temporary.filePath(QStringLiteral("style-order.medley"));
    require(project.save(path, error), error);
    const auto saved = MedleyFile::open(readFile(path), error);
    require(saved && fromLatex(document, saved->source, false, nullptr, saved->resources),
        QStringLiteral("Could not reopen the document with reordered styles"));
    ImageStyles::restore(document, saved->imageStyles);
    require(defaultStyleId(document) == 111 && ImageStyles::order(document).first() == ImageStyles::ParagraphPreset
        && toLatex(document) == source, QStringLiteral("Reopening lost the default styles"));

    loadJournal(document);
    require(defaultStyleId(document) == 0 && ImageStyles::order(document).first() == ImageStyles::InlinePreset,
        QStringLiteral("The new document inherited another document's style order"));
    setStyleOrder(document, {111});
    appendPicture(ImageStyles::ParagraphPreset);
    enter();
    require(styleIdOf(editor.textCursor().block()) == 111 && DocumentImage::standalone(document.firstBlock()),
        QStringLiteral("A leading picture should continue with the first paragraph style"));

    loadJournal(document, QStringLiteral("BeforeAfter"));
    QTextCursor middle(&document);
    middle.setPosition(6);
    editor.setTextCursor(ImageStyles::insert(middle, DocumentImage{imagePath}, pixels,
        ImageStyles::library(document).value(ImageStyles::ParagraphPreset), ImageStyles::ParagraphPreset));
    const auto separatedPicture = editor.textCursor().selectionStart();
    enter();
    editor.insertPlainText(QStringLiteral("New paragraph"));
    ImageStyles::apply(DocumentImage::selectAt(&document, separatedPicture), ImageStyles::InlinePreset);
    require(document.blockCount() == 3 && document.findBlockByNumber(1).text() == u"New paragraph",
        QStringLiteral("Returning a picture inline merged the user-created continuation paragraph"));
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

void checkPictureStyles(const QTemporaryDir& temporary, const QImage& pixels, const QByteArray& imageBytes)
{
    QTextDocument document;
    NoteStyles::loadJournal(document, QStringLiteral("Before after\nMore text"));
    DocumentImage picture{QStringLiteral("images/style-test.png"), 30};
    QTextCursor first(&document);
    first.setPosition(7);
    picture.insert(first, pixels);
    NoteStyles::updatePictureParagraph(first.block());
    const int firstPosition = first.position() - 1;
    QTextCursor second(document.lastBlock());
    second.movePosition(QTextCursor::EndOfBlock);
    picture.insert(second, pixels);
    const int secondPosition = second.position() - 1;

    ImageStyle style{QStringLiteral("Custom linked picture"), ImageStyle::Inline, Qt::AlignHCenter, 5};
    const int id = ImageStyles::save(document, 0, style);
    require(id > 0, QStringLiteral("Could not create picture style"));
    auto firstImage = ImageStyles::apply(DocumentImage::selectAt(&document, firstPosition), id);
    auto secondImage = ImageStyles::apply(DocumentImage::selectAt(&document, secondPosition), id);
    require(ImageStyles::styleId(firstImage) == id && ImageStyles::styleId(secondImage) == id,
        QStringLiteral("The pictures did not keep references to the shared style"));
    require(document.blockCount() == 2 && NoteStyles::runsOf(firstImage.block()).size() == 3,
        QStringLiteral("Inline image did not stay between the surrounding text"));
    require(firstImage.blockFormat().alignment() == Qt::AlignHCenter,
        QStringLiteral("Center alignment did not affect the inline picture's paragraph"));

    const auto format = DocumentImage::selectedFormat(firstImage);
    auto custom = *DocumentImage::fromFormat(format);
    custom.width = 34;
    auto overridden = custom.format(pixels, firstImage.blockFormat(), &document);
    ImageStyles::carryBinding(format, overridden);
    firstImage.setCharFormat(overridden);
    style.alignment = Qt::AlignRight;
    style.spacing = 8;
    ImageStyles::save(document, id, style);
    require(DocumentImage::fromFormat(DocumentImage::selectedFormat(firstImage))->width == 34
        && DocumentImage::fromFormat(DocumentImage::selectedFormat(secondImage))->width == 30
        && ImageStyles::current(firstImage).spacing == 8 && firstImage.blockFormat().alignment() == Qt::AlignRight,
        QStringLiteral("Changing the style must update alignment and spacing while keeping picture sizes"));

    MedleyFile note{NoteStyles::toLatex(document), {{picture.path, imageBytes}}};
    note.imageStyles = ImageStyles::snapshot(document);
    QString error;
    const auto path = temporary.filePath(QStringLiteral("picture-styles.medley"));
    require(note.save(path, error), error);
    const auto reopened = MedleyFile::open(readFile(path), error);
    require(reopened.has_value() && reopened->imageStyles == note.imageStyles, QStringLiteral("Picture styles were lost on save"));
    QTextDocument restored;
    require(NoteStyles::fromLatex(restored, reopened->source, false, nullptr, reopened->resources),
        QStringLiteral("Could not load spaced inline images"));
    ImageStyles::restore(restored, reopened->imageStyles);
    require(NoteStyles::toLatex(restored) == note.source && ImageStyles::snapshot(restored) == note.imageStyles,
        QStringLiteral("Reopening changed picture styles or effective layout"));
    require(restored.firstBlock().blockFormat().alignment() == Qt::AlignRight,
        QStringLiteral("Reopening lost inline picture alignment"));
    require(!note.source.contains(style.name), QStringLiteral("Picture preset name leaked into LaTeX"));

    const auto output = WordNote::exportWithTemplate(restored, error, note.resources);
    require(!output.isEmpty(), error);
    QTextDocument exported;
    const auto roundTrip = WordNote::open(output, exported, error);
    require(bool(roundTrip), error);
    const auto runs = NoteStyles::runsOf(exported.firstBlock());
    require(runs.size() == 3 && runs.at(0).text == u"Before " && runs.at(1).image && runs.at(1).image->spacing == 8
        && runs.at(2).text == u"after" && exported.firstBlock().blockFormat().alignment() == Qt::AlignRight,
        QStringLiteral("Word did not keep the inline picture's position and paragraph alignment"));

    QTextDocument textOnly;
    NoteStyles::loadJournal(textOnly, QStringLiteral("Before after"));
    const auto textDocx = WordNote::exportWithTemplate(textOnly, error);
    const auto textOrigin = WordNote::open(textDocx, textOnly, error);
    require(bool(textOrigin), error);
    QTextCursor inserted(&textOnly);
    inserted.setPosition(7);
    picture.insert(inserted, pixels);
    NoteStyles::updatePictureParagraph(inserted.block());
    const auto patched = textOrigin->save(textOnly, error, note.resources);
    require(!patched.isEmpty(), error);
    QTextDocument patchedDocument;
    require(bool(WordNote::open(patched, patchedDocument, error)) && NoteStyles::runsOf(patchedDocument.firstBlock()).size() == 3,
        QStringLiteral("An inline picture added to a Word paragraph was not kept by original export"));

    firstImage = DocumentImage::selectAt(&restored, firstPosition);
    ImageStyles::clear(firstImage);
    auto paragraphStyle = NoteStyles::styleSettings(restored, NoteStyles::styleIdOf(restored.lastBlock()));
    paragraphStyle.paragraph.before = {9};
    paragraphStyle.paragraph.after = {11};
    NoteStyles::saveStyle(restored, 210, paragraphStyle);
    NoteStyles::applyStyle(QTextCursor(restored.lastBlock()), paragraphStyle.base, {}, 210);
    style.layout = ImageStyle::Paragraph;
    style.alignment = Qt::AlignRight;
    style.spacing = 4;
    ImageStyles::save(restored, id, style);
    require(ImageStyles::styleId(firstImage) == 0 && ImageStyles::current(firstImage).spacing == 8,
        QStringLiteral("Clearing the style must keep the current picture layout"));
    const auto standalone = DocumentImage::standalone(restored.lastBlock());
    require(standalone && standalone->independent && restored.lastBlock().blockFormat().alignment() == Qt::AlignRight
        && NoteStyles::styleIdOf(restored.lastBlock()) == 210 && restored.lastBlock().blockFormat().bottomMargin() > 14,
        QStringLiteral("The independent picture style did not create a picture paragraph"));
    const auto independentSource = NoteStyles::toLatex(restored);
    QTextDocument loaded;
    require(NoteStyles::fromLatex(loaded, independentSource, false, nullptr, note.resources)
        && NoteStyles::toLatex(loaded) == independentSource
        && loaded.lastBlock().blockFormat().alignment() == Qt::AlignRight
        && NoteStyles::styleIdOf(loaded.lastBlock()) == 210,
        QStringLiteral("Independent picture alignment and paragraph style did not both survive the LaTeX round trip"));
}

void checkOrphanImageMarker(const QImage& pixels, const QByteArray& imageBytes)
{
    QTextDocument original;
    NoteStyles::loadJournal(original, QStringLiteral("BeforeAfter"));
    const DocumentImage image{QStringLiteral("images/marker.png")};
    QTextCursor cursor(&original);
    cursor.setPosition(6);
    image.insert(cursor, pixels);
    const auto source = NoteStyles::toLatex(original);
    auto oldSource = source;
    oldSource.replace(QStringLiteral("After"), QString(QChar::ObjectReplacementCharacter) + QStringLiteral("After"));

    QTextDocument reopened;
    QString upgraded;
    const ProjectFiles resources{{image.path, imageBytes}};
    require(NoteStyles::fromLatex(reopened, oldSource, false, &upgraded, resources)
        && upgraded == source && NoteStyles::toLatex(reopened) == source,
        QStringLiteral("Reopening should remove an orphan marker and keep the associated real image"));
    const auto runs = NoteStyles::runsOf(reopened.firstBlock());
    require(runs.size() == 3 && runs.at(1).image == image && runs.at(2).text == u"After",
        QStringLiteral("Cleaning an orphan marker changed surrounding content"));
}

void checkPictureClipboard(const QImage& pixels)
{
    QTextDocument source;
    NoteStyles::loadJournal(source, QStringLiteral("Text near the original drawing."));
    QTextCursor insertion(&source);
    const DocumentImage picture{QStringLiteral("images/clipboard.png"), 60, Qt::AlignHCenter, QSize(1150000, 216000)};
    const ImageStyle preset{QStringLiteral("My wrap preset"), ImageStyle::Wrap, Qt::AlignRight, 11};
    const int id = ImageStyles::save(source, 0, preset);
    const auto selection = ImageStyles::insert(insertion, picture, pixels, preset, id);
    QMimeData clipboard;
    ImageClipboard::write(clipboard, selection);
    const auto copied = ImageClipboard::read(clipboard);
    require(copied && copied->preset == preset && copied->image.extent == picture.extent,
        QStringLiteral("Copy did not capture the picture's preset and exact dimensions"));

    QTextDocument destination;
    NoteStyles::loadJournal(destination);
    const int localId = ImageStyles::importStyle(destination, *copied->preset);
    const auto first = ImageStyles::insert(QTextCursor(&destination), copied->image, pixels, *copied->preset, localId);
    const auto second = ImageStyles::insert(first, copied->image, pixels, *copied->preset, localId);
    require(destination.rootFrame()->childFrames().size() == 1 && ImageStyles::styleId(second) == localId,
        QStringLiteral("Pasting a wrapped picture into an empty paragraph did not preserve its anchor"));
    auto after = second;
    after.clearSelection();
    const auto third = ImageStyles::insert(after, copied->image, pixels, *copied->preset, localId);
    require(destination.rootFrame()->childFrames().size() == 2 && destination.blockCount() == 2
        && third.block() == destination.lastBlock(),
        QStringLiteral("A pasted floating picture should get a separate anchor when the current paragraph already has one"));
    const auto actual = DocumentImage::fromFormat(DocumentImage::selectedFormat(third));
    require(actual && actual->wrapped && actual->alignment == Qt::AlignRight && actual->spacing == 11
        && actual->extent == picture.extent, QStringLiteral("Pasting changed the effective wrapping or image size"));
    require(ImageStyles::importStyle(destination, preset) == localId,
        QStringLiteral("Repeated pastes should reuse the same picture preset"));

    const QImage large(1800, 900, QImage::Format_RGB32);
    const auto smallExtent = DocumentImage::initialExtent(pixels, {}, true);
    const auto largeExtent = DocumentImage::initialExtent(large, {}, true);
    require(smallExtent == pixels.size() * DocumentImage::EmuPerPixel && largeExtent.width() < large.width() * DocumentImage::EmuPerPixel
        && qAbs(largeExtent.width() - 2 * largeExtent.height()) <= 1,
        QStringLiteral("New picture sizing should shrink large pictures proportionally and keep small ones at native size"));
}

void checkLegacyPicturePreset(const QImage& pixels)
{
    QTextDocument document;
    NoteStyles::loadJournal(document);
    QTextCursor cursor(&document);
    const DocumentImage picture{QStringLiteral("images/legacy.png"), 54};
    picture.insert(cursor, pixels);
    const QJsonArray styles{QJsonArray{1, QStringLiteral("Legacy inline"), int(ImageStyle::Inline), 21, int(Qt::AlignHCenter), 0}};
    const QJsonArray links{QJsonArray{picture.path, 0, 1, 1, 1}};
    ImageStyles::restore(document, {{QStringLiteral("styles"), styles}, {QStringLiteral("links"), links}});
    const auto selection = ImageStyles::apply(DocumentImage::selectAt(&document, 0), 1);
    const auto restored = DocumentImage::fromFormat(DocumentImage::selectedFormat(selection));
    require(restored == picture && ImageStyles::styleId(selection) == 1 && !ImageStyles::current(selection).alignment
        && ImageStyles::library(document).value(1).name == u"Legacy inline",
        QStringLiteral("Legacy preset migration changed the saved size, alignment, or preset link"));
}

QSize resizeWrappedPicture(QTextEdit& editor)
{
    ImageSelection selection(editor);
    const auto drag = [&](Qt::Edges edges, QPointF delta) {
        const auto format = DocumentImage::selectedFormat(editor.textCursor());
        auto* document = editor.document();
        auto* frame = qobject_cast<QTextFrame*>(document->objectForFormat(format));
        require(frame, QStringLiteral("Resizing detached the wrapped picture from its frame"));
        const auto box = document->documentLayout()->frameBoundingRect(frame).translated(
            -editor.horizontalScrollBar()->value(), -editor.verticalScrollBar()->value());
        const QPointF start(edges.testFlag(Qt::RightEdge) ? box.right() : box.center().x(),
            edges.testFlag(Qt::BottomEdge) ? box.bottom() : box.center().y());
        QMouseEvent press(QEvent::MouseButtonPress, start, start, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent move(QEvent::MouseMove, start + delta, start + delta, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, start + delta, start + delta, Qt::LeftButton, Qt::NoButton,
            Qt::NoModifier);
        require(selection.mouseEvent(press) && selection.mouseEvent(move) && selection.mouseEvent(release),
            QStringLiteral("Could not drag the picture handle"));
        const auto resized = DocumentImage::selectedFormat(editor.textCursor());
        const auto picture = DocumentImage::fromFormat(resized);
        require(picture && picture->wrapped && ImageStyles::styleId(editor.textCursor()) == 3,
            QStringLiteral("Resizing changed the wrap layout or its style"));
        auto* updatedFrame = qobject_cast<QTextFrame*>(document->objectForFormat(resized));
        require(updatedFrame, QStringLiteral("The resized picture lost its floating frame"));
        const auto updated = document->documentLayout()->frameBoundingRect(updatedFrame);
        require(qAbs(updated.width() - resized.width()) < 1 && qAbs(updated.height() - resized.height()) < 1,
            QStringLiteral("Resized frame is %1 by %2, expected %3 by %4")
                .arg(updated.width()).arg(updated.height()).arg(resized.width()).arg(resized.height()));
        return picture->extent;
    };

    const auto before = DocumentImage::fromFormat(DocumentImage::selectedFormat(editor.textCursor()))->extent;
    const auto narrower = drag(Qt::RightEdge, {-32, 14});
    require(narrower.width() < before.width() && narrower.height() == before.height(),
        QStringLiteral("The side handle should change only the picture width"));
    const auto taller = drag(Qt::BottomEdge, {14, 32});
    require(taller.width() == narrower.width() && taller.height() > narrower.height(),
        QStringLiteral("The bottom handle should change only the picture height"));
    const auto larger = drag(Qt::RightEdge | Qt::BottomEdge, {30, 28});
    require(larger.width() > taller.width() && larger.height() > taller.height()
        && qAbs(qreal(larger.width()) / larger.height() - qreal(taller.width()) / taller.height()) < 0.00001,
        QStringLiteral("The corner should preserve the picture's new aspect ratio"));
    return larger;
}

void checkWrappedPicture(const QImage& pixels, const QByteArray& imageBytes)
{
    QTextEdit editor;
    editor.resize(700, 540);
    auto& document = *editor.document();
    const QString paragraph = QStringLiteral("The picture shares the space with the text of this paragraph. ").repeated(12).trimmed();
    NoteStyles::loadJournal(document, paragraph);
    document.setTextWidth(610);
    const DocumentImage image{QStringLiteral("images/wrap-test.png")};
    QTextCursor cursor(&document);
    cursor.setPosition(10);
    image.insert(cursor, pixels);
    const auto selected = ImageStyles::apply(DocumentImage::selectAt(&document, cursor.position() - 1), 3);
    const auto imageFormat = DocumentImage::selectedFormat(selected);
    const auto placed = DocumentImage::fromFormat(imageFormat);
    require(placed && placed->wrapped && placed->alignment == Qt::AlignRight && selected.selectionStart() == 0,
        QStringLiteral("A wrapped picture should be attached to the paragraph start"));
    auto* frame = qobject_cast<QTextFrame*>(document.objectForFormat(imageFormat));
    require(frame && frame->frameFormat().position() == QTextFrameFormat::FloatRight,
        QStringLiteral("The page layout did not use a right-hand floating image"));
    editor.setTextCursor(selected);
    const auto resized = resizeWrappedPicture(editor);

    const ProjectFiles resources{{image.path, imageBytes}};
    const auto latex = NoteStyles::toLatex(document);
    require(latex.contains(QStringLiteral("\\MedleyWrap{r}{8}")), QStringLiteral("LaTeX did not export rectangular wrapping"));
    QTextDocument reopened;
    require(NoteStyles::fromLatex(reopened, latex, false, nullptr, resources) && NoteStyles::toLatex(reopened) == latex,
        QStringLiteral("Wrapped pictures did not survive the LaTeX round trip"));

    QString error;
    const auto docx = WordNote::exportWithTemplate(reopened, error, resources);
    require(!docx.isEmpty(), error);
    const auto archive = ProjectStorage::readZip(docx, error);
    require(archive && archive->value(QStringLiteral("word/document.xml")).contains("<wp:wrapSquare"),
        QStringLiteral("DOCX did not export the image with rectangular wrapping"));
    QTextDocument wordDocument;
    const auto word = WordNote::open(docx, wordDocument, error);
    require(bool(word), error);
    const auto runs = NoteStyles::runsOf(wordDocument.firstBlock());
    require(runs.size() == 2 && runs.first().image && runs.first().image->wrapped
        && runs.first().image->alignment == Qt::AlignRight && runs.first().image->extent == resized && runs.last().text == paragraph,
        QStringLiteral("Word round trip changed the wrap position or surrounding text"));
    require(word->imageResources().value(runs.first().image->path) == imageBytes,
        QStringLiteral("Export should keep the original picture bytes after stretching"));
    require(word->save(wordDocument, error) == docx, QStringLiteral("Original wrapped DOCX should remain byte-identical"));
}

void checkWrappedPictureDetail()
{
    constexpr int zoom = 2;
    constexpr int gap = 12;
    QImage pixels(128, 64, QImage::Format_RGB32);
    for (int y = 0; y < pixels.height(); ++y) {
        for (int x = 0; x < pixels.width(); ++x) {
            pixels.setPixel(x, y, x % 2 ? qRgb(255, 0, 255) : qRgb(0, 255, 0));
        }
    }
    const auto display = pixels.size() / zoom;
    const auto extent = display * DocumentImage::EmuPerPixel;
    const DocumentImage picture{QStringLiteral("images/detail.png"), 60, Qt::AlignRight, extent, 9, true};
    QTextDocument document;
    document.setTextWidth(600);
    QTextCursor cursor(&document);
    picture.insert(cursor, pixels);
    cursor.insertText(QStringLiteral("Text wraps next to the picture. ").repeated(6));

    auto* layout = document.documentLayout();
    const auto frames = document.rootFrame()->childFrames();
    require(frames.size() == 1, QStringLiteral("The detail fixture is missing its floating picture"));
    const auto rect = layout->frameBoundingRect(frames.first());
    require(rect.size() == QSizeF(display) + QSizeF(2 * gap, 0),
        QStringLiteral("Wrapped picture changed size or lost its spacing"));
    QImage rendered(pixels.width() + 2 * gap * zoom, pixels.height(), QImage::Format_RGB32);
    rendered.fill(Qt::white);
    QPainter painter(&rendered);
    painter.scale(zoom, zoom);
    painter.translate(-rect.topLeft());
    layout->draw(&painter, {});
    painter.end();
    require(rendered.copy(gap * zoom, 0, pixels.width(), pixels.height()) == pixels,
        QStringLiteral("Wrapped picture lost source pixels when drawn at 200%"));
    require(rendered.pixel(gap * zoom - 1, rendered.height() / 2) == qRgb(255, 255, 255)
        && rendered.pixel(rendered.width() - gap * zoom, rendered.height() / 2) == qRgb(255, 255, 255),
        QStringLiteral("The picture was drawn over its spacing"));
}

void checkWrappedPictureAfterPrecedingEdit(const QImage& pixels)
{
    QTextDocument document;
    NoteStyles::loadJournal(document, QStringLiteral("A preceding paragraph\n") + QString(480, u'a'));
    document.setPageSize({794, 1123});
    QTextCursor cursor(document.lastBlock());
    const DocumentImage picture{QStringLiteral("images/float-position.png"), 60, Qt::AlignRight,
        QSize(2292604, 1378319), 8, true};
    picture.insert(cursor, pixels);
    auto* layout = document.documentLayout();
    auto* floating = document.rootFrame()->childFrames().first();
    const auto geometry = [&] {
        layout->documentSize();
        const auto block = document.lastBlock();
        const auto image = layout->frameBoundingRect(floating);
        QList<qreal> lines;
        for (int i = 0; i < block.layout()->lineCount(); ++i) {
            const auto line = block.layout()->lineAt(i);
            lines.append(block.layout()->position().y() + line.y() + line.ascent() - image.bottom());
        }
        return std::pair{image, lines};
    };
    const auto [original, lines] = geometry();
    cursor = QTextCursor(document.firstBlock());
    cursor.insertBlock(cursor.blockFormat(), cursor.blockCharFormat());
    const auto [moved, movedLines] = geometry();
    require(moved.top() > original.top() + 1 && lines == movedLines,
        QStringLiteral("Inserting a line above a wrapped paragraph left its picture at the old vertical position"));
    document.undo();
    require(geometry() == std::pair{original, lines}, QStringLiteral("Undo left a wrapped picture at a stale position"));
    document.redo();
    require(geometry() == std::pair{moved, movedLines}, QStringLiteral("Redo left a wrapped picture at a stale position"));
}

void checkWordPictureLayout(const QImage& pixels, const QByteArray& imageBytes)
{
    QTextDocument document;
    const auto before = QString(142, u'a');
    const auto after = QString(94, u'd');
    const auto wrappedText = QString(400, u'a');
    NoteStyles::loadJournal(document, before + after + u'\n' + wrappedText);
    document.setUseDesignMetrics(true);
    document.setPageSize(QSizeF(794, 1123));
    auto frame = document.rootFrame()->frameFormat();
    frame.setLeftMargin(96);
    frame.setRightMargin(96);
    document.rootFrame()->setFrameFormat(frame);

    const auto path = QStringLiteral("images/layout.png");
    QTextCursor cursor(&document);
    cursor.setPosition(before.size());
    DocumentImage{path, 60, Qt::AlignHCenter, QSize(1203617, 800221)}.insert(cursor, pixels);
    NoteStyles::updatePictureParagraph(document.firstBlock());
    cursor = QTextCursor(document.lastBlock());
    DocumentImage{path, 60, Qt::AlignRight, QSize(2292604, 1378319), 8, true}.insert(cursor, pixels);

    QString error;
    const auto docx = WordNote::exportWithTemplate(document, error, {{path, imageBytes}});
    require(!docx.isEmpty(), error);
    const auto parts = ProjectStorage::readZip(docx, error);
    require(parts.has_value(), error);
    const auto xml = parts->value(QStringLiteral("word/document.xml"));
    require(xml.contains("<w:fitText") && xml.contains("w:val=\"MedleyPictureWrapLine\"")
        && xml.contains("<wp:effectExtent l=\"0\" t=\"0\" r=\"101600\" b=\"0\"/>"),
        QStringLiteral("The Word export lost justification, the anchor line, or the floating picture margin"));
    QTextDocument imported;
    const auto origin = WordNote::open(docx, imported, error);
    require(origin && !origin->hasUnmappedContent() && imported.toPlainText() == document.toPlainText()
        && origin->save(imported, error) == docx,
        QStringLiteral("Word layout hints changed editable text or broke the original DOCX round trip"));
}

void checkPictureStyleCycles(const QImage& pixels, int offset)
{
    QTextDocument document;
    const QString body = QString(420, u's');
    const QString text = QStringLiteral("s\n\n") + body;
    NoteStyles::loadJournal(document, text);
    document.setPageSize(QSizeF(794, 1123));
    const int insertion = document.lastBlock().position() + offset;
    QTextCursor cursor(&document);
    cursor.setPosition(insertion);
    DocumentImage{QStringLiteral("images/cycle.png"), 21}.insert(cursor, pixels);
    cursor = ImageStyles::apply(DocumentImage::selectAt(&document, insertion), 1);
    const auto baseline = document.documentLayout()->documentSize();
    const auto initialText = document.toPlainText();
    const auto lineWidths = [&] {
        QList<qreal> result;
        const auto* layout = document.lastBlock().layout();
        for (int i = 0; i < layout->lineCount(); ++i) {
            result.append(layout->lineAt(i).width());
        }
        return result;
    };
    const auto initialWidths = lineWidths();
    QSizeF wrappedSize;
    QList<qreal> wrappedWidths;
    for (int cycle = 0; cycle < 12; ++cycle) {
        cursor = ImageStyles::apply(cursor, 2);
        require(ImageStyles::current(cursor).layout == ImageStyle::Paragraph, QStringLiteral("Could not apply the picture paragraph style"));
        cursor = ImageStyles::apply(cursor, 3);
        require(ImageStyles::current(cursor).layout == ImageStyle::Wrap, QStringLiteral("Could not apply the wrapped picture style"));
        const auto wrappedLayout = document.documentLayout()->documentSize();
        if (cycle == 0) {
            wrappedSize = wrappedLayout;
            wrappedWidths = lineWidths();
        }
        require(wrappedLayout == wrappedSize && lineWidths() == wrappedWidths && document.rootFrame()->childFrames().size() == 1,
            QStringLiteral("Repeatedly wrapping the same picture changed its layout"));
        cursor = ImageStyles::apply(cursor, 1);
        const auto size = document.documentLayout()->documentSize();
        require(document.toPlainText() == initialText && document.blockCount() == 3 && cursor.selectionStart() == insertion,
            QStringLiteral("Style changes left extra paragraphs or changed the inline insertion point"));
        require(document.rootFrame()->childFrames().isEmpty() && size == baseline
            && lineWidths() == initialWidths,
            QStringLiteral("Wrapping left space reserved in the inline layout on cycle %1").arg(cycle + 1));
    }
    cursor = ImageStyles::apply(cursor, 3);
    document.documentLayout()->documentSize();
    document.undo();
    require(document.documentLayout()->documentSize() == baseline && lineWidths() == initialWidths,
        QStringLiteral("Undoing the wrap should restore the inline line widths"));
    document.redo();
    require(document.documentLayout()->documentSize() == wrappedSize && lineWidths() == wrappedWidths,
        QStringLiteral("Redoing the wrap should reserve space for just the active picture"));
}

}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    checkHeadingEnter(PageMode::Continuous);
    checkHeadingEnter(PageMode::SinglePage);
    checkHeadingEnter(PageMode::Continuous, 113, 113);
    checkHeadingEnter(PageMode::SinglePage, NoteStyles::StyleSettings::SameNextStyle, 112);
    const QTemporaryDir temporary;
    require(temporary.isValid(), QStringLiteral("Could not create test directory"));
    checkFollowingStyleRoundTrip(temporary);
    checkInlineFormatRoundTrip(temporary);

    QImage pixels(40, 20, QImage::Format_ARGB32);
    pixels.fill(QColor(34, 107, 85, 230));
    checkImageSizeAdjustment(pixels);
    checkTableRoundTrip(temporary);
    QByteArray imageBytes;
    QBuffer buffer(&imageBytes);
    buffer.open(QIODevice::WriteOnly);
    require(pixels.save(&buffer, "PNG"), QStringLiteral("Could not create test image"));
    checkPictureStyles(temporary, pixels, imageBytes);
    checkStyleOrderAndPictureContinuation(temporary, pixels, imageBytes);
    checkOrphanImageMarker(pixels, imageBytes);
    checkPictureClipboard(pixels);
    checkLegacyPicturePreset(pixels);
    checkWrappedPicture(pixels, imageBytes);
    checkWrappedPictureDetail();
    checkWrappedPictureAfterPrecedingEdit(pixels);
    checkWordPictureLayout(pixels, imageBytes);
    for (int offset : {0, 158, 420}) checkPictureStyleCycles(pixels, offset);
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
