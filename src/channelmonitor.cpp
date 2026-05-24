#include "channelmonitor.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <QXmlStreamReader>

namespace {
constexpr int kDefaultPollMs = 60000;

QString compactApiErrorText(const QByteArray& payload) {
    const QJsonDocument doc = QJsonDocument::fromJson(payload);
    if (!doc.isObject()) {
        return QString();
    }
    const QJsonObject root = doc.object();
    const QJsonObject err = root.value("error").toObject();
    if (err.isEmpty()) {
        return QString();
    }
    const QString message = err.value("message").toString().trimmed();
    const QJsonArray details = err.value("errors").toArray();
    if (details.isEmpty()) {
        return message;
    }
    const QString reason = details.first().toObject().value("reason").toString().trimmed();
    if (message.isEmpty()) {
        return reason;
    }
    if (reason.isEmpty()) {
        return message;
    }
    return QString("%1 (%2)").arg(message, reason);
}
}  // namespace

ChannelMonitor::ChannelMonitor(QObject* parent) : QObject(parent) {
    m_timer.setInterval(kDefaultPollMs);
    connect(&m_timer, &QTimer::timeout, this, &ChannelMonitor::poll);
    connect(&m_net, &QNetworkAccessManager::finished, this, &ChannelMonitor::onReplyFinished);
}

void ChannelMonitor::setRssHubBaseUrl(const QString& baseUrl) {
    QString normalized = baseUrl.trimmed();
    if (normalized.isEmpty()) {
        normalized = "https://rsshub.app";
    }
    while (normalized.endsWith('/')) {
        normalized.chop(1);
    }
    m_rssHubBaseUrl = normalized;
}

void ChannelMonitor::setApiKey(const QString& apiKey) {
    m_apiKey = apiKey.trimmed();
}

void ChannelMonitor::setPollingIntervalMs(int ms) {
    m_timer.setInterval(qMax(5000, ms));
}

void ChannelMonitor::addChannel(const ChannelSubscription& sub) {
    if (sub.channelId.isEmpty()) {
        return;
    }
    ChannelSubscription copy = sub;
    m_channels.insert(copy.channelId, copy);
    m_seenByChannel[copy.channelId];
    m_initialized.remove(copy.channelId);
}

void ChannelMonitor::removeChannel(const QString& channelId) {
    m_channels.remove(channelId);
    m_seenByChannel.remove(channelId);
    m_initialized.remove(channelId);
}

QList<ChannelSubscription> ChannelMonitor::channels() const {
    return m_channels.values();
}

void ChannelMonitor::start() {
    if (m_channels.isEmpty()) {
        emit logLine(tr("No channels configured. Monitor is not started."));
        return;
    }
    m_timer.start();
    emit logLine(tr("Monitor started."));
    poll();
}

void ChannelMonitor::stop() {
    m_timer.stop();
    emit logLine(tr("Monitor stopped."));
}

bool ChannelMonitor::isRunning() const {
    return m_timer.isActive();
}

QUrl ChannelMonitor::buildFeedUrl(const QString& monitorTarget) const {
    QString base = m_rssHubBaseUrl.trimmed();
    if (base.isEmpty()) {
        base = "https://rsshub.app";
    }
    while (base.endsWith('/')) {
        base.chop(1);
    }

    const QString target = monitorTarget.trimmed();
    const QString encodedTarget = QString::fromUtf8(QUrl::toPercentEncoding(target));
    const QString route =
        target.startsWith('@') ? QString("/youtube/user/%1").arg(encodedTarget)
                               : QString("/youtube/channel/%1").arg(encodedTarget);
    return QUrl(base + route);
}

void ChannelMonitor::poll() {
    for (const auto& sub : m_channels) {
        const QUrl url = buildFeedUrl(sub.channelId);
        QNetworkRequest req(url);
        req.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
        auto* reply = m_net.get(req);
        reply->setProperty("kind", "rssFeed");
        reply->setProperty("channelId", sub.channelId);
    }
}

QString ChannelMonitor::extractVideoIdFromText(const QString& text) const {
    const QString raw = text.trimmed();
    if (raw.isEmpty()) {
        return QString();
    }

    static const QRegularExpression directIdRe("^[A-Za-z0-9_-]{11}$");
    if (directIdRe.match(raw).hasMatch()) {
        return raw;
    }

    if (raw.startsWith("yt:video:", Qt::CaseInsensitive)) {
        const QString candidate = raw.mid(QString("yt:video:").size()).trimmed();
        if (directIdRe.match(candidate).hasMatch()) {
            return candidate;
        }
    }

    const QUrl url(raw);
    if (url.isValid() && !url.host().trimmed().isEmpty()) {
        const QUrlQuery query(url);
        const QString watchId = query.queryItemValue("v").trimmed();
        if (directIdRe.match(watchId).hasMatch()) {
            return watchId;
        }

        const QString path = url.path();
        static const QRegularExpression pathIdRe("/(?:shorts|embed|live)/([A-Za-z0-9_-]{11})(?:/|$)");
        QRegularExpressionMatch m = pathIdRe.match(path);
        if (m.hasMatch()) {
            return m.captured(1);
        }

        static const QRegularExpression shortHostPathRe("^/([A-Za-z0-9_-]{11})(?:/|$)");
        m = shortHostPathRe.match(path);
        if (m.hasMatch() && url.host().contains("youtu.be", Qt::CaseInsensitive)) {
            return m.captured(1);
        }
    }

    return QString();
}

void ChannelMonitor::onReplyFinished(QNetworkReply* reply) {
    const QString kind = reply->property("kind").toString();
    const QString channelId = reply->property("channelId").toString();
    const QString videoIdProp = reply->property("videoId").toString();
    const QString liveBroadcastContentProp = reply->property("liveBroadcastContent").toString();
    const QByteArray payload = reply->readAll();
    const bool ok = reply->error() == QNetworkReply::NoError;

    if (!ok) {
        QString errText = reply->errorString();
        const QString apiError = compactApiErrorText(payload);
        if (!apiError.isEmpty()) {
            errText += QString(" | %1").arg(apiError);
        }

        const QString idForLog = channelId.isEmpty() ? videoIdProp : channelId;
        emit logLine(tr("Monitor request failed for %1: %2").arg(idForLog, errText));

        if (kind == "videoDetails" && !channelId.isEmpty() && !videoIdProp.isEmpty()) {
            emit newVideoDetected(channelId, videoIdProp, false, false);
            emit logLine(tr("New video detected: %1 / %2 (short=%3, live=%4)")
                             .arg(channelId, videoIdProp)
                             .arg(tr("no"))
                             .arg(tr("no")));
        }

        reply->deleteLater();
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(payload);
    if (kind == "videoDetails") {
        bool isLive = (liveBroadcastContentProp == "live" || liveBroadcastContentProp == "upcoming");
        bool isShort = false;
        const QJsonArray items = doc.object().value("items").toArray();
        if (!items.isEmpty()) {
            const QJsonObject first = items.first().toObject();
            const QJsonObject snippet = first.value("snippet").toObject();
            const QString lbc = snippet.value("liveBroadcastContent").toString();
            if (!lbc.isEmpty()) {
                isLive = (lbc == "live" || lbc == "upcoming");
            }
            const QJsonObject contentDetails = first.value("contentDetails").toObject();
            const int durationSec = parseIso8601DurationSeconds(contentDetails.value("duration").toString());
            isShort = (durationSec > 0 && durationSec <= 60);
        }

        emit newVideoDetected(channelId, videoIdProp, isShort, isLive);
        emit logLine(tr("New video detected: %1 / %2 (short=%3, live=%4)")
                         .arg(channelId, videoIdProp)
                         .arg(isShort ? tr("yes") : tr("no"))
                         .arg(isLive ? tr("yes") : tr("no")));
        reply->deleteLater();
        return;
    }

    if (kind == "rssFeed") {
        QXmlStreamReader xml(payload);
        const bool initialized = m_initialized.contains(channelId);
        while (!xml.atEnd()) {
            xml.readNext();
            if (!xml.isStartElement()) {
                continue;
            }

            QString candidate;
            const QString name = xml.name().toString();
            if (name.compare("videoId", Qt::CaseInsensitive) == 0 ||
                name.compare("guid", Qt::CaseInsensitive) == 0) {
                candidate = xml.readElementText().trimmed();
            } else if (name.compare("link", Qt::CaseInsensitive) == 0) {
                candidate = xml.attributes().value("href").toString().trimmed();
                if (candidate.isEmpty()) {
                    candidate = xml.readElementText().trimmed();
                }
            }

            const QString videoId = extractVideoIdFromText(candidate);
            if (videoId.isEmpty()) {
                continue;
            }

            auto& seen = m_seenByChannel[channelId];
            const bool isKnown = seen.contains(videoId);
            seen.insert(videoId);
            if (!initialized || isKnown) {
                continue;
            }

            if (m_apiKey.isEmpty()) {
                emit newVideoDetected(channelId, videoId, false, false);
                emit logLine(tr("New video detected: %1 / %2 (short=%3, live=%4)")
                                 .arg(channelId, videoId)
                                 .arg(tr("no"))
                                 .arg(tr("no")));
            } else {
                requestVideoDetails(channelId, videoId, QString());
            }
        }

        if (xml.hasError()) {
            emit logLine(tr("Monitor request failed for %1: %2")
                             .arg(channelId, xml.errorString()));
        }

        m_initialized.insert(channelId);
    }

    reply->deleteLater();
}

void ChannelMonitor::requestVideoDetails(const QString& channelId,
                                         const QString& videoId,
                                         const QString& liveBroadcastContent) {
    if (m_apiKey.isEmpty()) {
        emit newVideoDetected(channelId, videoId, false, false);
        emit logLine(tr("New video detected: %1 / %2 (short=%3, live=%4)")
                         .arg(channelId, videoId)
                         .arg(tr("no"))
                         .arg(tr("no")));
        return;
    }

    QUrl url("https://www.googleapis.com/youtube/v3/videos");
    QUrlQuery query;
    query.addQueryItem("part", "contentDetails,snippet");
    query.addQueryItem("id", videoId);
    query.addQueryItem("key", m_apiKey);
    url.setQuery(query);
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    auto* reply = m_net.get(req);
    reply->setProperty("kind", "videoDetails");
    reply->setProperty("channelId", channelId);
    reply->setProperty("videoId", videoId);
    reply->setProperty("liveBroadcastContent", liveBroadcastContent);
}

int ChannelMonitor::parseIso8601DurationSeconds(const QString& iso) const {
    static const QRegularExpression re("^PT(?:(\\d+)H)?(?:(\\d+)M)?(?:(\\d+)S)?$");
    const QRegularExpressionMatch m = re.match(iso);
    if (!m.hasMatch()) {
        return -1;
    }
    const int h = m.captured(1).isEmpty() ? 0 : m.captured(1).toInt();
    const int min = m.captured(2).isEmpty() ? 0 : m.captured(2).toInt();
    const int sec = m.captured(3).isEmpty() ? 0 : m.captured(3).toInt();
    return h * 3600 + min * 60 + sec;
}
