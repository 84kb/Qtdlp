#pragma once

#include "downloadtask.h"

#include <QHash>
#include <QObject>
#include <QQueue>
#include <QString>

class DownloadWorker;

class TaskManager : public QObject {
    Q_OBJECT
public:
    explicit TaskManager(QObject* parent = nullptr);
    ~TaskManager() override;

    void setYtDlpPath(const QString& path);
    void setMaxParallel(int count);

    QString enqueue(const DownloadTask& task);
    void stopTask(const QString& taskId);
    void stopAll();

signals:
    void taskQueued(const QString& taskId, const DownloadTask& task);
    void taskStarted(const QString& taskId);
    void taskOutput(const QString& taskId, const QString& line);
    void taskFinished(const QString& taskId, int exitCode, bool normalExit);
    void runningCountChanged(int running, int queued);

private:
    void schedule();
    void wireWorker(DownloadWorker* worker);

    QString m_ytDlpPath = "yt-dlp";
    int m_maxParallel = 2;
    QQueue<DownloadTask> m_pending;
    QHash<QString, DownloadWorker*> m_running;
};
