#include "medley_file.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringDecoder>

#include <algorithm>

namespace {

constexpr qsizetype MaxResources = 512;
constexpr qsizetype MaxSource = 16 * 1024 * 1024;
constexpr qsizetype MaxTotal = 128 * 1024 * 1024;
constexpr qsizetype MaxParagraphMap = 16 * 1024 * 1024;
const auto Manifest = QStringLiteral("manifest.json");
const auto MainTex = QStringLiteral("main.tex");
const auto ProjectPrefix = QStringLiteral("project/");
const auto WordDocument = QStringLiteral("word/original.docx");
const auto WordParagraphs = QStringLiteral("word/paragraphs.json");
const auto ImageStylesPart = QStringLiteral("styles/images.json");

QString message(const char* text)
{
    return QCoreApplication::translate("MedleyFile", text);
}

bool canWriteVersionOne(const MedleyFile& document)
{
    return !document.wordOrigin && document.imageStyles.isEmpty() && document.entry == MainTex
        && std::all_of(document.resources.keyBegin(), document.resources.keyEnd(), MedleyFile::isResourcePath);
}

}

bool MedleyFile::isResourcePath(QStringView path)
{
    static const QRegularExpression valid(QStringLiteral(
        R"(\A(images|assets)/(?:[A-Za-z0-9_-]+(?:\.[A-Za-z0-9_-]+)*/)*[A-Za-z0-9_-]+(?:\.[A-Za-z0-9_-]+)*\z)"));
    return path.size() <= 200 && ProjectStorage::isRelativePath(path) && valid.match(path.toString()).hasMatch();
}

bool MedleyFile::canStoreResources(const ProjectFiles& resources, const QString& entry)
{
    if (!entry.endsWith(u".tex", Qt::CaseInsensitive) || resources.size() > MaxResources || resources.contains(entry)) {
        return false;
    }
    qsizetype total = 0;
    for (auto it = resources.cbegin(); it != resources.cend(); ++it) {
        if (it.key().size() > ProjectStorage::MaxPathLength - ProjectPrefix.size() || it.value().size() > MaxTotal - total) {
            return false;
        }
        total += it.value().size();
    }
    auto project = resources;
    project.insert(entry, {});
    return entry.size() <= ProjectStorage::MaxPathLength - ProjectPrefix.size() && ProjectStorage::validate(project);
}

std::optional<MedleyFile> MedleyFile::fromProject(ProjectFiles files, const QString& entry, QString& error)
{
    if (!files.contains(entry)) {
        error = message("找不到项目的 LaTeX 入口文件。");
        return {};
    }
    const auto source = files.take(entry);
    if (source.size() > MaxSource || !canStoreResources(files, entry)) {
        error = message("项目路径不兼容，或文件数量及大小超过 .medley 格式限制。");
        return {};
    }
    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless | QStringConverter::Flag::ConvertInitialBom);
    QString decoded = decoder.decode(source);
    if (decoder.hasError()) {
        error = message("LaTeX 入口文件必须使用 UTF-8 编码。");
        return {};
    }
    error.clear();
    return MedleyFile{std::move(decoded), std::move(files), entry};
}

std::optional<MedleyFile> MedleyFile::open(const QByteArray& contents, QString& error)
{
    auto archive = ProjectStorage::readZip(contents, error);
    if (!archive) {
        return {};
    }
    error = message("无法读取 .medley 文件，文件结构可能已损坏。");
    const auto manifestBytes = archive->take(Manifest);
    if (manifestBytes.size() > 4096) {
        return {};
    }
    const auto manifest = QJsonDocument::fromJson(manifestBytes).object();
    if (manifest.value("format") != QStringLiteral("MedleyStew")) {
        return {};
    }
    const auto version = manifest.value("version").toInt();
    const auto entry = manifest.value("entry").toString();
    std::optional<MedleyWordOrigin> wordOrigin;
    if (version == 3 || (version == 4 && archive->contains(WordDocument))) {
        auto original = archive->take(WordDocument);
        const auto map = archive->take(WordParagraphs);
        if (original.isEmpty() || map.size() > MaxParagraphMap) {
            return {};
        }
        const auto json = QJsonDocument::fromJson(map);
        if (!json.isArray()) {
            return {};
        }
        QList<int> links;
        for (const auto value : json.array()) {
            const auto link = value.toInt(-1);
            if (link < 0) {
                return {};
            }
            links.append(link);
        }
        wordOrigin = MedleyWordOrigin{std::move(original), std::move(links)};
    }
    QJsonObject imageStyles;
    if (version == 4) {
        const auto part = archive->take(ImageStylesPart);
        if (part.isEmpty() || part.size() > MaxSource) {
            return {};
        }
        const auto json = QJsonDocument::fromJson(part);
        if (!json.isObject()) {
            return {};
        }
        imageStyles = json.object();
    }
    ProjectFiles files;
    if (version == 1) {
        if (entry != MainTex) {
            return {};
        }
        for (auto it = archive->cbegin(); it != archive->cend(); ++it) {
            if (it.key() != MainTex && !isResourcePath(it.key())) {
                return {};
            }
        }
        files = std::move(*archive);
    } else if (version == 2 || version == 3 || version == 4) {
        for (auto it = archive->cbegin(); it != archive->cend(); ++it) {
            if (!it.key().startsWith(ProjectPrefix)) {
                return {};
            }
            files.insert(it.key().sliced(ProjectPrefix.size()), it.value());
        }
    } else {
        error = message("此 .medley 文件使用了当前版本尚未支持的格式。");
        return {};
    }
    auto note = fromProject(std::move(files), entry, error);
    if (note) {
        note->wordOrigin = std::move(wordOrigin);
        note->imageStyles = std::move(imageStyles);
    }
    return note;
}

std::optional<ProjectFiles> MedleyFile::projectFiles(QString& error) const
{
    const auto tex = source.toUtf8();
    if (tex.size() > MaxSource || !canStoreResources(resources, entry)) {
        error = message("项目路径不兼容，或文件数量及大小超过 .medley 格式限制。");
        return {};
    }
    auto files = resources;
    files.insert(entry, tex);
    error.clear();
    return files;
}

bool MedleyFile::save(const QString& path, QString& error) const
{
    auto files = projectFiles(error);
    if (!files) {
        return false;
    }
    const bool versionOne = canWriteVersionOne(*this);
    if (!versionOne) {
        ProjectFiles project;
        for (auto it = files->cbegin(); it != files->cend(); ++it) {
            project.insert(ProjectPrefix + it.key(), it.value());
        }
        files = std::move(project);
    }
    const auto manifest = QJsonDocument(QJsonObject{
        {"format", QStringLiteral("MedleyStew")},
        {"version", !imageStyles.isEmpty() ? 4 : wordOrigin ? 3 : versionOne ? 1 : 2}, {"entry", entry}
    }).toJson(QJsonDocument::Compact);
    files->insert(Manifest, manifest);
    if (!imageStyles.isEmpty()) {
        const auto styles = QJsonDocument(imageStyles).toJson(QJsonDocument::Compact);
        if (styles.size() > MaxSource) {
            error = message("图片样式记录超过 .medley 格式限制。");
            return false;
        }
        files->insert(ImageStylesPart, styles);
    }
    if (wordOrigin) {
        QJsonArray links;
        for (const int link : wordOrigin->paragraphLinks) {
            links.append(link);
        }
        const auto map = QJsonDocument(links).toJson(QJsonDocument::Compact);
        if (wordOrigin->document.isEmpty() || wordOrigin->document.size() > MaxResourceSize || map.size() > MaxParagraphMap) {
            error = message("附带的 DOCX 原稿或段落记录超过 .medley 格式限制。");
            return false;
        }
        files->insert(WordDocument, wordOrigin->document);
        files->insert(WordParagraphs, map);
    }
    return ProjectStorage::writeZip(path, *files, error);
}
