#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>

#include <optional>

using MedleyResources = QMap<QString, QByteArray>;

class MedleyFile final
{
public:
    static constexpr qsizetype MaxResourceSize = 32 * 1024 * 1024;
    static constexpr qsizetype MaxArchiveSize = 145 * 1024 * 1024;
    static bool isResourcePath(QStringView path);
    static bool canStoreResources(const MedleyResources& resources);
    static std::optional<MedleyFile> open(const QByteArray& contents, QString& error);

    bool save(const QString& path, QString& error) const;

    QString source;
    MedleyResources resources;
};
