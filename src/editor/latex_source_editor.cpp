#include "latex_source_editor.h"

#include <QFontDatabase>
#include <QPainter>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSyntaxHighlighter>
#include <QTextBlock>

namespace {

constexpr int SourceFontSize = 10;

class LatexHighlight final : public QSyntaxHighlighter
{
public:
    explicit LatexHighlight(QTextDocument* document) : QSyntaxHighlighter(document) {}

protected:
    void highlightBlock(const QString& text) override
    {
        static const QRegularExpression tokens(QStringLiteral(
            R"((\\(?:[A-Za-z@]+|.))|(%.*$)|(#\d+|\d+(?:\.\d+)?(?:bp|pt))|([{}\[\]]))"));
        auto matches = tokens.globalMatch(text);
        while (matches.hasNext()) {
            const auto token = matches.next();
            QTextCharFormat format;
            if (token.hasCaptured(1)) {
                format.setForeground(QColor("#593095"));
                format.setFontWeight(QFont::DemiBold);
            } else if (token.hasCaptured(2)) {
                format.setForeground(QColor("#536960"));
            } else if (token.hasCaptured(3)) {
                format.setForeground(QColor("#09614b"));
            } else {
                format.setForeground(QColor("#7f4c17"));
            }
            setFormat(token.capturedStart(), token.capturedLength(), format);
        }
    }
};

}

class LatexSourceEditor::Gutter final : public QWidget
{
public:
    explicit Gutter(LatexSourceEditor* editor) : QWidget(editor), editor_(editor) {}

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), QColor("#f0f5f3"));
        painter.setPen(QColor("#d7e0da"));
        painter.drawLine(width() - 1, 0, width() - 1, height());
        painter.setPen(QColor("#536960"));
        painter.setFont(editor_->font());
        for (auto block = editor_->firstVisibleBlock(); block.isValid(); block = block.next()) {
            const auto y = editor_->blockBoundingGeometry(block).translated(editor_->contentOffset()).top();
            if (y >= height()) {
                break;
            }
            painter.drawText(0, qRound(y), width() - 8, editor_->fontMetrics().height(),
                             Qt::AlignRight | Qt::AlignVCenter, QString::number(block.blockNumber() + 1));
        }
    }

private:
    LatexSourceEditor* editor_;
};

LatexSourceEditor::LatexSourceEditor(QWidget* parent) : QPlainTextEdit(parent), gutter_(new Gutter(this))
{
    setAccessibleName(tr("LaTeX 源码"));
    setFrameShape(QFrame::NoFrame);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    auto codeFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    codeFont.setFamilies({QStringLiteral("Consolas"), QStringLiteral("Monospace")});
    codeFont.setPointSize(SourceFontSize);
    setFont(codeFont);
    setStyleSheet(QStringLiteral("background: #f0f5f3; color: #24382f;"));
    new LatexHighlight(document());
    connect(this, &QPlainTextEdit::blockCountChanged, this, &LatexSourceEditor::layoutGutter);
    connect(this, &QPlainTextEdit::updateRequest, this, [this] { gutter_->update(); });
    viewport()->installEventFilter(this);
    verticalScrollBar()->installEventFilter(this);
    horizontalScrollBar()->installEventFilter(this);
    layoutGutter();
}

void LatexSourceEditor::changeZoom(int steps)
{
    const int next = ViewZoom::boundedSteps(zoomSteps_ + steps);
    if (next == zoomSteps_) {
        return;
    }
    const int line = verticalScrollBar()->value();
    zoomSteps_ = next;
    auto codeFont = font();
    codeFont.setPointSizeF(SourceFontSize * ViewZoom::factor(zoomSteps_));
    setFont(codeFont);
    layoutGutter();
    verticalScrollBar()->setValue(line);
    emit zoomChanged(zoomSteps_);
}

int LatexSourceEditor::visibleLine() const
{
    return firstVisibleBlock().blockNumber() + 1;
}

void LatexSourceEditor::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);
    layoutGutter();
}

bool LatexSourceEditor::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Wheel) {
        auto& wheel = *static_cast<QWheelEvent*>(event);
        if (wheelInput_.accelerate(watched, wheel)) {
            return true;
        }
        const auto motion = wheelInput_.motion(wheel);
        if (motion.kind == ViewZoom::WheelMotion::Kind::Zoom) {
            changeZoom(motion.amount);
            return true;
        }
        if (motion.kind == ViewZoom::WheelMotion::Kind::Pan) {
            auto* scroll = horizontalScrollBar();
            scroll->setValue(scroll->value() + motion.amount);
            return true;
        }
    }
    return QPlainTextEdit::eventFilter(watched, event);
}

void LatexSourceEditor::layoutGutter()
{
    const int width = 16 + fontMetrics().horizontalAdvance(QString::number(qMax(99, blockCount())));
    setViewportMargins(width, 0, 0, 0);
    const auto area = viewport()->geometry();
    gutter_->setGeometry(area.left() - width, area.top(), width, area.height());
}
