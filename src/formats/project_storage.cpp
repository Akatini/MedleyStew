#include "project_storage.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

#include <zip.h>

#include <memory>

namespace ProjectStorage {
namespace {

QString message(const char* text)
{
    return QCoreApplication::translate("ProjectStorage", text);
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

bool addEntry(zip_t* archive, const QString& path, const QByteArray& contents)
{
    const auto name = path.toUtf8();
    Source input(zip_source_buffer(archive, contents.constData(), contents.size(), 0), zip_source_free);
    const auto index = input ? zip_file_add(archive, name.constData(), input.get(), ZIP_FL_ENC_UTF_8) : -1;
    if (index < 0) {
        return false;
    }
    input.release();
    const auto suffix = QFileInfo(path).suffix().toLower();
    const bool compressed = suffix == QStringLiteral("png") || suffix == QStringLiteral("jpg")
        || suffix == QStringLiteral("jpeg") || suffix == QStringLiteral("pdf") || suffix == QStringLiteral("zip")
        || suffix == QStringLiteral("docx");
    return zip_set_file_compression(archive, index, compressed ? ZIP_CM_STORE : ZIP_CM_DEFLATE, 0) == 0;
}

}

bool isRelativePath(QStringView path)
{
    static const QRegularExpression reserved(QStringLiteral(
        R"(\A(?:CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|COM[0-9¹²³]|LPT[0-9¹²³])(?: *\.|\z))"),
        QRegularExpression::CaseInsensitiveOption);
    if (path.isEmpty() || path.size() > MaxPathLength) {
        return false;
    }
    for (const auto part : path.split(u'/')) {
        if (part.isEmpty() || part.endsWith(u'.') || part.endsWith(u' ') || reserved.match(part.toString()).hasMatch()) {
            return false;
        }
        for (const auto character : part) {
            if (character.category() == QChar::Other_Control || QStringView(u"\\:<>|\"?*").contains(character)) {
                return false;
            }
        }
    }
    return true;
}

bool validate(const ProjectFiles& files)
{
    if (files.size() > MaxFiles) {
        return false;
    }
    struct Path {
        QString original;
        bool directory;
    };
    QMap<QString, Path> paths;
    qsizetype total = 0;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        const auto& path = it.key();
        if (!isRelativePath(path) || it.value().size() > MaxFileSize || it.value().size() > MaxTotalSize - total) {
            return false;
        }
        total += it.value().size();
        qsizetype length = 0;
        do {
            const auto slash = path.indexOf(u'/', length);
            const bool directory = slash != -1;
            length = directory ? slash : path.size();
            const auto original = path.first(length);
            const auto normalized = original.normalized(QString::NormalizationForm_C).toCaseFolded();
            const auto existing = paths.constFind(normalized);
            if (existing == paths.cend()) {
                paths.insert(normalized, {original, directory});
            } else if (!directory || !existing->directory || existing->original != original) {
                return false;
            }
        } while (++length < path.size());
    }
    return true;
}

std::optional<ProjectFiles> readZip(const QByteArray& bytes, QString& error)
{
    error = message("无法读取 ZIP，文件可能已损坏或使用了不支持的路径。");
    if (bytes.isEmpty() || bytes.size() > MaxZipSize) {
        return {};
    }
    Source input(zip_source_buffer_create(bytes.constData(), bytes.size(), 0, nullptr), zip_source_free);
    Archive archive(input ? zip_open_from_source(input.get(), ZIP_RDONLY | ZIP_CHECKCONS, nullptr) : nullptr, zip_discard);
    if (!archive) {
        return {};
    }
    input.release();
    const auto count = zip_get_num_entries(archive.get(), 0);
    if (count < 0 || count > 4096) {
        return {};
    }
    ProjectFiles files;
    qsizetype total = 0;
    for (zip_int64_t index = 0; index < count; ++index) {
        zip_stat_t stat{};
        zip_uint8_t system = 0;
        zip_uint32_t attributes = 0;
        if (zip_stat_index(archive.get(), index, ZIP_FL_ENC_STRICT, &stat) != 0
            || stat.encryption_method != ZIP_EM_NONE
            || zip_file_get_external_attributes(archive.get(), index, 0, &system, &attributes) != 0
            || (system == ZIP_OPSYS_UNIX && ((attributes >> 16) & 0170000) == 0120000)) {
            return {};
        }
        const auto name = QString::fromUtf8(stat.name);
        if (name.endsWith(u'/')) {
            if (stat.size != 0 || !isRelativePath(QStringView(name).chopped(1))) {
                return {};
            }
            continue;
        }
        if (!isRelativePath(name) || files.contains(name)) {
            return {};
        }
        if (files.size() == MaxFiles || stat.size > MaxFileSize || stat.size > zip_uint64_t(MaxTotalSize - total)) {
            error = message("ZIP 中的文件数量或大小超过限制。");
            return {};
        }
        auto contents = readEntry(archive.get(), index, stat.size);
        if (!contents) {
            return {};
        }
        total += contents->size();
        files.insert(name, std::move(*contents));
    }
    if (!validate(files)) {
        return {};
    }
    error.clear();
    return files;
}

bool writeZip(const QString& path, const ProjectFiles& files, QString& error)
{
    error = message("无法打包 ZIP，请检查文件路径和大小。");
    if (files.isEmpty() || !validate(files)) {
        return false;
    }
    Source storage(zip_source_buffer_create(nullptr, 0, 0, nullptr), zip_source_free);
    Archive archive(storage ? zip_open_from_source(storage.get(), ZIP_CREATE | ZIP_TRUNCATE, nullptr) : nullptr, zip_discard);
    if (!archive) {
        return false;
    }
    zip_source_keep(storage.get());
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        if (!addEntry(archive.get(), it.key(), it.value())) {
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

bool writeFiles(const QString& folder, const ProjectFiles& files, QString& error)
{
    if (!validate(files)) {
        error = message("项目中含有不支持的路径，或文件大小超过限制。");
        return false;
    }
    const QDir root(folder);
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        const auto path = root.filePath(it.key());
        if (!root.mkpath(QFileInfo(path).absolutePath())) {
            error = message("无法创建项目目录。");
            return false;
        }
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)
            || file.write(it.value()) != it.value().size() || !file.flush()) {
            error = file.errorString();
            return false;
        }
    }
    error.clear();
    return true;
}

}
