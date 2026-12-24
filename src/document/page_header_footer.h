#pragma once

#include <QByteArray>
#include <QList>
#include <QRectF>
#include <QString>
#include <QTextFormat>

#include <optional>

class QPainter;
class QTextBlock;
class QTextDocument;

namespace PageHeaderFooter {

constexpr int SectionBreakProperty = QTextFormat::UserProperty + 46;
constexpr int SectionSettingsProperty = QTextFormat::UserProperty + 47;

enum class NumberFormat {
    Arabic,
    LowerRoman,
    UpperRoman,
};

enum class Variant {
    Default,
    First,
    Even,
};

enum class RunType {
    Text,
    PageNumber,
    TotalPages,
};

struct Run {
    RunType type = RunType::Text;
    QString text;

    bool operator==(const Run&) const = default;
};

struct Content {
    Qt::Alignment alignment = Qt::AlignHCenter;
    QList<Run> runs;

    bool isEmpty() const;
    QString plainText(int pageNumber, int totalPages, NumberFormat format) const;
    QString templateText() const;

    bool operator==(const Content&) const = default;
};

struct Slot {
    bool linkedToPrevious = false;
    bool linkedToDefault = false;
    Content content;

    bool operator==(const Slot&) const = default;
};

struct PageNumbering {
    bool enabled = true;
    int start = 0; // 0 means continue from the previous section (or 1 for the first section).
    NumberFormat format = NumberFormat::Arabic;

    bool operator==(const PageNumbering&) const = default;
};

struct Section {
    bool differentFirstPage = false;
    bool differentOddEven = false;
    PageNumbering numbering;
    Slot footer;
    Slot footerFirst;
    Slot footerEven;

    bool operator==(const Section&) const = default;
};

struct PageInfo {
    int sectionIndex = 0;
    int sectionFirstPage = 0;
    int pageNumber = 1;
    NumberFormat format = NumberFormat::Arabic;
    bool numberingEnabled = true;
};

Section defaultSection();
Section blankSection();
Section newSectionAfter(const Section& previous);

int sectionCount(const QTextDocument& document);
int sectionIndexAt(const QTextDocument& document, int position);
Section section(const QTextDocument& document, int index);
QList<Section> sections(const QTextDocument& document);
void setSection(QTextDocument& document, int index, const Section& section);
void setInitialSection(QTextDocument& document, const Section& section);
bool isSectionBreak(const QTextBlock& block);
bool isBlankSectionSetup(const Section& section);
bool hasSectionsOrPageSetup(const QTextDocument& document);

Content effectiveFooterContent(const QTextDocument& document, int sectionIndex, Variant variant);
QList<PageInfo> pageInfos(const QTextDocument& document);
Content pageFooter(const QTextDocument& document, int pageIndex);
void paintFooter(QPainter& painter, const QTextDocument& document, int pageIndex,
    const QRectF& paperRect, qreal margin, qreal pixelsPerPoint);

QString formatPageNumber(int number, NumberFormat format);
QString footerLatex(const QTextDocument& document);
QString sectionLatexCommand(int sectionIndex);
bool needsLastPageLabel(const QTextDocument& document);
QString lastPageLabelLatex();

QByteArray encodeSection(const Section& section);
std::optional<Section> decodeSection(const QByteArray& data);
QString encodeSectionBase64(const Section& section);
std::optional<Section> decodeSectionBase64(QStringView text);

}
