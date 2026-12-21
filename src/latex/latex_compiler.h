#pragma once

#include <QHash>
#include <QObject>
#include <QList>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>

#include <memory>

struct LatexLinePosition {
    int page;
    qreal baseline;
};

using LatexLinePositions = QHash<int, QList<LatexLinePosition>>;

class LatexCompiler final : public QObject
{
    Q_OBJECT

public:
    enum class Job { Preview, Export };
    enum class Error { Compile, MissingResources, TimedOut };

    explicit LatexCompiler(QObject* parent = nullptr);
    ~LatexCompiler() override;

    bool isRunning() const;
    void compile(const QByteArray& source, Job job, const QList<int>& sourceLines = {});
    void cancel();

signals:
    void ready(const QByteArray& pdf, const LatexLinePositions& positions);
    void failed(LatexCompiler::Error error, const QString& message);
    void cancelled();

private:
    void finish(int exitCode, QProcess::ExitStatus exitStatus);
    void fail(Error error, const QString& message);

    std::unique_ptr<QTemporaryDir> job_;
    QProcess process_;
    QTimer deadline_;
    QList<int> sourceLines_;
    bool cancelling_ = false;
    bool timedOut_ = false;
};
