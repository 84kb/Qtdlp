#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QUrl>

class QNetworkReply;

struct ChannelSubscription {
    QString channelId;
    QString channelName;
    QString playlistId;
    QString outputPath;
    QString presetName;
    QString format;
    QStringList extraArgs;
    bool saveShorts = true;
    bool saveLive = true;
};

class ChannelMonitor : public QObject {
    Q_OBJECT
public:
    explicit ChannelMonitor(QObject* parent = nullptr);

    void setRssHubBaseUrl(const QString& baseUrl);
    void setApiKey(const QString& apiKey);
    void setPollingIntervalMs(int ms);

    void addChannel(const ChannelSubscription& sub);
    void removeChannel(const QString& channelId);
    QList<ChannelSubscription> channels() const;

    void start();
    void stop();
    bool isRunning() const;

signals:
    void logLine(const QString& line);
    void newVideoDetected(const QString& channelId, const QString& videoId, bool isShort, bool isLive);

private slots:
    void poll();
    void onReplyFinished(QNetworkReply* reply);

private:
    QUrl buildFeedUrl(const QString& monitorTarget) const;
    QString extractVideoIdFromText(const QString& text) const;
    void requestVideoDetails(const QString& channelId, const QString& videoId, const QString& liveBroadcastContent);
    int parseIso8601DurationSeconds(const QString& iso) const;

    QNetworkAccessManager m_net;
    QTimer m_timer;
    QString m_rssHubBaseUrl = "https://rsshub.app";
    QString m_apiKey;
    QHash<QString, ChannelSubscription> m_channels;
    QHash<QString, QSet<QString>> m_seenByChannel;
    QSet<QString> m_initialized;
};
