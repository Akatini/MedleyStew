#pragma once

#include <QImage>
#include <QTextCursor>

#include <optional>

class QPainter;
class QTextImageFormat;

struct DocumentImage {
    static constexpr int LegacyLayout = QTextFormat::UserProperty + 23;
    static constexpr int EmuPerPoint = 12700;
    static constexpr int EmuPerPixel = 9525;
    QString path;
    int width = 60;
    Qt::Alignment alignment = Qt::AlignHCenter;
    QSize extent;
    int spacing = 0;
    bool wrapped = false;
    bool independent = false;
    Qt::Alignment inlineAlignment;
    bool operator==(const DocumentImage&) const = default;

    static QImage decode(const QByteArray& bytes, QByteArray* extension = nullptr, bool thumbnail = true);
    static std::optional<DocumentImage> fromFormat(const QTextCharFormat& format);
    static std::optional<DocumentImage> standalone(const QTextBlock& block);
    static QTextCursor selectAt(QTextDocument* document, int position);
    static QTextCursor currentSelection(QTextCursor cursor);
    static QTextImageFormat selectedFormat(const QTextCursor& cursor);
    static void insertFormat(QTextCursor& cursor, QTextImageFormat format);
    static void replace(QTextCursor& selection, QTextImageFormat format);
    static QSizeF displayLimit(const QTextBlockFormat& paragraph);
    static QSize initialExtent(const QImage& image, const QTextBlockFormat& paragraph, bool inlinePicture);
    static Qt::Alignment paragraphAlignment(const QTextBlock& block);
    static qreal previewInset(const QTextImageFormat& format);
    static void drawPreview(QPainter& painter, const QRectF& rect, const QTextImageFormat& format, const QImage& image);

    QTextImageFormat format(const QImage& image, const QTextBlockFormat& paragraph, QTextDocument* document) const;
    QImage preview(const QTextDocument& document) const;
    void insert(QTextCursor& cursor, const QImage& image) const;
    void alignBlock(QTextCursor cursor) const;
    QSize wordExtent(const QImage& image) const;
    QString latex(bool standalone) const;
    static std::optional<DocumentImage> readLatex(QStringView& input, bool standalone);
    static std::optional<DocumentImage> readWrappedLatex(QStringView input);
    static const QString& latexDefinitions();
    static const QString& sizedLatexDefinitions();
    static const QString& spacingLatexDefinitions();
    static const QString& wrapLatexDefinitions();
    static const QString& alignmentLatexDefinitions();
    static const QString& inlineAlignmentLatexDefinitions();
};
