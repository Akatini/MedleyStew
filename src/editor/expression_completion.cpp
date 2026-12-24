#include "expression_completion.h"

#include <QColor>
#include <QFontMetrics>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTextDocument>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

constexpr int PopupWidth = 360;
constexpr int RowHeight = 27;
constexpr int VisibleRows = 6;

enum CompletionRole {
    DetailRole = Qt::UserRole + 1,
    ColorRole,
    CustomColorRole,
    InsertTextRole,
    CursorOffsetRole,
    IsColorRole,
};

bool isIdentifierStart(QChar ch)
{
    return (ch >= u'a' && ch <= u'z') || (ch >= u'A' && ch <= u'Z') || ch == u'_';
}

bool isIdentifierChar(QChar ch)
{
    return isIdentifierStart(ch) || (ch >= u'0' && ch <= u'9');
}

QString escapeHtml(QString text)
{
    text.replace(QChar(u'&'), QStringLiteral("&amp;"));
    text.replace(QChar(u'<'), QStringLiteral("&lt;"));
    text.replace(QChar(u'>'), QStringLiteral("&gt;"));
    return text;
}

struct FunctionSpec {
    const char* name;
    QStringList parameters;
    QStringList descriptions;
};

const FunctionSpec* functionSpec(const QString& name)
{
    static const QList<FunctionSpec> specs{
        {"left", {QStringLiteral("内容")},
            {QStringLiteral("内容：文本或表达式，例如 left(\"标题\")")}},
        {"middle", {QStringLiteral("内容")},
            {QStringLiteral("内容：文本或表达式")}},
        {"right", {QStringLiteral("内容")},
            {QStringLiteral("内容：文本或表达式，例如 right(f\"第 {PAGE} 页\")")}},
        {"line_above", {QStringLiteral("内容"), QStringLiteral("粗细"), QStringLiteral("颜色")},
            {QStringLiteral("内容：表达式或文本；含插值时请用 f-string"),
                QStringLiteral("粗细：单位 pt，范围 0.25～12，默认 0.5"),
                QStringLiteral("颜色：带引号的颜色，如 \"#7a8a82\" 或 \"gray\"，默认 #000000")}},
        {"line_below", {QStringLiteral("内容"), QStringLiteral("粗细"), QStringLiteral("颜色")},
            {QStringLiteral("内容：表达式或文本；含插值时请用 f-string"),
                QStringLiteral("粗细：单位 pt，范围 0.25～12，默认 0.5"),
                QStringLiteral("颜色：带引号的颜色，如 \"#7a8a82\" 或 \"gray\"，默认 #000000")}},
    };
    for (const auto& spec : specs) {
        if (name == QLatin1StringView(spec.name)) return &spec;
    }
    return nullptr;
}

struct CallFrame {
    QString name;
    int argIndex = 0;
    int argStart = 0;
    int openPos = -1;
};

struct LexContext {
    bool stringMode = false;
    QChar quote;
    bool fstring = false;
    bool escaped = false;
    int quoteStart = -1;
    bool fExpr = false;
    int braceDepth = 0;
};

struct ScanResult {
    QList<CallFrame> frames;
    bool inString = false;
    QChar quote;
    int quoteStart = -1;
};

ScanResult scanWithCalls(const QString& text, int cursorPosition)
{
    const int limit = qBound(0, cursorPosition, int(text.size()));
    QList<LexContext> contexts;
    contexts.append(LexContext{});
    QList<CallFrame> frames;
    int i = 0;
    while (i < limit) {
        if (contexts.isEmpty()) contexts.append(LexContext{});
        LexContext& ctx = contexts.last();
        const QChar ch = text.at(i);
        if (ctx.stringMode) {
            if (ctx.escaped) {
                ctx.escaped = false;
                ++i;
                continue;
            }
            if (ch == u'\\') {
                ctx.escaped = true;
                ++i;
                continue;
            }
            if (ch == ctx.quote) {
                contexts.removeLast();
                ++i;
                continue;
            }
            if (ctx.fstring && ch == u'{') {
                if (i + 1 < limit && text.at(i + 1) == u'{') {
                    i += 2;
                    continue;
                }
                LexContext expression;
                expression.fExpr = true;
                contexts.append(expression);
                ++i;
                continue;
            }
            if (ctx.fstring && ch == u'}') {
                if (i + 1 < limit && text.at(i + 1) == u'}') {
                    i += 2;
                    continue;
                }
                ++i;
                continue;
            }
            ++i;
            continue;
        }
        if ((ch == u'f' || ch == u'F') && i + 1 < limit
            && (text.at(i + 1) == u'"' || text.at(i + 1) == u'\'')
            && (i == 0 || !isIdentifierChar(text.at(i - 1)))) {
            LexContext string;
            string.stringMode = true;
            string.fstring = true;
            string.quote = text.at(i + 1);
            string.quoteStart = i + 1;
            contexts.append(string);
            i += 2;
            continue;
        }
        if (ch == u'"' || ch == u'\'') {
            LexContext string;
            string.stringMode = true;
            string.quote = ch;
            string.quoteStart = i;
            contexts.append(string);
            ++i;
            continue;
        }
        if (ch == u'(') {
            int j = i - 1;
            while (j >= 0 && text.at(j).isSpace()) --j;
            const int end = j + 1;
            while (j >= 0 && isIdentifierChar(text.at(j))) --j;
            CallFrame frame;
            frame.name = text.mid(j + 1, end - j - 1);
            frame.argStart = i + 1;
            frame.openPos = i;
            frames.append(frame);
            ++i;
            continue;
        }
        if (ch == u',') {
            if (!frames.isEmpty()) {
                frames.last().argIndex++;
                frames.last().argStart = i + 1;
            }
            ++i;
            continue;
        }
        if (ch == u')') {
            if (!frames.isEmpty()) frames.removeLast();
            ++i;
            continue;
        }
        if (ctx.fExpr && ch == u'{') {
            ctx.braceDepth++;
            ++i;
            continue;
        }
        if (ctx.fExpr && ch == u'}') {
            if (ctx.braceDepth > 0) {
                ctx.braceDepth--;
            } else {
                contexts.removeLast();
            }
            ++i;
            continue;
        }
        ++i;
    }
    ScanResult result;
    result.frames = frames;
    if (!contexts.isEmpty() && contexts.last().stringMode) {
        result.inString = true;
        result.quote = contexts.last().quote;
        result.quoteStart = contexts.last().quoteStart;
    }
    return result;
}

int findClosingQuote(const QString& text, int from, QChar quote)
{
    bool escaped = false;
    for (int i = qMax(0, from); i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (escaped) {
            escaped = false;
            continue;
        }
        if (ch == u'\\') {
            escaped = true;
            continue;
        }
        if (ch == quote) return i;
    }
    return -1;
}

int activeFunctionFrame(const QList<CallFrame>& frames)
{
    for (int index = int(frames.size()) - 1; index >= 0; --index) {
        if (functionSpec(frames.at(index).name)) return index;
    }
    return -1;
}

ExpressionParameterHint makeHint(const CallFrame& frame)
{
    ExpressionParameterHint hint;
    const auto* spec = functionSpec(frame.name);
    if (!spec) return hint;
    hint.functionName = frame.name;
    hint.parameters = spec->parameters;
    const bool overflow = frame.argIndex >= spec->parameters.size();
    hint.activeIndex = overflow ? spec->parameters.size() - 1
        : qBound(0, frame.argIndex, spec->parameters.size() - 1);
    if (overflow) {
        hint.description = QStringLiteral("参数数量超出函数定义");
    } else {
        hint.description = QStringLiteral("参数 %1/%2 · %3")
            .arg(hint.activeIndex + 1).arg(spec->parameters.size())
            .arg(spec->descriptions.value(hint.activeIndex));
    }
    return hint;
}

QList<ExpressionCompletionItem> symbolItems(const QString& prefix, bool allowSuggestions)
{
    QList<ExpressionCompletionItem> items;
    if (!allowSuggestions || prefix.isEmpty() || !isIdentifierStart(prefix.at(0))) return items;
    const auto add = [&](const QString& label, const QString& detail, const QString& insert,
                         int cursorOffset = 0) {
        if (!label.startsWith(prefix)) return;
        ExpressionCompletionItem item;
        item.label = label;
        item.detail = detail;
        item.insertText = insert;
        item.cursorOffset = cursorOffset;
        items.append(std::move(item));
    };
    add(QStringLiteral("left()"), QStringLiteral("布局函数 · 左栏"), QStringLiteral("left()"), 5);
    add(QStringLiteral("middle()"), QStringLiteral("布局函数 · 中栏"), QStringLiteral("middle()"), 7);
    add(QStringLiteral("right()"), QStringLiteral("布局函数 · 右栏"), QStringLiteral("right()"), 6);
    add(QStringLiteral("line_above()"), QStringLiteral("线条样式 · 内容上方划线"),
        QStringLiteral("line_above()"), 11);
    add(QStringLiteral("line_below()"), QStringLiteral("线条样式 · 内容下方划线"),
        QStringLiteral("line_below()"), 11);
    add(QStringLiteral("PAGE"), QStringLiteral("当前逻辑页码数值"), QStringLiteral("PAGE"));
    add(QStringLiteral("PAGES"), QStringLiteral("文档总页数"), QStringLiteral("PAGES"));
    add(QStringLiteral("INDEX"), QStringLiteral("物理页下标（从 0 开始）"), QStringLiteral("INDEX"));
    add(QStringLiteral("SECTION"), QStringLiteral("当前节序号（从 1 开始）"), QStringLiteral("SECTION"));
    add(QStringLiteral("SECTION_INDEX"), QStringLiteral("当前节序号（从 0 开始）"),
        QStringLiteral("SECTION_INDEX"));
    add(QStringLiteral("SECTIONS"), QStringLiteral("文档总节数"), QStringLiteral("SECTIONS"));
    add(QStringLiteral("SECTION_PAGE_INDEX"), QStringLiteral("本节内页下标（从 0 开始）"),
        QStringLiteral("SECTION_PAGE_INDEX"));
    add(QStringLiteral("SECTION_PAGES"), QStringLiteral("本节总页数"), QStringLiteral("SECTION_PAGES"));
    add(QStringLiteral("True"), QStringLiteral("布尔值：真"), QStringLiteral("True"));
    add(QStringLiteral("False"), QStringLiteral("布尔值：假"), QStringLiteral("False"));
    return items;
}

QList<ExpressionCompletionItem> colorItems()
{
    QList<ExpressionCompletionItem> items;
    const struct {
        const char* hex;
        const char* name;
    } colors[] = {
        {"#000000", "黑色"},
        {"#333333", "深灰"},
        {"#506962", "墨灰"},
        {"#7a8a82", "灰绿"},
        {"#2e6b59", "绿色"},
        {"#2b5f8a", "蓝色"},
        {"#c0564b", "红色"},
        {"#d08a2e", "橙色"},
        {"#8e6bb0", "紫色"},
    };
    for (const auto& color : colors) {
        ExpressionCompletionItem item;
        item.label = QString::fromLatin1(color.hex);
        item.detail = QString::fromUtf8(color.name);
        item.insertText = QStringLiteral("\"%1\"").arg(QLatin1StringView(color.hex));
        item.color = QString::fromLatin1(color.hex);
        item.isColor = true;
        items.append(std::move(item));
    }
    ExpressionCompletionItem custom;
    custom.label = QStringLiteral("自定义颜色…");
    custom.detail = QStringLiteral("打开取色器");
    custom.isColor = true;
    custom.customColor = true;
    items.append(std::move(custom));
    return items;
}

bool looksLikeColorToken(const QString& text)
{
    if (text.isEmpty()) return true;
    return std::all_of(text.cbegin(), text.cend(), [](QChar ch) {
        return isIdentifierChar(ch) || ch == u'#';
    });
}

class CompletionDelegate final : public QStyledItemDelegate
{
public:
    explicit CompletionDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override
    {
        return QSize(PopupWidth - 4, RowHeight);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
        const QModelIndex& index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        const QRectF row = QRectF(option.rect).adjusted(2.0, 1.0, -2.0, -1.0);
        if (option.state & QStyle::State_Selected) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(QStringLiteral("#dcebe2")));
            painter->drawRoundedRect(row, 4.0, 4.0);
        } else if (option.state & QStyle::State_MouseOver) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(QStringLiteral("#eef3ef")));
            painter->drawRoundedRect(row, 4.0, 4.0);
        }
        const bool isColor = index.data(IsColorRole).toBool();
        const bool custom = index.data(CustomColorRole).toBool();
        const QString colorHex = index.data(ColorRole).toString();
        int textLeft = option.rect.left() + 9;
        if (isColor) {
            const QRectF swatch(option.rect.left() + 8, option.rect.center().y() - 7, 14, 14);
            if (!custom && !colorHex.isEmpty()) {
                painter->setPen(QPen(QColor(QStringLiteral("#b8c9c0")), 1.0));
                painter->setBrush(QColor(colorHex));
                painter->drawRoundedRect(swatch, 3.0, 3.0);
            } else {
                painter->setPen(QPen(QColor(QStringLiteral("#b8c9c0")), 1.0));
                painter->setBrush(QColor(QStringLiteral("#f1f6f2")));
                painter->drawRoundedRect(swatch, 3.0, 3.0);
                painter->setPen(QPen(QColor(QStringLiteral("#506962")), 1.4));
                painter->drawLine(QPointF(swatch.center().x() - 3.0, swatch.center().y()),
                    QPointF(swatch.center().x() + 3.0, swatch.center().y()));
                painter->drawLine(QPointF(swatch.center().x(), swatch.center().y() - 3.0),
                    QPointF(swatch.center().x(), swatch.center().y() + 3.0));
            }
            textLeft = option.rect.left() + 30;
        }
        const QString label = index.data(Qt::DisplayRole).toString();
        const QString detail = index.data(DetailRole).toString();
        QFont labelFont = option.font;
        labelFont.setBold(true);
        painter->setFont(labelFont);
        painter->setPen(QColor(QStringLiteral("#253431")));
        const QFontMetrics labelMetrics(labelFont);
        const int labelWidth = labelMetrics.horizontalAdvance(label);
        const QRect labelRect(textLeft, option.rect.top(), labelWidth + 2, option.rect.height());
        painter->drawText(labelRect, Qt::AlignLeft | Qt::AlignVCenter, label);
        QFont detailFont = option.font;
        detailFont.setPointSizeF(qMax(7.5, option.font.pointSizeF() - 1.0));
        const QFontMetrics detailMetrics(detailFont);
        const int detailLeft = textLeft + labelWidth + 10;
        const int detailWidth = option.rect.right() - 8 - detailLeft;
        if (detailWidth > 12) {
            painter->setFont(detailFont);
            painter->setPen(QColor(QStringLiteral("#6e7d74")));
            const QRect detailRect(detailLeft, option.rect.top(), detailWidth, option.rect.height());
            const QString elided = detailMetrics.elidedText(detail, Qt::ElideRight, detailWidth);
            painter->drawText(detailRect, Qt::AlignLeft | Qt::AlignVCenter, elided);
        }
        painter->restore();
    }
};

}

ExpressionCompletionResult computeExpressionCompletion(const QString& text, int cursorPosition,
    bool allowWordSuggestions)
{
    ExpressionCompletionResult result;
    const int cursor = qBound(0, cursorPosition, int(text.size()));
    const auto scan = scanWithCalls(text, cursor);
    const int frameIndex = activeFunctionFrame(scan.frames);
    const bool hasActiveFrame = frameIndex >= 0;
    const CallFrame activeFrame = hasActiveFrame ? scan.frames.at(frameIndex) : CallFrame{};
    const auto hint = hasActiveFrame ? makeHint(activeFrame) : ExpressionParameterHint{};
    result.hint = hint;
    result.replaceStart = cursor;
    result.replaceEnd = cursor;

    const bool styleFunction = hasActiveFrame
        && (activeFrame.name == u"line_above" || activeFrame.name == u"line_below");
    const bool colorContext = styleFunction && activeFrame.argIndex >= 2;
    if (colorContext) {
        const auto colors = colorItems();
        if (scan.inString) {
            const int closing = findClosingQuote(text, cursor, scan.quote);
            result.visible = true;
            result.colorContext = true;
            result.items = colors;
            result.replaceStart = scan.quoteStart >= 0 ? scan.quoteStart : cursor;
            result.replaceEnd = closing >= 0 ? closing + 1 : cursor;
            return result;
        }
        int tokenStart = activeFrame.argStart;
        while (tokenStart < cursor && tokenStart < text.size() && text.at(tokenStart).isSpace()) {
            ++tokenStart;
        }
        const QString segment = text.mid(tokenStart, cursor - tokenStart);
        const bool quoteValue = segment.startsWith(u'"') || segment.startsWith(u'\'');
        if (!quoteValue && looksLikeColorToken(segment)) {
            result.visible = true;
            result.colorContext = true;
            result.items = colors;
            result.replaceStart = tokenStart;
            result.replaceEnd = cursor;
            return result;
        }
        result.visible = hint.isValid();
        return result;
    }

    if (scan.inString) return result;

    int wordStart = cursor;
    while (wordStart > 0 && isIdentifierChar(text.at(wordStart - 1))) --wordStart;
    int wordEnd = cursor;
    while (wordEnd < text.size() && isIdentifierChar(text.at(wordEnd))) ++wordEnd;
    const QString prefix = text.mid(wordStart, cursor - wordStart);
    const auto items = symbolItems(prefix, allowWordSuggestions);
    if (!items.isEmpty()) {
        result.visible = true;
        result.items = items;
        result.replaceStart = wordStart;
        result.replaceEnd = wordEnd;
        return result;
    }
    if (hint.isValid()) result.visible = true;
    return result;
}

ExpressionCompletionPopup::ExpressionCompletionPopup(QWidget* parent) : QFrame(parent)
{
    setObjectName(QStringLiteral("expressionCompletionPopup"));
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFixedWidth(PopupWidth);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    hintLabel_ = new QLabel(this);
    hintLabel_->setObjectName(QStringLiteral("expressionCompletionHint"));
    hintLabel_->setTextFormat(Qt::RichText);
    hintLabel_->setWordWrap(true);
    hintLabel_->setTextInteractionFlags(Qt::NoTextInteraction);
    hintLabel_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    hintLabel_->setContentsMargins(8, 6, 8, 6);
    QFont hintFont = hintLabel_->font();
    hintFont.setPixelSize(12);
    hintLabel_->setFont(hintFont);
    hintLabel_->setFixedWidth(PopupWidth);
    hintLabel_->hide();
    layout->addWidget(hintLabel_);

    list_ = new QListWidget(this);
    list_->setObjectName(QStringLiteral("expressionCompletionList"));
    list_->setFrameShape(QFrame::NoFrame);
    list_->setFocusPolicy(Qt::NoFocus);
    list_->viewport()->setFocusPolicy(Qt::NoFocus);
    list_->setMouseTracking(true);
    list_->viewport()->setAttribute(Qt::WA_Hover, true);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    list_->setUniformItemSizes(true);
    list_->setItemDelegate(new CompletionDelegate(list_));
    list_->hide();
    layout->addWidget(list_);

    connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const int index = list_->row(item);
        if (index >= 0 && index < items_.size() && onActivated) onActivated(items_.at(index));
    });
}

QString ExpressionCompletionPopup::hintHtml(const ExpressionParameterHint& hint) const
{
    QString html = QStringLiteral("<span style=\"color:#506962;\">%1(").arg(escapeHtml(hint.functionName));
    for (int index = 0; index < hint.parameters.size(); ++index) {
        if (index > 0) html += QStringLiteral(", ");
        const QString parameter = escapeHtml(hint.parameters.at(index));
        if (index == hint.activeIndex) {
            html += QStringLiteral("<b style=\"color:#1d5b4d;\">%1</b>").arg(parameter);
        } else {
            html += parameter;
        }
    }
    html += QStringLiteral(")</span>");
    if (!hint.description.isEmpty()) {
        html += QStringLiteral("<br><span style=\"color:#6e7d74;\">%1</span>")
            .arg(escapeHtml(hint.description));
    }
    return html;
}

void ExpressionCompletionPopup::setContent(const QList<ExpressionCompletionItem>& items,
    const ExpressionParameterHint& hint)
{
    items_ = items;
    list_->clear();
    for (int index = 0; index < items_.size(); ++index) {
        const auto& item = items_.at(index);
        auto* row = new QListWidgetItem(item.label, list_);
        row->setData(DetailRole, item.detail);
        row->setData(ColorRole, item.color);
        row->setData(CustomColorRole, item.customColor);
        row->setData(InsertTextRole, item.insertText);
        row->setData(CursorOffsetRole, item.cursorOffset);
        row->setData(IsColorRole, item.isColor);
        row->setSizeHint(QSize(PopupWidth - 4, RowHeight));
    }
    const bool hasHint = hint.isValid();
    int hintHeight = 0;
    hintLabel_->setVisible(hasHint);
    if (hasHint) {
        const QString html = hintHtml(hint);
        hintLabel_->setText(html);
        hintLabel_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        hintLabel_->setFixedWidth(PopupWidth);
        QTextDocument document;
        document.setDocumentMargin(0);
        document.setDefaultFont(hintLabel_->font());
        document.setTextWidth(PopupWidth - 16);
        document.setHtml(html);
        hintHeight = qMax(28, int(std::ceil(document.size().height())) + 12 + 4);
        hintLabel_->setFixedHeight(hintHeight);
    } else {
        hintLabel_->clear();
        hintLabel_->setFixedHeight(0);
    }
    const int visibleRows = qMin(items_.size(), VisibleRows);
    int listHeight = 0;
    if (visibleRows > 0) {
        listHeight = visibleRows * RowHeight + 6;
        list_->setFixedHeight(listHeight);
        list_->setVisible(true);
        list_->setCurrentRow(0);
    } else {
        list_->setFixedHeight(0);
        list_->setVisible(false);
    }
    setFixedSize(PopupWidth, hintHeight + listHeight);
}

void ExpressionCompletionPopup::clearContent()
{
    items_.clear();
    list_->clear();
    list_->hide();
    hintLabel_->clear();
    hintLabel_->hide();
    hide();
}

bool ExpressionCompletionPopup::hasItems() const
{
    return !items_.isEmpty();
}

int ExpressionCompletionPopup::count() const
{
    return int(items_.size());
}

int ExpressionCompletionPopup::currentIndex() const
{
    if (items_.isEmpty()) return -1;
    const int row = list_->currentRow();
    return row >= 0 ? row : 0;
}

void ExpressionCompletionPopup::setCurrentIndex(int index)
{
    if (items_.isEmpty()) return;
    const int bounded = qBound(0, index, int(items_.size()) - 1);
    list_->setCurrentRow(bounded);
    if (auto* item = list_->item(bounded)) list_->scrollToItem(item);
}

void ExpressionCompletionPopup::moveSelection(int delta)
{
    if (items_.isEmpty()) return;
    const int countValue = int(items_.size());
    int index = currentIndex();
    index = ((index + delta) % countValue + countValue) % countValue;
    setCurrentIndex(index);
}

ExpressionCompletionItem ExpressionCompletionPopup::currentItem() const
{
    return itemAt(currentIndex());
}

ExpressionCompletionItem ExpressionCompletionPopup::itemAt(int index) const
{
    return items_.value(index);
}

void ExpressionCompletionPopup::activateItem(int index)
{
    if (index < 0 || index >= items_.size()) return;
    if (onActivated) onActivated(items_.at(index));
}
