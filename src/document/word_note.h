#pragma once

#include <QByteArray>
#include <QString>

#include <memory>

class QTextDocument;

class WordNote final
{
public:
    ~WordNote();
    static std::unique_ptr<WordNote> open(const QByteArray& bytes, QTextDocument& document, QString& error);
    bool hasUnmappedContent() const;
    QByteArray save(const QTextDocument& document, QString& error) const;
    static QByteArray exportWithTemplate(const QTextDocument& document, QString& error);

private:
    struct Package;
    explicit WordNote(std::unique_ptr<Package> package);
    std::unique_ptr<Package> package_;
};
