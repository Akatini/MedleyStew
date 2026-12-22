#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>

#include <optional>

using ProjectFiles = QMap<QString, QByteArray>;

namespace ProjectStorage {

constexpr qsizetype MaxFiles = 514;
constexpr qsizetype MaxFileSize = 32 * 1024 * 1024;
constexpr qsizetype MaxTotalSize = 145 * 1024 * 1024;
constexpr qsizetype MaxZipSize = 150 * 1024 * 1024;
constexpr qsizetype MaxPathLength = 248;

bool isRelativePath(QStringView path);
bool validate(const ProjectFiles& files);
std::optional<ProjectFiles> readZip(const QByteArray& bytes, QString& error);
bool writeZip(const QString& path, const ProjectFiles& files, QString& error);
bool writeFiles(const QString& folder, const ProjectFiles& files, QString& error);

}
