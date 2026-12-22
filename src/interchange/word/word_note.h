#pragma once

#include "document/note_styles.h"
#include "document/medley_file.h"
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
    bool isGalleryStyle(int id) const;
    const QByteArray& originalBytes() const;
    QList<int> paragraphLinks(const QTextDocument& document) const;
    void restoreParagraphLinks(QTextDocument& document, const QList<int>& links) const;
    bool applyLatex(QTextDocument& document, const QString& source, const MedleyResources& resources = {}) const;
    QByteArray save(const QTextDocument& document, QString& error) const;
    static QByteArray exportWithTemplate(const QTextDocument& document, QString& error);

private:
    struct Package;
    explicit WordNote(std::unique_ptr<Package> package);
    std::unique_ptr<Package> package_;
};
