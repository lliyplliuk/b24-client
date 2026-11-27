#pragma once

#include "cloud/portal_http.h"
#include "cloud/pull_router.h"
#include "core/models.h"

#include <QJsonObject>
#include <QQueue>
#include <QSet>
#include <QTimer>
#include <QWebSocket>

namespace bx {

class PullHost : public virtual SessionStateHost {
public:
    virtual QUrl portalOrigin() const = 0;
    virtual QString currentUserId() const = 0;
    virtual QUrl avatarUrlFromPortal(const QString &value) const = 0;
    virtual bool allowLoopback() const = 0;
};

class PullChannel final : public QObject {
    Q_OBJECT

public:
    // Decoded events go to the router; the channel itself subscribes the pull service commands
    // and the call commands (im, call) whose ringing state it keeps.
    PullChannel(PullHost &host, PortalHttp &http, PullRouter &router, QObject *parent);

    void connectPull();
    void scheduleReconnect(bool immediately = false);
    void reset();
    void resetBackoff();
    void cancelRetry();
    void stop();
    QStringList ringingCallIds() const { return m_ringingCallers.keys(); }

signals:
    void callInvite(const IncomingCall &call);
    void callEnd(const QString &id, bool missed);
    void connected();
    void offline();
    void failed(const QString &operation, const QString &detail);

private:
    void subscribeOwnRoutes();
    void handleCallPull(const QString &command, const QJsonObject &params);
    void receivePull(const QString &frame);
    void handlePullEvent(const QJsonObject &event);

    PullHost &m_host;
    PortalHttp &m_portalHttp;
    PullRouter &m_router;
    QWebSocket m_socket;
    QTimer m_retry;
    QTimer m_watchdog;
    QTimer m_heartbeat;
    QTimer m_configExpiry;
    int m_attempt = 0;
    QQueue<QString> m_seenEvents;
    QSet<QString> m_seenEventIds;
    QHash<QString, QString> m_ringingCallers;
    QString m_mid;
    QString m_tag;
    QString m_time;
};

} // namespace bx
