#pragma once

#include "document/medley_file.h"

#include <QMap>
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>

#include <memory>

class LatexCompiler final : public QObject
{
    Q_OBJECT

public:
    enum class Job { Preview, StyleSample, Export };
    enum class Error { Compile, MissingResources, TimedOut };

    explicit LatexCompiler(QObject* parent = nullptr);
    ~LatexCompiler() override;

    bool isRunning() const;
    void compile(const QByteArray& source, Job job, const MedleyResources& resources = {},
                 const QString& entry = QStringLiteral("note.tex"));
    void cancel();

signals:
    void ready(const QByteArray& pdf, const QMap<int, int>& sourcePages);
    void failed(LatexCompiler::Error error, const QString& message);
    void cancelled();

private:
    void finish(int exitCode, QProcess::ExitStatus exitStatus);
    void fail(Error error, const QString& message);

    std::unique_ptr<QTemporaryDir> job_;
    QProcess process_;
    QTimer deadline_;
    bool trackSourcePages_ = false;
    bool cancelling_ = false;
    bool timedOut_ = false;
    QString entry_;
    QString outputStem_;
};
