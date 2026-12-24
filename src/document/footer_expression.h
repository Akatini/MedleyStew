#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <memory>

namespace FooterExpression {

enum class ValueType {
    Int,
    Bool,
    String,
    Layout,
};

struct Value {
    ValueType type = ValueType::Int;
    qlonglong integer = 0;
    bool boolean = false;
    QString string;
    QString left;
    QString middle;
    QString right;

    static Value fromInt(qlonglong value);
    static Value fromBool(bool value);
    static Value fromString(QString value);
    static Value fromLayout(QString left, QString middle, QString right);
    QString text() const;
    bool truthy() const;
};

struct BorderLine {
    bool enabled = false;
    double width = 0.5;
    QString color = QStringLiteral("#000000");

    bool operator==(const BorderLine&) const = default;
};

struct LineStyle {
    BorderLine top;
    BorderLine bottom;

    bool isEmpty() const { return !top.enabled && !bottom.enabled; }
    bool operator==(const LineStyle&) const = default;
};

struct Context {
    qlonglong page = 1;
    qlonglong pages = 1;
    qlonglong index = 0;
    qlonglong section = 1;
    qlonglong sections = 1;
    qlonglong sectionPageIndex = 0;
    qlonglong sectionPages = 1;
    QString pageText;
};

struct Piece {
    QString literal;
    std::shared_ptr<struct Node> expression;
    QString formatSpec;
};

struct Node {
    enum class Kind {
        Integer,
        Boolean,
        String,
        FString,
        Variable,
        Unary,
        Binary,
        Conditional,
        Call,
        Style,
    };

    Kind kind = Kind::Integer;
    qlonglong integer = 0;
    bool boolean = false;
    QString text;
    QList<Piece> pieces;
    double borderWidth = 0.5;
    QString borderColor = QStringLiteral("#000000");
    std::shared_ptr<Node> a;
    std::shared_ptr<Node> b;
    std::shared_ptr<Node> c;
};

struct CompileResult {
    bool ok = false;
    std::shared_ptr<const Node> node;
    LineStyle style;
    QString error;
    int position = 0;
};

struct EvalResult {
    bool ok = false;
    Value value;
    QString error;
    int position = 0;
};

CompileResult compile(const QString& source);
EvalResult evaluate(const Node& node, const Context& context);
EvalResult evaluate(const QString& source, const Context& context);
QStringList variableNames();

}
