#pragma once

#include "project_files.h"

#include <QList>

#include <optional>

using MedleyResources = ProjectFiles;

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
    static bool canStoreResources(const MedleyResources& resources, const QString& entry = QStringLiteral("main.tex"));
    static std::optional<MedleyFile> fromProject(ProjectFiles files, const QString& entry, QString& error);
    static std::optional<MedleyFile> open(const QByteArray& contents, QString& error);

    bool save(const QString& path, QString& error) const;
    std::optional<ProjectFiles> projectFiles(QString& error) const;

    QString source;
    MedleyResources resources;
    QString entry = QStringLiteral("main.tex");
    std::optional<MedleyWordOrigin> wordOrigin;
};
