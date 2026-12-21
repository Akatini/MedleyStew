#pragma once

#include <QObject>
#include <QProcess>
#include <QTemporaryDir>

#include <memory>

class LatexCompiler final : public QObject
{
    Q_OBJECT

public:
    explicit LatexCompiler(QObject* parent = nullptr);
    ~LatexCompiler() override;

    bool isRunning() const;
    void compile(const QByteArray& source);

signals:
    void ready(const QByteArray& pdf);
    void failed(const QString& message);

private:
    void finish(int exitCode, QProcess::ExitStatus exitStatus);
    void fail(const QString& message);

    std::unique_ptr<QTemporaryDir> job_;
    QProcess process_;
};
