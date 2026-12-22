#pragma once

#include "formats/project_storage.h"

#include <QList>
#include <QJsonObject>

#include <optional>

struct MedleyWordOrigin {
    QByteArray document;
    QList<int> paragraphLinks;
};

class MedleyFile final
{
public:
    static constexpr qsizetype MaxResourceSize = ProjectStorage::MaxFileSize;
    static constexpr qsizetype MaxArchiveSize = ProjectStorage::MaxZipSize;
    static bool isResourcePath(QStringView path);
    static bool canStoreResources(const ProjectFiles& resources, const QString& entry = QStringLiteral("main.tex"));
    static std::optional<MedleyFile> fromProject(ProjectFiles files, const QString& entry, QString& error);
    static std::optional<MedleyFile> open(const QByteArray& contents, QString& error);

    bool save(const QString& path, QString& error) const;
    std::optional<ProjectFiles> projectFiles(QString& error) const;

    QString source;
    ProjectFiles resources;
    QString entry = QStringLiteral("main.tex");
    std::optional<MedleyWordOrigin> wordOrigin;
    QJsonObject imageStyles;
};
