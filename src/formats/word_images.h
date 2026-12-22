#pragma once

#include "document/document_image.h"
#include "document/project_files.h"

#include <functional>

class QXmlStreamReader;
class QXmlStreamWriter;

class WordImageReader final
{
public:
    using ReadPart = std::function<QByteArray(const QString&)>;

    WordImageReader(const QByteArray& relationships, ReadPart readPart);
    std::optional<DocumentImage> readDrawing(QXmlStreamReader& xml);
    const ProjectFiles& resources() const;
    const QMap<QString, QImage>& previews() const;

private:
    QMap<QString, QString> targets_;
    ReadPart readPart_;
    ProjectFiles resources_;
    QMap<QString, QImage> previews_;
    qsizetype totalSize_ = 0;
};

class WordImageWriter final
{
public:
    WordImageWriter(const ProjectFiles& resources, QByteArray relationships, QByteArray contentTypes, int drawingId = 0);
    bool write(QXmlStreamWriter& xml, const DocumentImage& image);
    void addParts(ProjectFiles& parts) const;

private:
    const ProjectFiles& resources_;
    QByteArray relationships_;
    QByteArray contentTypes_;
    QMap<QString, QString> relationshipIds_;
    ProjectFiles media_;
    int drawingId_;
};
