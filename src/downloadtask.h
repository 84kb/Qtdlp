#pragma once

#include <QString>
#include <QStringList>
#include <QUuid>

struct DownloadTask {
    QString id;
    QString url;
    QString outputPath;
    QString format;
    QStringList extraArgs;
    bool fromMonitor = false;
    int retryCount = 0;

    static DownloadTask create(const QString& url,
                               const QString& outputPath,
                               const QString& format,
                               const QStringList& extraArgs,
                               bool fromMonitor = false) {
        DownloadTask task;
        task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        task.url = url;
        task.outputPath = outputPath;
        task.format = format;
        task.extraArgs = extraArgs;
        task.fromMonitor = fromMonitor;
        return task;
    }
};
