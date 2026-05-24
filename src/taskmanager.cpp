#include "taskmanager.h"

#include "downloadworker.h"

TaskManager::TaskManager(QObject* parent) : QObject(parent) {}

TaskManager::~TaskManager() {
    stopAll();
}

void TaskManager::setYtDlpPath(const QString& path) {
    if (!path.trimmed().isEmpty()) {
        m_ytDlpPath = path.trimmed();
    }
}

void TaskManager::setMaxParallel(int count) {
    m_maxParallel = qMax(1, count);
    schedule();
}

QString TaskManager::enqueue(const DownloadTask& task) {
    m_pending.enqueue(task);
    emit taskQueued(task.id, task);
    emit runningCountChanged(m_running.size(), m_pending.size());
    schedule();
    return task.id;
}

void TaskManager::stopTask(const QString& taskId) {
    if (m_running.contains(taskId)) {
        m_running.value(taskId)->stopTask();
        return;
    }

    QQueue<DownloadTask> remain;
    while (!m_pending.isEmpty()) {
        const DownloadTask t = m_pending.dequeue();
        if (t.id != taskId) {
            remain.enqueue(t);
        }
    }
    m_pending = remain;
    emit runningCountChanged(m_running.size(), m_pending.size());
}

void TaskManager::stopAll() {
    while (!m_pending.isEmpty()) {
        m_pending.dequeue();
    }
    for (auto it = m_running.begin(); it != m_running.end(); ++it) {
        it.value()->stopTask();
    }
    emit runningCountChanged(m_running.size(), m_pending.size());
}

void TaskManager::schedule() {
    while (m_running.size() < m_maxParallel && !m_pending.isEmpty()) {
        DownloadTask task = m_pending.dequeue();
        auto* worker = new DownloadWorker(this);
        wireWorker(worker);
        m_running.insert(task.id, worker);
        worker->startTask(task, m_ytDlpPath);
    }
    emit runningCountChanged(m_running.size(), m_pending.size());
}

void TaskManager::wireWorker(DownloadWorker* worker) {
    connect(worker, &DownloadWorker::taskStarted, this, &TaskManager::taskStarted);
    connect(worker, &DownloadWorker::taskOutput, this, &TaskManager::taskOutput);
    connect(worker, &DownloadWorker::taskFinished, this, [this, worker](const QString& taskId, int exitCode, bool normalExit) {
        m_running.remove(taskId);
        emit taskFinished(taskId, exitCode, normalExit);
        worker->deleteLater();
        schedule();
    });
}
