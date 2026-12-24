#pragma once

#include "footer_expression.h"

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

enum class Slot {
    Header,
    Footer,
};

enum class NumberFormat {
    Arabic,
    LowerRoman,
    UpperRoman,
};

struct FooterScript {
    QString expression;

    bool isEmpty() const;
    bool operator==(const FooterScript&) const = default;
};

struct PageNumbering {
    int start = 0; // 0 means continue from the previous section (or 1 for the first section).
    NumberFormat format = NumberFormat::Arabic;

    bool operator==(const PageNumbering&) const = default;
};

struct Section {
    PageNumbering numbering;
    FooterScript header;
    FooterScript footer;
    bool operator==(const Section&) const = default;
};

struct PageInfo {
    int sectionIndex = 0;
    int sectionFirstPage = 0;
    int pageNumber = 1;
    QString pageText;
    NumberFormat format = NumberFormat::Arabic;
    int index = 0;
    int pages = 1;
    int sectionPageIndex = 0;
    int sectionPages = 1;
    int sections = 1;
};

struct FooterText {
    QString left;
    QString middle;
    QString right;
    QString error;
    FooterExpression::LineStyle style;

    bool isEmpty() const;
};

struct WordCompatibility {
    bool dynamic = true;
    QString reason;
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
FooterScript headerScript(const QTextDocument& document);
void setHeaderScript(QTextDocument& document, const FooterScript& script);
FooterScript footerScript(const QTextDocument& document);
void setFooterScript(QTextDocument& document, const FooterScript& script);
bool isSectionBreak(const QTextBlock& block);
bool isBlankSectionSetup(const Section& section);
bool hasSectionsOrPageSetup(const QTextDocument& document);

QString validateFooterScript(const FooterScript& script, int* zone = nullptr);
QString validateScript(const FooterScript& script);
QList<PageInfo> pageInfos(const QTextDocument& document);
FooterText headerText(const QTextDocument& document, int pageIndex);
FooterText footerText(const QTextDocument& document, int pageIndex);
void paintHeader(QPainter& painter, const QTextDocument& document, int pageIndex,
    const QRectF& paperRect, qreal margin, qreal pixelsPerPoint);
void paintFooter(QPainter& painter, const QTextDocument& document, int pageIndex,
    const QRectF& paperRect, qreal margin, qreal pixelsPerPoint);
WordCompatibility wordCompatibility(const QTextDocument& document);

QString formatPageNumber(int number, NumberFormat format);
QString pageHeaderFooterLatex(const QTextDocument& document);
QString sectionLatexCommand(int sectionIndex);
QString sectionLatexSuffix(int sectionIndex);
bool needsLastPageLabel(const QTextDocument& document);
QString lastPageLabelLatex();

QByteArray encodeSection(const Section& section);
std::optional<Section> decodeSection(const QByteArray& data);
QString encodeSectionBase64(const Section& section);
std::optional<Section> decodeSectionBase64(QStringView text);

}
