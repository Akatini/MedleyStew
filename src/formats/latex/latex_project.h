#pragma once

#include "document/project_files.h"

#include <QStringList>

#include <optional>

class LatexProject final
{
public:
    static std::optional<ProjectFiles> read(const QString& path, QString& error);
    static QStringList entryPoints(const ProjectFiles& files);
    static bool write(const QString& path, const ProjectFiles& files, bool asZip, QString& error);
};
