#pragma once

#include <QImage>
#include <QTextCursor>

#include <optional>

class QTextImageFormat;

struct DocumentImage {
    QString path;
    int width = 60;
    Qt::Alignment alignment = Qt::AlignHCenter;
    bool operator==(const DocumentImage&) const = default;

    static QImage decode(const QByteArray& bytes, QByteArray* extension = nullptr);
    static std::optional<DocumentImage> fromFormat(const QTextCharFormat& format);
    static std::optional<DocumentImage> standalone(const QTextBlock& block);

    void insert(QTextCursor& cursor, const QImage& image) const;
    void alignBlock(QTextCursor cursor) const;
    QString latex(bool standalone) const;
    static std::optional<DocumentImage> readLatex(QStringView& input, bool standalone);
    static const QString& latexDefinitions();
};
