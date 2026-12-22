#pragma once

#include "document_image.h"

#include <QJsonObject>
#include <QMap>
#include <QTextCursor>

class QTextImageFormat;

struct ImageStyle {
    enum Layout { Inline, Paragraph, Wrap };
    QString name;
    Layout layout = Inline;
    Qt::Alignment alignment;
    int spacing = 0;
    bool operator==(const ImageStyle&) const = default;
};

class ImageStyles final
{
public:
    enum Override : int { Alignment = 2, Spacing = 4 };
    static constexpr int InlinePreset = 1;
    static constexpr int ParagraphPreset = 2;
    using Library = QMap<int, ImageStyle>;

    static Library library(const QTextDocument& document);
    static ImageStyle current(const QTextCursor& image);
    static int styleId(const QTextCursor& image);
    static bool canApply(const QTextCursor& image, const ImageStyle& style);
    static int save(QTextDocument& document, int id, const ImageStyle& style);
    static QTextCursor apply(QTextCursor image, int id);
    static QTextCursor applyLayout(QTextCursor image, const ImageStyle& style);
    static QTextCursor insert(QTextCursor cursor, DocumentImage image, const QImage& preview,
        const ImageStyle& layout, int styleId);
    static QList<int> order(const QTextDocument& document);
    static void setOrder(QTextDocument& document, const QList<int>& ids);
    static int importStyle(QTextDocument& document, ImageStyle style);
    static QByteArray encodeStyle(const ImageStyle& style);
    static std::optional<ImageStyle> decodeStyle(const QByteArray& data);
    static void clear(QTextCursor image);
    static void carryBinding(const QTextImageFormat& original, QTextImageFormat& updated);
    static void clearLayoutTransition(QTextImageFormat& image);
    static void clearLayoutTransition(QTextCursor paragraph);

    static QJsonObject snapshot(const QTextDocument& document);
    static void restore(QTextDocument& document, const QJsonObject& data);
};
