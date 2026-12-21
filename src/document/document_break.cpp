#include "document_break.h"

#include "note_styles.h"

#include <QCoreApplication>
#include <QPainterPath>
#include <QTextBlock>

std::span<const DocumentBreak* const> DocumentBreak::available()
{
    static const DocumentBreak* const types[] = {&PageBreak::instance()};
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
    return block.isValid() && block.blockFormat().pageBreakPolicy().testFlag(QTextFormat::PageBreak_AlwaysBefore);
}

void PageBreak::setBefore(QTextCursor cursor, bool enabled) const
{
    cursor.clearSelection();
    auto format = cursor.blockFormat();
    auto policy = format.pageBreakPolicy();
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
