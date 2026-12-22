#include "latex_project.h"

#include "formats/project_storage.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <algorithm>

namespace {

QString message(const char* text)
{
    return QCoreApplication::translate("LatexProject", text);
}

std::optional<ProjectFiles> readFolder(const QString& path, QString& error)
{
    const QDir root(path);
    QFileInfoList pending{QFileInfo(root.absolutePath())};
    ProjectFiles files;
    qsizetype total = 0;
    qsizetype visited = 0;
    while (!pending.isEmpty()) {
        const auto info = pending.takeLast();
        const auto relative = root.relativeFilePath(info.absoluteFilePath());
        if (++visited > 4096 || (relative != QStringLiteral(".") && !ProjectStorage::isRelativePath(relative))
            || info.isSymLink() || info.isJunction() || !info.isReadable()) {
            error = message("项目中含有无法读取的目录、链接或不兼容的路径。");
            return {};
        }
        if (info.isDir()) {
            pending.append(QDir(info.absoluteFilePath()).entryInfoList(
                QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot));
            continue;
        }
        if (!info.isFile() || files.size() == ProjectStorage::MaxFiles || info.size() > ProjectStorage::MaxFileSize
            || info.size() > ProjectStorage::MaxTotalSize - total) {
            error = message("项目中含有无法读取的文件，或文件数量及大小超过限制。");
            return {};
        }
        QFile input(info.absoluteFilePath());
        if (!input.open(QIODevice::ReadOnly)) {
            error = input.errorString();
            return {};
        }
        const auto limit = qMin(ProjectStorage::MaxFileSize, ProjectStorage::MaxTotalSize - total);
        auto bytes = input.read(limit + 1);
        if (input.error() != QFileDevice::NoError || bytes.size() > limit) {
            error = message("读取项目文件失败，或文件大小超过限制。");
            return {};
        }
        total += bytes.size();
        files.insert(relative, std::move(bytes));
    }
    if (!ProjectStorage::validate(files)) {
        error = message("项目中含有不兼容的路径。");
        return {};
    }
    error.clear();
    return files;
}

}

std::optional<ProjectFiles> LatexProject::read(const QString& path, QString& error)
{
    if (QFileInfo(path).isDir()) {
        return readFolder(path, error);
    }
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly)) {
        error = input.errorString();
        return {};
    }
    const auto bytes = input.read(ProjectStorage::MaxZipSize + 1);
    if (input.error() != QFileDevice::NoError) {
        error = input.errorString();
        return {};
    }
    return ProjectStorage::readZip(bytes, error);
}

QStringList LatexProject::entryPoints(const ProjectFiles& files)
{
    QStringList entries;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        if (it.key().endsWith(u".tex", Qt::CaseInsensitive)) {
            entries.append(it.key());
        }
    }
    const auto preference = [&](const QString& name) {
        if (name.compare(u"main.tex", Qt::CaseInsensitive) == 0) {
            return 0;
        }
        return files.value(name).contains("\\documentclass") ? 1 : 2;
    };
    std::stable_sort(entries.begin(), entries.end(), [&](const QString& left, const QString& right) {
        return preference(left) < preference(right);
    });
    return entries;
}

bool LatexProject::write(const QString& path, const ProjectFiles& files, bool asZip, QString& error)
{
    if (asZip) {
        return ProjectStorage::writeZip(path, files, error);
    }
    const QFileInfo destination(path);
    if (destination.exists() || destination.isSymLink()) {
        error = message("请选择一个新的文件夹名称。");
        return false;
    }
    QTemporaryDir staging(destination.dir().filePath(QStringLiteral(".medley-project-XXXXXX")));
    if (!staging.isValid()) {
        error = staging.errorString();
        return false;
    }
    if (!ProjectStorage::writeFiles(staging.path(), files, error)) {
        return false;
    }
    if (!QDir().rename(staging.path(), destination.absoluteFilePath())) {
        error = message("无法创建目标文件夹，请检查名称和写入权限。");
        return false;
    }
    staging.setAutoRemove(false);
    error.clear();
    return true;
}
