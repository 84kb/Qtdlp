#include "downloadworker.h"

#include <QDir>
#include <QProcessEnvironment>

DownloadWorker::DownloadWorker(QObject* parent) : QObject(parent) {
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &DownloadWorker::onReadyRead);
    connect(&m_process, &QProcess::readyReadStandardError, this, &DownloadWorker::onReadyRead);
    connect(&m_process,
            qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this,
            &DownloadWorker::onFinished);
}

DownloadWorker::~DownloadWorker() {
    stopTask();
}

void DownloadWorker::startTask(const DownloadTask& task, const QString& ytDlpPath) {
    if (m_process.state() != QProcess::NotRunning) {
        return;
    }
    m_task = task;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONUTF8", "1");
    env.insert("PYTHONIOENCODING", "utf-8");
    m_process.setProcessEnvironment(env);
    emit taskStarted(m_task.id);
    m_process.start(ytDlpPath, buildArgs(task));
}

void DownloadWorker::stopTask() {
    if (m_process.state() == QProcess::NotRunning) {
        return;
    }
    m_process.terminate();
    if (!m_process.waitForFinished(1500)) {
        m_process.kill();
        m_process.waitForFinished(500);
    }
}

void DownloadWorker::onReadyRead() {
    const QByteArray out = m_process.readAllStandardOutput();
    const QByteArray err = m_process.readAllStandardError();
    const QString merged = QString::fromUtf8(out) + QString::fromUtf8(err);
    for (const QString& line : merged.split('\n', Qt::SkipEmptyParts)) {
        emit taskOutput(m_task.id, line.trimmed());
    }
}

void DownloadWorker::onFinished(int exitCode, QProcess::ExitStatus status) {
    emit taskFinished(m_task.id, exitCode, status == QProcess::NormalExit);
}

QStringList DownloadWorker::buildArgs(const DownloadTask& task) const {
    QStringList args;
    args << "--encoding" << "utf-8";
    args << "--newline";
    args << "--print" << "before_dl:[qtdlp-title]%(title)s";
    args << "--print" << "before_dl:[qtdlp-playlist]%(playlist_title)s";
    if (!task.format.isEmpty() && task.format != "best") {
        args << "-f" << task.format;
    }
    if (!task.outputPath.isEmpty()) {
        QDir dir(task.outputPath);
        args << "-P" << dir.absolutePath();
    }
    if (!task.extraArgs.isEmpty()) {
        args << task.extraArgs;
    }
    args << task.url;
    return args;
}
