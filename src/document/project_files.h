#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>

#include <optional>

using ProjectFiles = QMap<QString, QByteArray>;

namespace ProjectStorage {

constexpr qsizetype MaxFiles = 516;
constexpr qsizetype MaxFileSize = 32 * 1024 * 1024;
constexpr qsizetype MaxTotalSize = 193 * 1024 * 1024;
constexpr qsizetype MaxZipSize = 198 * 1024 * 1024;
constexpr qsizetype MaxPathLength = 248;

bool isRelativePath(QStringView path);
bool validate(const ProjectFiles& files);
std::optional<ProjectFiles> readZip(const QByteArray& bytes, QString& error);
bool writeZip(const QString& path, const ProjectFiles& files, QString& error);
bool writeFiles(const QString& folder, const ProjectFiles& files, QString& error);

}
