#pragma once

#include "document/project_files.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <memory>

class QTextDocument;
class QTextCursor;

class WordNote final
{
public:
    ~WordNote();
    static std::unique_ptr<WordNote> open(const QByteArray& bytes, QTextDocument& document, QString& error);
    bool hasUnmappedContent() const;
    bool isGalleryStyle(int id) const;
    const QByteArray& originalBytes() const;
    const ProjectFiles& imageResources() const;
    QList<int> paragraphLinks(const QTextDocument& document) const;
    void restoreParagraphLinks(QTextDocument& document, const QList<int>& links) const;
    bool canPreservePageSetup(const QTextDocument& document) const;
    static void clearParagraphLink(QTextCursor cursor);
    bool applyLatex(QTextDocument& document, const QString& source, const ProjectFiles& resources = {}) const;
    QByteArray save(const QTextDocument& document, QString& error, const ProjectFiles& resources = {}) const;
    static QByteArray exportWithTemplate(const QTextDocument& document, QString& error, const ProjectFiles& resources = {});

private:
    struct Package;
    explicit WordNote(std::unique_ptr<Package> package);
    std::unique_ptr<Package> package_;
};
