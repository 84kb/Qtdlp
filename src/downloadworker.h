#pragma once

#include "downloadtask.h"

#include <QObject>
#include <QProcess>
#include <QStringList>

class DownloadWorker : public QObject {
    Q_OBJECT
public:
    explicit DownloadWorker(QObject* parent = nullptr);
    ~DownloadWorker() override;

    void startTask(const DownloadTask& task, const QString& ytDlpPath);
    void stopTask();

signals:
    void taskStarted(const QString& taskId);
    void taskOutput(const QString& taskId, const QString& line);
    void taskFinished(const QString& taskId, int exitCode, bool normalExit);

private slots:
    void onReadyRead();
    void onFinished(int exitCode, QProcess::ExitStatus status);

private:
    QStringList buildArgs(const DownloadTask& task) const;

    QProcess m_process;
    DownloadTask m_task;
};
