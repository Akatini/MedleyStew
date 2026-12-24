#include "document_break.h"

#include "note_styles.h"
#include "page_header_footer.h"

#include <QCoreApplication>
#include <QPainterPath>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFormat>

std::span<const DocumentBreak* const> DocumentBreak::available()
{
    static const DocumentBreak* const types[] = {&PageBreak::instance(), &SectionBreak::instance()};
    return types;
}

const PageBreak& PageBreak::instance()
{
    static const PageBreak type;
    return type;
}

QString PageBreak::label() const
{
    return QCoreApplication::translate("DocumentBreak", "分页符");
}

const QPainterPath& PageBreak::markerShape() const
{
    static const QPainterPath shape = [] {
        QPainterPath path;
        path.moveTo(4, 7);
        path.lineTo(4, 3);
        path.lineTo(15, 3);
        path.lineTo(15, 7);
        path.moveTo(4, 12);
        path.lineTo(4, 16);
        path.lineTo(15, 16);
        path.lineTo(15, 12);
        for (const qreal x : {2.5, 8.0, 13.5}) {
            path.moveTo(x, 9.5);
            path.lineTo(x + 3, 9.5);
        }
        return path;
    }();
    return shape;
}

QStringView PageBreak::latexCommand() const
{
    return u"\\newpage";
}

QList<QKeySequence> PageBreak::shortcuts() const
{
    return {QKeySequence(Qt::CTRL | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::Key_Enter)};
}

bool PageBreak::isBefore(const QTextBlock& block) const
{
    return block.isValid() && !SectionBreak::instance().isBefore(block)
        && block.blockFormat().pageBreakPolicy().testFlag(QTextFormat::PageBreak_AlwaysBefore);
}

void PageBreak::setBefore(QTextCursor cursor, bool enabled) const
{
    cursor.clearSelection();
    auto format = cursor.blockFormat();
    auto policy = format.pageBreakPolicy();
    if (!enabled && SectionBreak::instance().isBefore(cursor.block())) {
        return;
    }
    if (policy.testFlag(QTextFormat::PageBreak_AlwaysBefore) == enabled) {
        return;
    }

    policy.setFlag(QTextFormat::PageBreak_AlwaysBefore, enabled);
    format.setPageBreakPolicy(policy);
    NoteStyles::updateParagraphTopMargin(cursor.block(), format);
    cursor.setBlockFormat(format);
}

QTextCursor PageBreak::insert(QTextCursor cursor) const
{
    cursor.setPosition(cursor.selectionStart());
    cursor.beginEditBlock();
    const bool createsBlankParagraph = cursor.atBlockStart()
        && (cursor.atStart() || isBefore(cursor.block()));
    const auto previous = cursor.block();
    if (!cursor.atBlockStart() || createsBlankParagraph) {
        cursor.insertBlock();
    }
    if (createsBlankParagraph) {
        NoteStyles::applyStyle(QTextCursor(previous), NoteStyles::Style::Body);
    }
    setBefore(cursor, true);
    cursor.endEditBlock();
    return cursor;
}

const SectionBreak& SectionBreak::instance()
{
    static const SectionBreak type;
    return type;
}

QString SectionBreak::label() const
{
    return QCoreApplication::translate("DocumentBreak", "分节符");
}

const QPainterPath& SectionBreak::markerShape() const
{
    static const QPainterPath shape = [] {
        QPainterPath path;
        path.moveTo(4, 3);
        path.lineTo(15, 3);
        path.lineTo(15, 7);
        path.moveTo(4, 12);
        path.lineTo(4, 16);
        path.lineTo(15, 16);
        path.lineTo(15, 12);
        path.moveTo(2.5, 9.5);
        path.lineTo(16.5, 9.5);
        path.moveTo(16.5, 9.5);
        path.lineTo(13.5, 7);
        path.moveTo(16.5, 9.5);
        path.lineTo(13.5, 12);
        return path;
    }();
    return shape;
}

QStringView SectionBreak::latexCommand() const
{
    return u"\\newpage";
}

QList<QKeySequence> SectionBreak::shortcuts() const
{
    return {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Enter)};
}

bool SectionBreak::isBefore(const QTextBlock& block) const
{
    return block.isValid() && block.blockFormat().boolProperty(PageHeaderFooter::SectionBreakProperty);
}

void SectionBreak::setBefore(QTextCursor cursor, bool enabled) const
{
    cursor.clearSelection();
    auto block = cursor.block();
    if (!block.isValid()) return;
    auto format = cursor.blockFormat();
    const bool currently = format.boolProperty(PageHeaderFooter::SectionBreakProperty);
    if (currently == enabled) return;
    auto policy = format.pageBreakPolicy();
    if (enabled) {
        auto* document = cursor.document();
        const int currentSection = document ? PageHeaderFooter::sectionIndexAt(*document, block.position()) : 0;
        const auto previous = document ? PageHeaderFooter::section(*document, currentSection) : PageHeaderFooter::defaultSection();
        const auto next = PageHeaderFooter::newSectionAfter(previous);
        format.setProperty(PageHeaderFooter::SectionBreakProperty, true);
        format.setProperty(PageHeaderFooter::SectionSettingsProperty, PageHeaderFooter::encodeSection(next));
        policy.setFlag(QTextFormat::PageBreak_AlwaysBefore, true);
    } else {
        format.clearProperty(PageHeaderFooter::SectionBreakProperty);
        format.clearProperty(PageHeaderFooter::SectionSettingsProperty);
        policy.setFlag(QTextFormat::PageBreak_AlwaysBefore, false);
    }
    format.setPageBreakPolicy(policy);
    NoteStyles::updateParagraphTopMargin(block, format);
    cursor.setBlockFormat(format);
}

QTextCursor SectionBreak::insert(QTextCursor cursor) const
{
    cursor.setPosition(cursor.selectionStart());
    cursor.beginEditBlock();
    const bool createsBlankParagraph = cursor.atBlockStart()
        && (cursor.atStart() || isBefore(cursor.block()));
    const auto previous = cursor.block();
    if (!cursor.atBlockStart() || createsBlankParagraph) {
        cursor.insertBlock();
    }
    if (createsBlankParagraph) {
        NoteStyles::applyStyle(QTextCursor(previous), NoteStyles::Style::Body);
    }
    auto format = cursor.blockFormat();
    format.clearProperty(PageHeaderFooter::SectionBreakProperty);
    format.clearProperty(PageHeaderFooter::SectionSettingsProperty);
    format.setPageBreakPolicy(format.pageBreakPolicy().setFlag(QTextFormat::PageBreak_AlwaysBefore, false));
    cursor.setBlockFormat(format);
    setBefore(cursor, true);
    cursor.endEditBlock();
    return cursor;
}
