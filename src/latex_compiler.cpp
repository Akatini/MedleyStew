#include "latex_compiler.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

LatexCompiler::LatexCompiler(QObject* parent) : QObject(parent)
{
    connect(&process_, &QProcess::finished, this, &LatexCompiler::finish);
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            fail(process_.errorString());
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

void LatexCompiler::compile(const QByteArray& source)
{
    if (isRunning()) {
        return;
    }
    const auto appFolder = QCoreApplication::applicationDirPath();
    QString program = QStandardPaths::findExecutable(QStringLiteral("tectonic"), {appFolder});
    if (program.isEmpty()) {
        program = QStandardPaths::findExecutable(QStringLiteral("tectonic"));
    }
    if (program.isEmpty()) {
        fail(tr("请将 Tectonic 放到 MedleyStew 旁边或加入 PATH。"));
        return;
    }
    job_ = std::make_unique<QTemporaryDir>(QDir(appFolder).filePath(QStringLiteral(".latex-XXXXXX")));
    if (!job_->isValid()) {
        fail(tr("无法在程序目录中创建编译目录。"));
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
        fail(writeError);
        return;
    }

    process_.setWorkingDirectory(job_->path());
    process_.start(program, {QStringLiteral("-X"), QStringLiteral("compile"),
                             QStringLiteral("--untrusted"), QStringLiteral("note.tex")});
}

void LatexCompiler::finish(int exitCode, QProcess::ExitStatus exitStatus)
{
    if (exitCode != 0 || exitStatus != QProcess::NormalExit) {
        const auto log = QString::fromUtf8(process_.readAllStandardError()).trimmed();
        fail(log.isEmpty() ? tr("LaTeX 编译失败。") : log.right(1800));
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
        fail(tr("未能读取编译生成的 PDF。"));
        return;
    }
    job_.reset();
    emit ready(pdf);
}

void LatexCompiler::fail(const QString& message)
{
    job_.reset();
    emit failed(message);
}
