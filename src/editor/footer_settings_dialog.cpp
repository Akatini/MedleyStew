#include "footer_settings_dialog.h"
#include "document/expression_spec.h"
#include "expression_completion.h"
#include "page_script_guide.h"
#include "settings/user_settings.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCursor>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>
#include <QSyntaxHighlighter>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QWheelEvent>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QRegularExpression identifierRegex(QStringList names)
{
    std::sort(names.begin(), names.end(), [](const QString& left, const QString& right) {
        return left.size() > right.size();
    });
    QStringList escaped;
    for (const auto& name : names) escaped.append(QRegularExpression::escape(name));
    return QRegularExpression(QStringLiteral("\\b(?:%1)\\b").arg(escaped.join(u'|')));
}

class VariableHighlighter final : public QSyntaxHighlighter
{
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    void highlightBlock(const QString& text) override
    {
        static const QRegularExpression variables(identifierRegex(ExpressionSpec::documentedVariableNames()));
        QTextCharFormat variableFormat;
        variableFormat.setForeground(QColor(QStringLiteral("#1d5b4d")));
        variableFormat.setFontWeight(QFont::Bold);
        for (auto it = variables.globalMatch(text); it.hasNext();) {
            const auto match = it.next();
            setFormat(int(match.capturedStart()), int(match.capturedLength()), variableFormat);
        }
        static const QRegularExpression functions(identifierRegex(ExpressionSpec::functionNames()));
        QTextCharFormat layoutFormat;
        layoutFormat.setForeground(QColor(QStringLiteral("#2b5f8a")));
        layoutFormat.setFontWeight(QFont::Bold);
        for (auto it = functions.globalMatch(text); it.hasNext();) {
            const auto match = it.next();
            setFormat(int(match.capturedStart()), int(match.capturedLength()), layoutFormat);
        }
        QTextCharFormat stringFormat;
        stringFormat.setForeground(QColor(QStringLiteral("#7a4e2d")));
        static const QRegularExpression strings(QStringLiteral(R"((?:f)?\"(?:\\.|[^\"\\])*\")"));
        for (auto it = strings.globalMatch(text); it.hasNext();) {
            const auto match = it.next();
            setFormat(int(match.capturedStart()), int(match.capturedLength()), stringFormat);
        }
        static const QRegularExpression stringSingle(QStringLiteral(R"((?:f)?'(?:\\.|[^'\\])*')"));
        for (auto it = stringSingle.globalMatch(text); it.hasNext();) {
            const auto match = it.next();
            setFormat(int(match.capturedStart()), int(match.capturedLength()), stringFormat);
        }
    }
};

}

class FooterExpressionEdit final : public QTextEdit
{
public:
    explicit FooterExpressionEdit(QWidget* parent = nullptr) : QTextEdit(parent)
    {
        setObjectName(QStringLiteral("footerExpressionEdit"));
        setAcceptRichText(false);
        document()->setDocumentMargin(0);
        setFixedHeight(108);
        setLineWrapMode(QTextEdit::NoWrap);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setPlaceholderText(QStringLiteral(R"(例如：第 {PAGE} 页 / 共 {PAGES} 页
或：left(f"奇 {PAGE}") if PAGE % 2 else right(f"偶 {PAGE}"))"));
        new VariableHighlighter(document());
        connect(this, &QTextEdit::textChanged, this, [this] {
            if (!updatingCompletion_) scheduleCompletionUpdate(true);
        });
        connect(this, &QTextEdit::cursorPositionChanged, this, [this] {
            if (!updatingCompletion_) scheduleCompletionUpdate(false);
        });
    }

    void setInvalid(bool invalid)
    {
        if (property("invalid").toBool() == invalid) return;
        setProperty("invalid", invalid);
        style()->unpolish(this);
        style()->polish(this);
    }

protected:
    void keyPressEvent(QKeyEvent* event) override
    {
        if (completionPopup_ && completionPopup_->isVisible()) {
            if (completionPopup_->hasItems()) {
                const bool shift = event->modifiers() & Qt::ShiftModifier;
                switch (event->key()) {
                case Qt::Key_Up:
                    completionPopup_->moveSelection(-1);
                    event->accept();
                    return;
                case Qt::Key_Down:
                    completionPopup_->moveSelection(1);
                    event->accept();
                    return;
                case Qt::Key_Tab:
                    completionPopup_->moveSelection(shift ? -1 : 1);
                    event->accept();
                    return;
                case Qt::Key_Backtab:
                    completionPopup_->moveSelection(-1);
                    event->accept();
                    return;
                case Qt::Key_Return:
                case Qt::Key_Enter:
                    applyCompletion(completionPopup_->currentItem());
                    event->accept();
                    return;
                case Qt::Key_Escape:
                    completionPopup_->hide();
                    event->accept();
                    return;
                default:
                    break;
                }
            } else if (event->key() == Qt::Key_Escape) {
                completionPopup_->hide();
                event->accept();
                return;
            }
        }
        QTextEdit::keyPressEvent(event);
    }

    void focusOutEvent(QFocusEvent* event) override
    {
        if (completionPopup_ && completionPopup_->isVisible()) {
            QWidget* under = QApplication::widgetAt(QCursor::pos());
            if (!under || !completionPopup_->isAncestorOf(under)) completionPopup_->hide();
        }
        QTextEdit::focusOutEvent(event);
    }

    void wheelEvent(QWheelEvent* event) override
    {
        if (completionPopup_) completionPopup_->hide();
        QTextEdit::wheelEvent(event);
    }

private:
    void ensurePopup()
    {
        if (completionPopup_) return;
        completionPopup_ = new ExpressionCompletionPopup(window());
        completionPopup_->onActivated = [this](const ExpressionCompletionItem& item) {
            applyCompletion(item);
        };
        completionPopup_->hide();
    }

    void scheduleCompletionUpdate(bool allowSuggestions)
    {
        if (allowSuggestions) allowNextSuggestions_ = true;
        if (completionRefreshPending_) return;
        completionRefreshPending_ = true;
        QTimer::singleShot(0, this, [this] {
            completionRefreshPending_ = false;
            const bool allow = allowNextSuggestions_;
            allowNextSuggestions_ = false;
            updateCompletion(allow);
        });
    }

    void updateCompletion(bool allowSuggestions)
    {
        if (updatingCompletion_) return;
        if (!isVisible() || !hasFocus()) {
            if (completionPopup_) completionPopup_->hide();
            return;
        }
        ensurePopup();
        const auto result = computeExpressionCompletion(toPlainText(), textCursor().position(), allowSuggestions);
        lastCompletion_ = result;
        if (!result.visible) {
            completionPopup_->hide();
            return;
        }
        completionPopup_->setContent(result.items, result.hint);
        const QRect cursorBox = cursorRect();
        const QPoint anchor = viewport()->mapTo(window(), cursorBox.bottomLeft());
        const QPoint topAnchor = viewport()->mapTo(window(), cursorBox.topLeft());
        const int windowWidth = window()->width();
        const int windowHeight = window()->height();
        int x = qBound(8, anchor.x(), qMax(8, windowWidth - completionPopup_->width() - 8));
        int y = anchor.y() + 5;
        if (y + completionPopup_->height() > windowHeight - 8) {
            y = topAnchor.y() - completionPopup_->height() - 5;
        }
        y = qBound(8, y, qMax(8, windowHeight - completionPopup_->height() - 8));
        completionPopup_->move(x, y);
        completionPopup_->show();
        completionPopup_->raise();
    }

    void applyCompletion(const ExpressionCompletionItem& item)
    {
        if (!completionPopup_) return;
        const bool color = item.isColor || item.customColor;
        QString insertText = item.insertText;
        if (item.customColor) {
            const QColor initial(QStringLiteral("#7a8a82"));
            const QColor chosen = QColorDialog::getColor(initial, window(), tr("选择线条颜色"));
            if (!chosen.isValid()) return;
            const QString quote(QChar(u'"'));
            insertText = quote + chosen.name(QColor::HexRgb) + quote;
        }
        const int docEnd = qMax(0, document()->characterCount() - 1);
        const int start = qBound(0, lastCompletion_.replaceStart, docEnd);
        const int end = qBound(start, lastCompletion_.replaceEnd, docEnd);
        QTextCursor cursor = textCursor();
        updatingCompletion_ = true;
        cursor.setPosition(start);
        cursor.setPosition(end, QTextCursor::KeepAnchor);
        cursor.insertText(insertText);
        int newPosition = start + insertText.size();
        if (!color && item.cursorOffset > 0) {
            newPosition = start + qMin(item.cursorOffset, insertText.size());
        }
        cursor.setPosition(newPosition);
        setTextCursor(cursor);
        updatingCompletion_ = false;
        setFocus(Qt::OtherFocusReason);
        if (color) {
            completionPopup_->hide();
        } else if (!item.customColor && item.cursorOffset > 0) {
            updateCompletion(true);
        } else {
            completionPopup_->hide();
        }
    }

    ExpressionCompletionPopup* completionPopup_ = nullptr;
    ExpressionCompletionResult lastCompletion_;
    bool updatingCompletion_ = false;
    bool completionRefreshPending_ = false;
    bool allowNextSuggestions_ = false;
};

struct PresetEntry {
    QString name;
    QString expression;
};

struct PresetGroup {
    QString title;
    QList<PresetEntry> entries;
};

class PresetCard final : public QFrame
{
public:
    explicit PresetCard(const PresetEntry& entry, QWidget* parent = nullptr) : QFrame(parent)
    {
        setObjectName(QStringLiteral("presetCard"));
        setAttribute(Qt::WA_Hover, true);
        setCursor(Qt::PointingHandCursor);
        setToolTip(entry.expression);
        setProperty("searchText", entry.name + QLatin1Char(' ') + entry.expression);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(9, 6, 9, 6);
        layout->setSpacing(2);
        auto* title = new QLabel(entry.name, this);
        title->setObjectName(QStringLiteral("presetCardTitle"));
        title->setToolTip(entry.expression);
        title->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        auto* code = new QLabel(this);
        code->setObjectName(QStringLiteral("presetCardCode"));
        code->setTextFormat(Qt::PlainText);
        const QFontMetrics metrics(code->font());
        code->setText(metrics.elidedText(entry.expression, Qt::ElideRight, 224));
        code->setToolTip(entry.expression);
        code->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        layout->addWidget(title);
        layout->addWidget(code);
        setMinimumHeight(50);
    }

    std::function<void()> onActivated;

protected:
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
            if (onActivated) onActivated();
            event->accept();
            return;
        }
        QFrame::mouseReleaseEvent(event);
    }
};

class PresetPickerPopup final : public QFrame
{
public:
    explicit PresetPickerPopup(QWidget* anchor, QWidget* parent)
        : QFrame(parent, Qt::Dialog | Qt::FramelessWindowHint), anchor_(anchor)
    {
        setObjectName(QStringLiteral("presetPickerPopup"));
        setWindowModality(Qt::NonModal);
        setStyleSheet(QStringLiteral(R"QSS(
QFrame#presetPickerPopup {
    background: #fffefa;
    border: 1px solid #b8c9c0;
    border-radius: 8px;
}
QLineEdit#presetPickerSearch {
    background: #f1f6f2;
    color: #253431;
    border: 1px solid #c9d7cf;
    border-radius: 5px;
    padding: 5px 8px;
    font-size: 12px;
    selection-background-color: #d8eae0;
    selection-color: #17352b;
}
QScrollArea#presetPickerScroll {
    background: #fffefa;
    border: none;
}
QWidget#presetPickerContent {
    background: #fffefa;
}
QLabel#presetGroupTitle {
    color: #506962;
    font-size: 12px;
    font-weight: 600;
    padding: 1px 2px;
}
QFrame#presetCard {
    background: #ffffff;
    border: 1px solid #dbe4de;
    border-radius: 6px;
}
QFrame#presetCard:hover {
    background: #eef5f0;
    border-color: #9fb9aa;
}
QLabel#presetCardTitle {
    color: #253431;
    font-size: 13px;
    font-weight: 600;
    background: transparent;
    border: none;
}
QLabel#presetCardCode {
    color: #1d5b4d;
    font-family: 'Consolas', 'Courier New', monospace;
    font-size: 11px;
    background: transparent;
    border: none;
}
QLabel#presetPickerEmpty {
    color: #6e7d74;
    font-size: 12px;
    padding: 22px;
}
)QSS"));
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(10, 10, 10, 10);
        layout->setSpacing(8);

        search_ = new QLineEdit(this);
        search_->setObjectName(QStringLiteral("presetPickerSearch"));
        search_->setPlaceholderText(tr("搜索预设…"));
        search_->setClearButtonEnabled(true);
        search_->setAttribute(Qt::WA_InputMethodEnabled, true);
        setFocusProxy(search_);
        layout->addWidget(search_);

        scroll_ = new QScrollArea(this);
        scroll_->setObjectName(QStringLiteral("presetPickerScroll"));
        scroll_->setWidgetResizable(true);
        scroll_->setFrameShape(QFrame::NoFrame);
        scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        content_ = new QWidget(scroll_);
        content_->setObjectName(QStringLiteral("presetPickerContent"));
        contentLayout_ = new QVBoxLayout(content_);
        contentLayout_->setContentsMargins(0, 0, 4, 0);
        contentLayout_->setSpacing(8);
        scroll_->setWidget(content_);
        layout->addWidget(scroll_, 1);

        emptyLabel_ = new QLabel(tr("没有匹配的预设"), content_);
        emptyLabel_->setObjectName(QStringLiteral("presetPickerEmpty"));
        emptyLabel_->setAlignment(Qt::AlignCenter);
        emptyLabel_->hide();
        contentLayout_->addWidget(emptyLabel_);
        contentLayout_->addStretch(1);

        setFixedSize(560, 356);
        if (qApp) qApp->installEventFilter(this);

        connect(search_, &QLineEdit::textChanged, this, [this](const QString& text) {
            filter(text);
        });
        connect(search_, &QLineEdit::returnPressed, this, [this] {
            const auto frames = content_->findChildren<QFrame*>(QStringLiteral("presetCard"));
            for (auto* frame : frames) {
                auto* card = static_cast<PresetCard*>(frame);
                if (card->isVisible()) {
                    if (card->onActivated) card->onActivated();
                    return;
                }
            }
        });
    }

    void setGroups(const QList<PresetGroup>& groups)
    {
        allGroups_ = groups;
        {
            const QSignalBlocker blocker(search_);
            search_->clear();
        }
        rebuild(QString{});
    }

    void focusSearch()
    {
        search_->setFocus(Qt::OtherFocusReason);
        search_->selectAll();
    }

    std::function<void(const QString&)> onActivated;

protected:
    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Escape) {
            hide();
            event->accept();
            return;
        }
        QFrame::keyPressEvent(event);
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (isVisible()) {
            if (event->type() == QEvent::MouseButtonPress) {
                auto* mouse = static_cast<QMouseEvent*>(event);
                QWidget* target = QApplication::widgetAt(mouse->globalPosition().toPoint());
                const bool insidePopup = target && (target == this || isAncestorOf(target));
                const bool onAnchor = target && anchor_
                    && (target == anchor_ || anchor_->isAncestorOf(target));
                if (!insidePopup && !onAnchor) hide();
            } else if (event->type() == QEvent::KeyPress) {
                auto* key = static_cast<QKeyEvent*>(event);
                if (key->key() == Qt::Key_Escape) {
                    hide();
                    return true;
                }
            }
        }
        return QFrame::eventFilter(watched, event);
    }

private:
    void filter(const QString& text)
    {
        rebuild(text);
    }

    void rebuild(const QString& text)
    {
        for (auto* group : groupWidgets_) delete group;
        groupWidgets_.clear();
        const QString query = text.trimmed();
        for (const auto& group : allGroups_) {
            QList<PresetEntry> matches;
            for (const auto& entry : group.entries) {
                const QString searchText = entry.name + QLatin1Char(' ') + entry.expression;
                if (query.isEmpty() || searchText.contains(query, Qt::CaseInsensitive)) {
                    matches.append(entry);
                }
            }
            if (matches.isEmpty()) continue;
            auto* groupWidget = new QWidget(content_);
            auto* groupLayout = new QVBoxLayout(groupWidget);
            groupLayout->setContentsMargins(0, 0, 0, 0);
            groupLayout->setSpacing(5);
            auto* title = new QLabel(group.title, groupWidget);
            title->setObjectName(QStringLiteral("presetGroupTitle"));
            groupLayout->addWidget(title);
            auto* grid = new QGridLayout;
            grid->setContentsMargins(0, 0, 0, 0);
            grid->setHorizontalSpacing(8);
            grid->setVerticalSpacing(8);
            grid->setColumnStretch(0, 1);
            grid->setColumnStretch(1, 1);
            groupLayout->addLayout(grid);
            int index = 0;
            for (const auto& entry : matches) {
                auto* card = new PresetCard(entry, groupWidget);
                const QString expression = entry.expression;
                card->onActivated = [this, expression] {
                    QWidget* owner = parentWidget();
                    hide();
                    if (owner) owner->activateWindow();
                    if (onActivated) onActivated(expression);
                };
                grid->addWidget(card, index / 2, index % 2);
                ++index;
            }
            contentLayout_->insertWidget(contentLayout_->count() - 2, groupWidget);
            groupWidgets_.append(groupWidget);
        }
        emptyLabel_->setVisible(groupWidgets_.isEmpty());
        contentLayout_->invalidate();
        contentLayout_->activate();
        content_->updateGeometry();
        scroll_->verticalScrollBar()->setValue(0);
    }

    QLineEdit* search_ = nullptr;
    QScrollArea* scroll_ = nullptr;
    QWidget* content_ = nullptr;
    QVBoxLayout* contentLayout_ = nullptr;
    QLabel* emptyLabel_ = nullptr;
    QWidget* anchor_ = nullptr;
    QList<PresetGroup> allGroups_;
    QList<QWidget*> groupWidgets_;
};

class FooterPreviewWidget final : public QWidget
{
public:
    explicit FooterPreviewWidget(QWidget* parent = nullptr) : QWidget(parent)
    {
        setObjectName(QStringLiteral("footerPreview"));
        setMinimumHeight(184);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void setPreview(const QString& expression, PageHeaderFooter::NumberFormat format, int start,
                    PageHeaderFooter::Slot slot)
    {
        expression_ = expression;
        format_ = format;
        start_ = start;
        slot_ = slot;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF canvas = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(QPen(QColor(QStringLiteral("#dbe4de")), 1.0));
        painter.setBrush(QColor(QStringLiteral("#fffefa")));
        painter.drawRoundedRect(canvas, 7.0, 7.0);
        if (expression_.trimmed().isEmpty()) {
            painter.setPen(QColor(QStringLiteral("#6e7d74")));
            painter.drawText(rect(), Qt::AlignCenter,
                slot_ == PageHeaderFooter::Slot::Header ? tr("页眉为空，不显示页眉") : tr("页脚为空，不显示页脚"));
            return;
        }
        const auto compiled = FooterExpression::compile(expression_);
        if (!compiled.ok) {
            painter.setPen(QColor(QStringLiteral("#b03d32")));
            painter.drawText(rect(), Qt::AlignCenter, tr("代码有误，修正后显示预览"));
            return;
        }
        const int first = start_ > 0 ? start_ : 1;
        struct Sample {
            QString caption;
            FooterExpression::Context context;
        };
        QList<Sample> samples;
        const auto addSample = [&](const QString& caption, int index, int page, int section,
                                   int sectionPageIndex, int sectionPages) {
            FooterExpression::Context context;
            context.page = page;
            context.pages = 3;
            context.index = index;
            context.section = section;
            context.sections = 2;
            context.sectionPageIndex = sectionPageIndex;
            context.sectionPages = sectionPages;
            context.pageText = PageHeaderFooter::formatPageNumber(page, format_);
            samples.append(Sample{caption, context});
        };
        addSample(tr("第 1 节 · 首页 · 当前页码 %1").arg(PageHeaderFooter::formatPageNumber(first, format_)),
            0, first, 1, 0, 2);
        addSample(tr("第 1 节 · 次页 · 当前页码 %1").arg(PageHeaderFooter::formatPageNumber(first + 1, format_)),
            1, first + 1, 1, 1, 2);
        const int secondFirst = start_ > 0 ? start_ : first + 2;
        addSample(tr("第 2 节 · 首页 · 当前页码 %1").arg(PageHeaderFooter::formatPageNumber(secondFirst, format_)),
            2, secondFirst, 2, 0, 1);

        QFont captionFont = font();
        captionFont.setPointSizeF(9.0);
        QFont footerFont;
        footerFont.setFamilies({QStringLiteral("Times New Roman"), QStringLiteral("SimSun")});
        footerFont.setPointSizeF(10.5);
        const qreal rowHeight = (height() - 12.0) / 3.0;
        for (int index = 0; index < samples.size(); ++index) {
            const auto& sample = samples.at(index);
            const qreal top = 6.0 + index * rowHeight;
            painter.setFont(captionFont);
            painter.setPen(QColor(QStringLiteral("#6e7d74")));
            painter.drawText(QRectF(12.0, top, width() - 24.0, 16.0), Qt::AlignLeft | Qt::AlignVCenter, sample.caption);
            const QRectF paper(12.0, top + 17.0, width() - 24.0, rowHeight - 23.0);
            painter.setPen(QPen(QColor(QStringLiteral("#dbe4de")), 1.0));
            painter.setBrush(QColor(QStringLiteral("#ffffff")));
            painter.drawRoundedRect(paper, 4.0, 4.0);
            const auto evaluated = FooterExpression::evaluate(*compiled.node, sample.context);
            if (!evaluated.ok) continue;
            QString left, middle, right;
            if (evaluated.value.type == FooterExpression::ValueType::Layout) {
                left = evaluated.value.left;
                middle = evaluated.value.middle;
                right = evaluated.value.right;
            } else {
                middle = evaluated.value.text();
            }
            painter.setFont(footerFont);
            painter.setPen(QColor(QStringLiteral("#202a27")));
            const QFontMetricsF metrics(footerFont, painter.device());
            const qreal available = paper.width() - 24.0;
            const qreal leftX = paper.left() + 12.0;
            const qreal baseline = slot_ == PageHeaderFooter::Slot::Header
                ? paper.top() + metrics.ascent() + 5.0
                : paper.bottom() - metrics.descent() - 5.0;
            painter.setClipRect(paper);
            const qreal pointScale = qMax(1.0, painter.device()->logicalDpiY() / 72.0);
            const auto drawBorder = [&](const FooterExpression::BorderLine& border, qreal y) {
                if (!border.enabled) return;
                QColor borderColor(border.color);
                if (!borderColor.isValid()) borderColor = QColor(QStringLiteral("#000000"));
                QPen pen(borderColor);
                pen.setWidthF(qMax(0.5, border.width * pointScale));
                painter.setPen(pen);
                painter.drawLine(QPointF(leftX, y), QPointF(leftX + available, y));
                painter.setPen(QColor(QStringLiteral("#202a27")));
            };
            drawBorder(compiled.style.top, baseline - metrics.ascent() - 2.0 * pointScale);
            drawBorder(compiled.style.bottom, baseline + metrics.descent() + 2.0 * pointScale);
            if (!left.isEmpty()) painter.drawText(QPointF(leftX, baseline), left);
            if (!middle.isEmpty()) {
                const qreal x = leftX + (available - metrics.horizontalAdvance(middle)) / 2.0;
                painter.drawText(QPointF(x, baseline), middle);
            }
            if (!right.isEmpty()) {
                const qreal x = leftX + available - metrics.horizontalAdvance(right);
                painter.drawText(QPointF(x, baseline), right);
            }
            painter.setClipping(false);
        }
    }

private:
    QString expression_;
    PageHeaderFooter::Slot slot_ = PageHeaderFooter::Slot::Footer;
    PageHeaderFooter::NumberFormat format_ = PageHeaderFooter::NumberFormat::Arabic;
    int start_ = 0;
};

FooterSettingsDialog::FooterSettingsDialog(PageHeaderFooter::Slot slot,
    const PageHeaderFooter::FooterScript& script,
    const PageHeaderFooter::PageNumbering& numbering, int sectionIndex, int sectionCount, QWidget* parent)
    : QDialog(parent), slot_(slot),
      partName_(slot == PageHeaderFooter::Slot::Header ? tr("页眉") : tr("页脚"))
{
    setObjectName(QStringLiteral("footerSettingsDialog"));
    setWindowTitle(tr("%1设置").arg(partName_));
    setModal(false);
    setWindowModality(Qt::WindowModal);
    setMinimumWidth(780);
    resize(780, 560);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    auto* headerRow = new QHBoxLayout;
    headerRow->setSpacing(8);
    sectionInfo_ = new QLabel(this);
    sectionInfo_->setObjectName(QStringLiteral("pagePanelHint"));
    sectionInfo_->setText(tr("正在编辑第 %1 节 / 共 %2 节 · 光标所在节")
        .arg(qBound(1, sectionIndex + 1, qMax(1, sectionCount))).arg(qMax(1, sectionCount)));
    helpToggle_ = new QToolButton(this);
    helpToggle_->setObjectName(QStringLiteral("footerHelpToggle"));
    helpToggle_->setText(tr("变量、语法与示例…"));
    helpToggle_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    helpToggle_->setCursor(Qt::PointingHandCursor);
    helpToggle_->setToolTip(tr("在独立窗口中查看全部函数、变量、用法与效果"));
    headerRow->addWidget(sectionInfo_);
    headerRow->addStretch();
    headerRow->addWidget(helpToggle_);
    layout->addLayout(headerRow);

    auto* presetRow = new QHBoxLayout;
    presetRow->setSpacing(7);
    auto* presetLabel = new QLabel(tr("预设"), this);
    presetLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    presetButton_ = new QPushButton(tr("选择预设…"), this);
    presetButton_->setObjectName(QStringLiteral("footerPresetButton"));
    presetButton_->setCursor(Qt::PointingHandCursor);
    presetButton_->setMinimumWidth(200);
    presetButton_->setToolTip(tr("打开分组预设选择面板，可搜索并点击应用"));
    savePresetButton_ = new QPushButton(tr("保存…"), this);
    savePresetButton_->setObjectName(QStringLiteral("footerPresetSave"));
    savePresetButton_->setToolTip(tr("把当前%1代码保存为自定义预设").arg(partName_));
    deletePresetButton_ = new QPushButton(tr("删除…"), this);
    deletePresetButton_->setObjectName(QStringLiteral("footerPresetDelete"));
    deletePresetButton_->setToolTip(tr("删除自定义%1预设").arg(partName_));
    presetRow->addWidget(presetLabel);
    presetRow->addWidget(presetButton_);
    presetRow->addWidget(savePresetButton_);
    presetRow->addWidget(deletePresetButton_);
    presetRow->addStretch();
    layout->addLayout(presetRow);

    auto* codeLabel = new QLabel(tr("%1代码").arg(partName_), this);
    codeLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    layout->addWidget(codeLabel);
    expression_ = new FooterExpressionEdit(this);
    expression_->setAccessibleName(tr("%1表达式").arg(partName_));
    layout->addWidget(expression_);

    auto* statusRow = new QHBoxLayout;
    statusRow->setSpacing(8);
    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("footerStatus"));
    status_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    status_->setWordWrap(true);
    statusRow->addWidget(status_, 1);
    layout->addLayout(statusRow);

    auto* previewLabel = new QLabel(tr("预览示例（代码修改后自动更新）"), this);
    previewLabel->setObjectName(QStringLiteral("pagePanelLabel"));
    layout->addWidget(previewLabel);
    preview_ = new FooterPreviewWidget(this);
    layout->addWidget(preview_);

    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    buttons->addStretch();
    cancelButton_ = new QPushButton(tr("取消"), this);
    cancelButton_->setObjectName(QStringLiteral("footerSettingsCancel"));
    okButton_ = new QPushButton(tr("确定"), this);
    okButton_->setObjectName(QStringLiteral("footerSettingsOk"));
    okButton_->setDefault(true);
    buttons->addWidget(cancelButton_);
    buttons->addWidget(okButton_);
    layout->addLayout(buttons);

    expression_->setPlainText(script.expression);
    format_ = numbering.format;
    start_ = numbering.start > 0 ? numbering.start : 0;

    connect(expression_, &QTextEdit::textChanged, this, [this] {
        validate();
    });
    connect(presetButton_, &QPushButton::clicked, this, &FooterSettingsDialog::openPresetPicker);
    connect(savePresetButton_, &QPushButton::clicked, this, &FooterSettingsDialog::saveCurrentPreset);
    connect(deletePresetButton_, &QPushButton::clicked, this, &FooterSettingsDialog::deletePreset);
    connect(helpToggle_, &QToolButton::clicked, this, &FooterSettingsDialog::openGuide);
    connect(cancelButton_, &QPushButton::clicked, this, &QDialog::reject);
    connect(okButton_, &QPushButton::clicked, this, &QDialog::accept);

    rebuildPresets();
    validate();
}

FooterSettingsDialog::~FooterSettingsDialog()
{
    delete guide_;
    guide_ = nullptr;
}

void FooterSettingsDialog::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
        raise();
    }
    QDialog::changeEvent(event);
}

PageHeaderFooter::FooterScript FooterSettingsDialog::script() const
{
    PageHeaderFooter::FooterScript result;
    result.expression = expression_->toPlainText();
    return result;
}

void FooterSettingsDialog::validate()
{
    const auto expression = expression_->toPlainText();
    QString error;
    if (!expression.trimmed().isEmpty()) {
        const auto compiled = FooterExpression::compile(expression);
        if (!compiled.ok) error = compiled.error;
    }
    hasError_ = !error.isEmpty();
    expression_->setInvalid(hasError_);
    expression_->setToolTip(error);
    okButton_->setEnabled(!hasError_);
    if (!error.isEmpty()) {
        status_->setText(tr("语法错误：%1").arg(error));
        status_->setProperty("state", QStringLiteral("error"));
    } else if (expression.trimmed().isEmpty()) {
        status_->setText(tr("%1为空（留空则不显示%1）").arg(partName_));
        status_->setProperty("state", QStringLiteral("ok"));
    } else {
        status_->setText(tr("语法正确"));
        status_->setProperty("state", QStringLiteral("ok"));
    }
    status_->style()->unpolish(status_);
    status_->style()->polish(status_);
    updatePreview();
}

void FooterSettingsDialog::updatePreview()
{
    if (!preview_) return;
    preview_->setPreview(expression_->toPlainText(), format_, start_, slot_);
}

void FooterSettingsDialog::rebuildPresets()
{
    const auto custom = slot_ == PageHeaderFooter::Slot::Header
        ? UserSettings::instance().headerPresets()
        : UserSettings::instance().footerPresets();
    deletePresetButton_->setEnabled(!custom.isEmpty());
    if (presetPopup_ && presetPopup_->isVisible()) presetPopup_->hide();
}

void FooterSettingsDialog::openPresetPicker()
{
    auto* popup = static_cast<PresetPickerPopup*>(presetPopup_);
    if (!popup) {
        popup = new PresetPickerPopup(presetButton_, this);
        popup->onActivated = [this](const QString& expression) {
            applyPresetExpression(expression);
        };
        presetPopup_ = popup;
    }
    if (popup->isVisible()) {
        popup->hide();
        return;
    }
    QList<PresetGroup> groups;
    groups.append(PresetGroup{tr("页码"), {
        {tr("第 X 页"), QStringLiteral("第 {PAGE} 页")},
        {tr("第 X 页 / 共 Y 页"), QStringLiteral("第 {PAGE} 页 / 共 {PAGES} 页")},
        {tr("X / Y"), QStringLiteral("{PAGE} / {PAGES}")},
        {tr("大写罗马页码"), QStringLiteral("{PAGE:ROMAN}")},
        {tr("小写罗马页码"), QStringLiteral("{PAGE:roman}")},
    }});
    groups.append(PresetGroup{tr("分节与条件"), {
        {tr("本节页码"), QStringLiteral("第 {PAGE} 页 / 共 {SECTION_PAGES} 页")},
        {tr("节与页码"), QStringLiteral("第 {SECTION} 节 · 第 {PAGE} 页")},
        {tr("首页封面"), QStringLiteral("{\"封面\" if INDEX == 0 else f\"第 {PAGE} 页\"}")},
        {tr("首页空白"), QStringLiteral("{\"\" if INDEX == 0 else PAGE}")},
        {tr("奇偶左右"), QStringLiteral("left(f\"奇 {PAGE}\") if PAGE % 2 else right(f\"偶 {PAGE}\")")},
        {tr("左右分布"), QStringLiteral("left(f\"第 {PAGE} 页\") + right(f\"共 {PAGES} 页\")")},
    }});
    groups.append(PresetGroup{tr("线条"), {
        {tr("上方横线"), QStringLiteral("line_above(f\"第 {PAGE} 页 / 共 {PAGES} 页\")")},
        {tr("下方横线"), QStringLiteral("line_below(f\"第 {PAGE} 页 / 共 {PAGES} 页\")")},
    }});
    const auto custom = slot_ == PageHeaderFooter::Slot::Header
        ? UserSettings::instance().headerPresets()
        : UserSettings::instance().footerPresets();
    if (!custom.isEmpty()) {
        PresetGroup customGroup;
        customGroup.title = tr("自定义预设");
        for (const auto& preset : custom) {
            customGroup.entries.append(PresetEntry{preset.name, preset.expression});
        }
        groups.append(std::move(customGroup));
    }
    popup->setGroups(groups);
    const QPoint anchor = presetButton_->mapToGlobal(QPoint(0, presetButton_->height() + 4));
    int x = anchor.x();
    int y = anchor.y();
    if (auto* currentScreen = presetButton_->screen()) {
        const QRect available = currentScreen->availableGeometry();
        x = qBound(available.left(), x,
            qMax(available.left(), available.right() - popup->width() + 1));
        if (y + popup->height() > available.bottom() + 1) {
            y = presetButton_->mapToGlobal(QPoint(0, 0)).y() - popup->height() - 4;
        }
        y = qBound(available.top(), y,
            qMax(available.top(), available.bottom() - popup->height() + 1));
    }
    popup->move(x, y);
    popup->show();
    popup->raise();
    popup->activateWindow();
    popup->focusSearch();
}

void FooterSettingsDialog::applyPresetExpression(const QString& expression)
{
    expression_->setPlainText(expression);
    QTextCursor cursor(expression_->document());
    cursor.movePosition(QTextCursor::End);
    expression_->setTextCursor(cursor);
    expression_->setFocus();
}

void FooterSettingsDialog::saveCurrentPreset()
{
    const auto expression = expression_->toPlainText();
    if (expression.trimmed().isEmpty()) {
        QMessageBox::information(this, tr("保存自定义预设"),
            tr("当前%1为空，请先填写%1代码。").arg(partName_));
        return;
    }
    bool accepted = false;
    const auto name = QInputDialog::getText(this, tr("保存自定义预设"), tr("预设名称"),
        QLineEdit::Normal, QString{}, &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    if (slot_ == PageHeaderFooter::Slot::Header) {
        UserSettings::instance().saveHeaderPreset(name, expression);
    } else {
        UserSettings::instance().saveFooterPreset(name, expression);
    }
    rebuildPresets();
    status_->setText(tr("已保存自定义预设「%1」").arg(name));
    status_->setProperty("state", QStringLiteral("ok"));
    status_->style()->unpolish(status_);
    status_->style()->polish(status_);
}

void FooterSettingsDialog::deletePreset()
{
    const auto custom = slot_ == PageHeaderFooter::Slot::Header
        ? UserSettings::instance().headerPresets()
        : UserSettings::instance().footerPresets();
    if (custom.isEmpty()) return;
    QStringList names;
    for (const auto& preset : custom) names.append(preset.name);
    bool accepted = false;
    const auto name = QInputDialog::getItem(this, tr("删除自定义预设"), tr("选择要删除的预设"),
        names, 0, false, &accepted);
    if (!accepted || name.isEmpty()) return;
    const auto answer = QMessageBox::question(this, tr("删除自定义预设"),
        tr("确定删除自定义预设「%1」？").arg(name), QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    if (slot_ == PageHeaderFooter::Slot::Header) {
        UserSettings::instance().removeHeaderPreset(name);
    } else {
        UserSettings::instance().removeFooterPreset(name);
    }
    rebuildPresets();
}

void FooterSettingsDialog::openGuide()
{
    if (!guide_) {
        guide_ = new PageScriptGuideDialog(nullptr);
        connect(this, &QDialog::finished, guide_, &QWidget::close);
    }
    if (!guide_->isVisible()) {
        const QRect parentRect = frameGeometry();
        int x = parentRect.right() + 15;
        int y = parentRect.top();
        int guideWidth = 980;
        int guideHeight = 720;
        if (auto* currentScreen = screen()) {
            const QRect available = currentScreen->availableGeometry();
            const int gap = 14;
            guideWidth = qMin(980, qMax(640, available.width() - 16));
            guideHeight = qMin(720, qMax(480, available.height() - 16));
            const int rightSpace = available.right() - parentRect.right() - gap;
            const int leftSpace = parentRect.left() - available.left() - gap;
            const int sideSpace = qMax(rightSpace, leftSpace);
            if (sideSpace >= 640) {
                guideWidth = qMin(guideWidth, sideSpace);
            }
            if (rightSpace >= guideWidth) {
                x = parentRect.right() + 1 + gap;
            } else if (leftSpace >= guideWidth) {
                x = parentRect.left() - gap - guideWidth;
            } else {
                // 屏幕放不下并排时，错开并保留设置窗口标题栏，方便点击后上浮。
                x = parentRect.left() + 56;
                y = parentRect.top() + 42;
            }
            x = qBound(available.left(), x,
                qMax(available.left(), available.right() - guideWidth + 1));
            y = qBound(available.top(), y,
                qMax(available.top(), available.bottom() - guideHeight + 1));
        } else {
            guide_->move(x, y);
        }
        guide_->resize(guideWidth, guideHeight);
        guide_->move(x, y);
    }
    guide_->show();
    guide_->raise();
    guide_->activateWindow();
}

std::optional<PageHeaderFooter::FooterScript> editFooterSettings(QWidget* parent,
    const PageHeaderFooter::FooterScript& script,
    const PageHeaderFooter::PageNumbering& numbering,
    int sectionIndex, int sectionCount)
{
    FooterSettingsDialog dialog(PageHeaderFooter::Slot::Footer, script, numbering, sectionIndex, sectionCount, parent);
    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
    return dialog.script();
}

std::optional<PageHeaderFooter::FooterScript> editHeaderSettings(QWidget* parent,
    const PageHeaderFooter::FooterScript& script,
    const PageHeaderFooter::PageNumbering& numbering,
    int sectionIndex, int sectionCount)
{
    FooterSettingsDialog dialog(PageHeaderFooter::Slot::Header, script, numbering, sectionIndex, sectionCount, parent);
    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
    return dialog.script();
}
