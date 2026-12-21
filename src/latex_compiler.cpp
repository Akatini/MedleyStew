#include "latex_compiler.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

LatexCompiler::LatexCompiler(QObject* parent) : QObject(parent)
{
    deadline_.setSingleShot(true);
    connect(&deadline_, &QTimer::timeout, this, [this] {
        timedOut_ = true;
        process_.kill();
    });
    connect(&process_, &QProcess::finished, this, &LatexCompiler::finish);
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            fail(Error::Compile, process_.errorString());
        }
    });
}

LatexCompiler::~LatexCompiler()
{
    process_.disconnect(this);
    if (process_.state() != QProcess::NotRunning) {
        process_.kill();
        process_.waitForFinished(3000);
    }
}

bool LatexCompiler::isRunning() const
{
    return job_ != nullptr;
}

void LatexCompiler::compile(const QByteArray& source, Job job)
{
    if (isRunning()) {
        return;
    }
    const auto appFolder = QCoreApplication::applicationDirPath();
    const auto program = QStandardPaths::findExecutable(QStringLiteral("tectonic"), {appFolder});
    if (program.isEmpty()) {
        fail(Error::MissingResources, tr("程序目录缺少 Tectonic。请重新部署完整的 MedleyStew。"));
        return;
    }
    const QDir runtime(QDir(appFolder).filePath(QStringLiteral("tex-runtime")));
    const auto bundle = runtime.filePath(QStringLiteral("bundle.zip"));
    if (!QFileInfo(bundle).isReadable()) {
        fail(Error::MissingResources, tr("程序目录缺少离线 TeX 资源包。请重新部署完整的 MedleyStew。"));
        return;
    }
    job_ = std::make_unique<QTemporaryDir>(QDir(appFolder).filePath(QStringLiteral(".latex-XXXXXX")));
    if (!job_->isValid()) {
        fail(Error::Compile, tr("无法在程序目录中创建编译目录。"));
        return;
    }
    QString writeError;
    {
        QFile input(job_->filePath(QStringLiteral("note.tex")));
        if (!input.open(QIODevice::WriteOnly) || input.write(source) != source.size() || !input.flush()) {
            writeError = input.errorString();
        }
    }
    if (!writeError.isEmpty()) {
        fail(Error::Compile, writeError);
        return;
    }

    QStringList arguments{
        QStringLiteral("-X"), QStringLiteral("compile"), QStringLiteral("--untrusted"), QStringLiteral("--only-cached"),
        QStringLiteral("--bundle"), QUrl::fromLocalFile(bundle).toString(QUrl::FullyEncoded)
    };
    if (job != Job::Export) {
        arguments.append({QStringLiteral("--reruns"), QStringLiteral("0")});
    }
    arguments.append(QStringLiteral("note.tex"));

    cancelling_ = false;
    timedOut_ = false;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("TECTONIC_CACHE_DIR"), runtime.filePath(QStringLiteral("cache")));
    process_.setProcessEnvironment(environment);
    process_.setWorkingDirectory(job_->path());
    deadline_.start(job == Job::Preview ? 8000 : 30000);
    process_.start(program, arguments);
}

void LatexCompiler::cancel()
{
    if (isRunning()) {
        cancelling_ = true;
        deadline_.stop();
        process_.kill();
    }
}

void LatexCompiler::finish(int exitCode, QProcess::ExitStatus exitStatus)
{
    deadline_.stop();
    if (cancelling_) {
        job_.reset();
        emit cancelled();
        return;
    }
    if (timedOut_) {
        fail(Error::TimedOut, tr("LaTeX 未在等待时间内完成。"));
        return;
    }
    if (exitCode != 0 || exitStatus != QProcess::NormalExit) {
        const auto log = QString::fromUtf8(process_.readAllStandardError() + process_.readAllStandardOutput()).trimmed();
        static const QRegularExpression missingFile(
            QStringLiteral(R"(File ['\x60][^'\r\n]+\.(sty|cls|def|cfg|fmt)['\x60] not found)"),
            QRegularExpression::CaseInsensitiveOption);
        const bool lacksResources = log.contains(QStringLiteral("isn't cached"), Qt::CaseInsensitive)
            || log.contains(QStringLiteral("not cached"), Qt::CaseInsensitive)
            || missingFile.match(log).hasMatch();
        fail(lacksResources ? Error::MissingResources : Error::Compile,
             log.isEmpty() ? tr("LaTeX 编译失败。") : log.right(1800));
        return;
    }
    QByteArray pdf;
    {
        QFile output(job_->filePath(QStringLiteral("note.pdf")));
        if (output.open(QIODevice::ReadOnly)) {
            pdf = output.readAll();
            if (output.error() != QFileDevice::NoError) {
                pdf.clear();
            }
        }
    }
    if (!pdf.startsWith("%PDF-")) {
        fail(Error::Compile, tr("未能读取编译生成的 PDF。"));
        return;
    }
    job_.reset();
    emit ready(pdf);
}

void LatexCompiler::fail(Error error, const QString& message)
{
    deadline_.stop();
    job_.reset();
    emit failed(error, message);
}
