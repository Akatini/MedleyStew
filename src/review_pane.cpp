#include "review_pane.h"
#include "note_styles.h"

#include <QFontDatabase>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextDocument>
#include <QVBoxLayout>

ReviewPane::ReviewPane(const QTextDocument& document, QWidget* parent)
    : QWidget(parent), document_(document), sourceView_(new QPlainTextEdit(this))
{
    setObjectName("reviewPane");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    sourceView_->setObjectName("reviewSource");
    sourceView_->setAccessibleName(tr("LaTeX 源码预览"));
    sourceView_->setReadOnly(true);
    sourceView_->setFrameShape(QFrame::NoFrame);
    sourceView_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    sourceView_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    sourceView_->document()->setDocumentMargin(20);
    layout->addWidget(sourceView_);
}

void ReviewPane::setActive(bool active)
{
    active_ = active;
    setVisible(active);
    if (active) {
        noteChanged();
    }
}

void ReviewPane::noteChanged()
{
    if (!active_) {
        return;
    }
    const QString source = NoteStyles::toLatex(document_);
    const QString previous = sourceView_->toPlainText();
    if (source == previous) {
        return;
    }
    const int scroll = sourceView_->verticalScrollBar()->value();
    sourceView_->setPlainText(source);
    if (previous.isEmpty()) {
        auto body = sourceView_->document()->find(QStringLiteral("\\begin{document}"));
        body.clearSelection();
        sourceView_->setTextCursor(body);
        sourceView_->ensureCursorVisible();
    } else {
        sourceView_->verticalScrollBar()->setValue(scroll);
    }
}

void ReviewPane::reset()
{
    sourceView_->clear();
    noteChanged();
}
