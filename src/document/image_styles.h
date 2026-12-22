#pragma once

#include <QJsonObject>
#include <QMap>
#include <QTextCursor>

class QTextImageFormat;

struct ImageStyle {
    enum Layout { Inline, Paragraph, Wrap };
    QString name;
    Layout layout = Inline;
    int width = 21;
    Qt::Alignment alignment = Qt::AlignHCenter;
    int spacing = 0;
    bool operator==(const ImageStyle&) const = default;
};

class ImageStyles final
{
public:
    enum Override : int { Width = 1, Alignment = 2, Spacing = 4 };
    using Library = QMap<int, ImageStyle>;

    static Library library(const QTextDocument& document);
    static ImageStyle current(const QTextCursor& image);
    static int styleId(const QTextCursor& image);
    static bool canApply(const QTextCursor& image, const ImageStyle& style);
    static int save(QTextDocument& document, int id, const ImageStyle& style);
    static QTextCursor apply(QTextCursor image, int id);
    static void clear(QTextCursor image);
    static void carryBinding(const QTextImageFormat& original, QTextImageFormat& updated, int overrides = 0);
    static void clearLayoutTransition(QTextImageFormat& image);

    static QJsonObject snapshot(const QTextDocument& document);
    static void restore(QTextDocument& document, const QJsonObject& data);
};
