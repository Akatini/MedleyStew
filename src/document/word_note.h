#pragma once

#include "note_styles.h"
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
    bool containsStyle(NoteStyles::Style style) const;
    QString styleForApplication(NoteStyles::Style style) const;
    bool applyLatex(QTextDocument& document, const QString& source) const;
    QByteArray save(const QTextDocument& document, QString& error) const;
    static QByteArray exportWithTemplate(const QTextDocument& document, QString& error);

private:
    struct Package;
    explicit WordNote(std::unique_ptr<Package> package);
    std::unique_ptr<Package> package_;
};
