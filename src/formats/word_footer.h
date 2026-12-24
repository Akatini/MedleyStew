#pragma once

#include "document/page_header_footer.h"

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>

#include <functional>
#include <optional>

namespace WordFooter {

enum class FragmentKind {
    Text,
    Page,
    TotalPages,
    SectionPages,
    Section,
    Unknown,
};

struct Fragment {
    FragmentKind kind = FragmentKind::Text;
    QString text;
    QString formatSpec;
    bool supported = true;
    QString reason;

    bool operator==(const Fragment&) const = default;
};

struct Paragraph {
    Qt::Alignment alignment = Qt::AlignLeft;
    QList<Fragment> fragments;
    QList<Qt::Alignment> tabStops;
    FooterExpression::LineStyle borders;

    bool operator==(const Paragraph&) const = default;
};

struct Content {
    QList<Paragraph> paragraphs;
    bool supported = true;
    QString reason;

    bool isEmpty() const;
    QString canonical() const;
};

struct SectionRefs {
    QString defaultRel;
    QString firstRel;
    QString evenRel;
    bool titlePage = false;
    PageHeaderFooter::NumberFormat format = PageHeaderFooter::NumberFormat::Arabic;
    int start = 0;
    bool supported = true;
    QString reason;
};

struct Parsed {
    bool evenAndOdd = false;
    QList<SectionRefs> sections;
    QMap<QString, Content> partById;

    Content effectiveContent(int sectionIndex, int variant) const; // 0 default, 1 first, 2 even
    QString canonical() const;
    QString fingerprint() const;
};

struct Metadata {
    QString expression;
    QString fingerprint;
};

std::optional<Parsed> parse(PageHeaderFooter::Slot slot,
    const QByteArray& documentXml, const QByteArray& settingsXml,
    const QByteArray& relationships, const std::function<QByteArray(const QString&)>& readPart,
    QString& error);
std::optional<QString> expression(const Parsed& parsed, QString* reason = nullptr);
std::optional<Metadata> readMetadata(PageHeaderFooter::Slot slot, const QByteArray& settingsXml);
std::optional<QByteArray> writeMetadata(PageHeaderFooter::Slot slot, const QByteArray& settingsXml,
    const Metadata& metadata);

}
