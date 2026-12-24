#pragma once

#include <QList>
#include <QString>
#include <Qt>

class QTextDocument;

namespace FooterWord {

struct Item {
    enum class Kind {
        Text,
        Field,
    };

    Kind kind = Kind::Text;
    QString text; // Text content, or cached field result for Field.
    QList<Item> instruction; // Field instruction items (text and nested fields).

    static Item textItem(QString value);
    static Item field(QList<Item> instruction, QString cached);

    bool operator==(const Item& other) const;
};

using Items = QList<Item>;

struct VariantPlan {
    Items content;

    bool isEmpty() const;
    bool operator==(const VariantPlan& other) const;
};

struct SectionPlan {
    VariantPlan defaultPlan;
    VariantPlan firstPlan;
    VariantPlan evenPlan;
    bool useFirst = false;
};

struct Plan {
    QList<SectionPlan> sections;
    bool hasFooter = false;
    bool usesEvenPages = false;
    Qt::Alignment alignment = Qt::AlignHCenter;
    QString error;

    bool ok() const { return error.isEmpty(); }
};

Plan compile(const QTextDocument& document);

}
