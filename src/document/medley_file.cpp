#include "medley_file.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringDecoder>

#include <zip.h>

#include <memory>

namespace {

constexpr qsizetype MaxResources = 512;
constexpr qsizetype MaxSource = 16 * 1024 * 1024;
constexpr qsizetype MaxTotal = 128 * 1024 * 1024;
constexpr char Manifest[] = "manifest.json";
constexpr char MainTex[] = "main.tex";

QString message(const char* text)
{
    return QCoreApplication::translate("MedleyFile", text);
}

using Source = std::unique_ptr<zip_source_t, decltype(&zip_source_free)>;
using Archive = std::unique_ptr<zip_t, decltype(&zip_discard)>;

std::optional<QByteArray> readEntry(zip_t* archive, zip_uint64_t index, zip_uint64_t size)
{
    const std::unique_ptr<zip_file_t, decltype(&zip_fclose)> file(zip_fopen_index(archive, index, 0), zip_fclose);
    if (!file) {
        return {};
    }
    QByteArray contents(qsizetype(size), Qt::Uninitialized);
    qsizetype offset = 0;
    while (offset < contents.size()) {
        const auto count = zip_fread(file.get(), contents.data() + offset, contents.size() - offset);
        if (count <= 0) {
            return {};
        }
        offset += count;
    }
    char extra;
    if (zip_fread(file.get(), &extra, 1) != 0) {
        return {};
    }
    return contents;
}

bool addEntry(zip_t* archive, const QByteArray& path, const QByteArray& contents, bool compress)
{
    Source input(zip_source_buffer(archive, contents.constData(), contents.size(), 0), zip_source_free);
    const auto index = input ? zip_file_add(archive, path.constData(), input.get(), ZIP_FL_ENC_UTF_8) : -1;
    if (index < 0) {
        return false;
    }
    input.release();
    return zip_set_file_compression(archive, index, compress ? ZIP_CM_DEFLATE : ZIP_CM_STORE, 0) == 0;
}

}

bool MedleyFile::isResourcePath(QStringView path)
{
    static const QRegularExpression valid(QStringLiteral(
        R"(\A(images|assets)/(?:[A-Za-z0-9_-]+(?:\.[A-Za-z0-9_-]+)*/)*[A-Za-z0-9_-]+(?:\.[A-Za-z0-9_-]+)*\z)"));
    static const QRegularExpression device(QStringLiteral(R"((?:^|/)(?:CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(?:[./]|$))"),
        QRegularExpression::CaseInsensitiveOption);
    if (path.size() > 200) {
        return false;
    }
    const auto name = path.toString();
    return valid.match(name).hasMatch() && !device.match(name).hasMatch();
}

bool MedleyFile::canStoreResources(const MedleyResources& resources)
{
    if (resources.size() > MaxResources) {
        return false;
    }
    qsizetype total = 0;
    QSet<QString> names;
    for (auto it = resources.cbegin(); it != resources.cend(); ++it) {
        const auto name = it.key().toLower();
        if (!isResourcePath(it.key()) || it.value().size() > MaxResourceSize || names.contains(name)) {
            return false;
        }
        names.insert(name);
        total += it.value().size();
        if (total > MaxTotal) {
            return false;
        }
    }
    for (const auto& name : names) {
        for (auto slash = name.indexOf(u'/'); slash >= 0; slash = name.indexOf(u'/', slash + 1)) {
            if (names.contains(name.first(slash))) {
                return false;
            }
        }
    }
    return true;
}

std::optional<MedleyFile> MedleyFile::open(const QByteArray& contents, QString& error)
{
    error = message("无法读取 .medley 文件，文件结构可能已损坏。");
    if (contents.isEmpty() || contents.size() > MaxArchiveSize) {
        return {};
    }
    Source input(zip_source_buffer_create(contents.constData(), contents.size(), 0, nullptr), zip_source_free);
    Archive archive(input ? zip_open_from_source(input.get(), ZIP_RDONLY | ZIP_CHECKCONS, nullptr) : nullptr, zip_discard);
    if (!archive) {
        return {};
    }
    input.release();
    const auto count = zip_get_num_entries(archive.get(), 0);
    if (count < 2 || count > MaxResources + 2) {
        return {};
    }

    const auto manifestIndex = zip_name_locate(archive.get(), Manifest, 0);
    zip_stat_t manifestStat{};
    if (manifestIndex < 0 || zip_stat_index(archive.get(), manifestIndex, 0, &manifestStat) != 0 || manifestStat.size > 4096) {
        return {};
    }
    const auto manifestBytes = readEntry(archive.get(), manifestIndex, manifestStat.size);
    const auto manifest = QJsonDocument::fromJson(manifestBytes.value_or(QByteArray{})).object();
    if (manifest.value("format") != QStringLiteral("MedleyStew") || manifest.value("entry") != QStringLiteral("main.tex")) {
        return {};
    }
    if (manifest.value("version") != 1) {
        error = message("此 .medley 文件使用了当前版本尚未支持的格式。");
        return {};
    }

    MedleyFile document;
    bool hasSource = false;
    zip_uint64_t resourceBytes = 0;
    for (zip_int64_t index = 0; index < count; ++index) {
        if (index == manifestIndex) {
            continue;
        }
        zip_stat_t stat{};
        if (zip_stat_index(archive.get(), index, 0, &stat) != 0 || stat.encryption_method != ZIP_EM_NONE) {
            return {};
        }
        const auto name = QString::fromUtf8(stat.name);
        if (name == QLatin1StringView(MainTex)) {
            if (hasSource || stat.size > MaxSource) {
                return {};
            }
            const auto bytes = readEntry(archive.get(), index, stat.size);
            QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
            if (!bytes) {
                return {};
            }
            document.source = decoder.decode(*bytes);
            if (decoder.hasError()) {
                return {};
            }
            hasSource = true;
        } else {
            if (!isResourcePath(name) || document.resources.contains(name) || stat.size > MaxResourceSize
                || stat.size > MaxTotal - resourceBytes) {
                return {};
            }
            auto bytes = readEntry(archive.get(), index, stat.size);
            if (!bytes) {
                return {};
            }
            resourceBytes += stat.size;
            document.resources.insert(name, std::move(*bytes));
        }
    }
    if (!hasSource || !canStoreResources(document.resources)) {
        return {};
    }
    error.clear();
    return document;
}

bool MedleyFile::save(const QString& path, QString& error) const
{
    error = message("无法打包 .medley 文件。");
    const auto tex = source.toUtf8();
    if (tex.size() > MaxSource || !canStoreResources(resources)) {
        error = message("文档或资源超过 .medley 文件的大小限制。");
        return false;
    }
    const auto manifest = QJsonDocument(QJsonObject{
        {"format", QStringLiteral("MedleyStew")}, {"version", 1}, {"entry", QStringLiteral("main.tex")}
    }).toJson(QJsonDocument::Compact);
    Source storage(zip_source_buffer_create(nullptr, 0, 0, nullptr), zip_source_free);
    Archive archive(storage ? zip_open_from_source(storage.get(), ZIP_CREATE | ZIP_TRUNCATE, nullptr) : nullptr, zip_discard);
    if (!archive) {
        return false;
    }
    zip_source_keep(storage.get());
    if (!addEntry(archive.get(), Manifest, manifest, true) || !addEntry(archive.get(), MainTex, tex, true)) {
        return false;
    }
    for (auto it = resources.cbegin(); it != resources.cend(); ++it) {
        const bool image = it.key().startsWith(u"images/");
        if (!addEntry(archive.get(), it.key().toUtf8(), it.value(), !image)) {
            return false;
        }
    }
    if (zip_close(archive.get()) != 0) {
        return false;
    }
    archive.release();

    if (zip_source_open(storage.get()) != 0) {
        return false;
    }
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly)) {
        error = output.errorString();
        return false;
    }
    char buffer[64 * 1024];
    zip_int64_t count;
    while ((count = zip_source_read(storage.get(), buffer, sizeof(buffer))) > 0) {
        if (output.write(buffer, count) != count) {
            error = output.errorString();
            zip_source_close(storage.get());
            return false;
        }
    }
    if (zip_source_close(storage.get()) != 0 || count < 0) {
        return false;
    }
    if (!output.commit()) {
        error = output.errorString();
        return false;
    }
    error.clear();
    return true;
}
