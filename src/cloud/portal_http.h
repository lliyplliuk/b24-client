#pragma once

#include "core/operations.h"
#include "core/session.h"

#include <QHash>
#include <QJsonValue>
#include <QNetworkRequest>
#include <QObject>
#include <functional>
#include <memory>
#include <optional>

class QIODevice;
class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

namespace bx {

class OperationCatalog;

class SessionStateHost {
public:
    virtual ~SessionStateHost() = default;
    virtual quint64 sessionRevision() const = 0;
    virtual quint64 accountScopeRevision() const = 0;
    virtual bool started() const = 0;
    virtual bool authExpired() const = 0;
};

class PortalSession : public virtual SessionStateHost {
public:
    virtual const Session &currentSession() const = 0;
    virtual bool allowLoopback() const = 0;
    // False drops a response, or a pending read retry, that a newer request superseded.
    virtual bool isCurrentResponse(const ParsedOperation &operation, const QString &key) const = 0;
    virtual bool isCurrentHistory(bool task, const QString &key, const QString &dialog) const = 0;
    virtual void rejectSession() = 0;
    virtual bool refreshCsrf(Session candidate, quint64 revision) = 0;
    virtual void scheduleRefresh() = 0;
    virtual void confirmPortalSession(quint64 revision) = 0;
    virtual void reconnectPortal() = 0;
    virtual void retryHistory(const QString &key, const QString &dialog, bool task) = 0;
    virtual void applyRenewedSession(const Session &renewed) = 0;
    virtual void portalRequestFailed(const QString &operation, const QString &detail) = 0;
};

class PortalHttp final : public QObject {
    Q_OBJECT

public:
    // Policies, sharing, retries and hints of every request come from the catalog.
    PortalHttp(PortalSession &session, QNetworkAccessManager &network, const OperationCatalog &catalog, QObject *parent);
    using Fields = QList<QPair<QString, QString>>;
    using Headers = QList<QPair<QByteArray, QByteArray>>;
    struct Handler {
        std::function<void(QJsonValue)> onData;
        std::function<void(const QString &)> onError;

        QString invalidMessage;
        std::function<bool(const QJsonValue &)> accepts;

        Handler() = default;
        template<typename Callback>
        Handler(Callback callback, std::function<void(const QString &)> error = {})
            : onData(std::move(callback)), onError(std::move(error)) {}

        static Handler checked(QString message, std::function<bool(const QJsonValue &)> validate,
                               std::function<void(QJsonValue)> callback)
        {
            Handler handler(std::move(callback));
            handler.invalidMessage = std::move(message);
            handler.accepts = std::move(validate);
            return handler;
        }

        void reject(const QString &reason, bool emptyFallback) const
        {
            if (onError)
                onError(reason);
            else if (emptyFallback && !accepts)
                onData({});
        }
    };

    void ajax(const QString &action, Fields fields, const QString &operation, Handler onData,
              const QString &requestKey = {});
    void ajaxJson(const QString &action, const QJsonObject &body, const QString &operation, Handler onData,
                  const QString &requestKey = {});
    void ajaxJson(QUrl url, const QJsonObject &body, const QString &operation, Handler onData,
                  const QString &requestKey = {});
    void componentAction(const QString &component, const QString &action, const Fields &fields,
                         const QString &operation, Handler onData, const QString &requestKey = {});
    // Session REST batch (/rest/batch.json, halt=0): commands are {name, "method?query"} pairs.
    // The handler receives the batch result object: {result:{name:…}, result_error:{…}, …}.
    using BatchCommands = QList<QPair<QString, QString>>;
    void restBatch(const BatchCommands &commands, const QString &operation, Handler onData,
                   const QString &requestKey = {});
    QByteArray csrfToken() const { return m_session.currentSession().csrf; }
    QUrl actionUrl(const QString &action) const;
    void fetchPortalHtml(const QUrl &url, std::function<void(QString)> handler);

    // A request outside the JSON envelopes (HTML pages, legacy endpoints, file downloads). A non-empty
    // form makes it an ajax-style POST that carries `referer`; otherwise it is a GET. `publicDownload`
    // lets a GET to another host go without the session cookie, only when `publicAllowed` accepts the
    // address (and it is https, without userinfo or fragment); other addresses must be the portal's own. The handler runs once, when the reply finishes, unless the backend stopped or
    // the account changed meanwhile: a response of an old account is never delivered. Returns the reply
    // only as a handle to abort it (null when the request is refused); it is deleted after it finishes.
    // A POST carries X-Bitrix-Csrf-Token; refused with invalid_csrf it is sent once more with the token the
    // portal named, which the session also takes (PortalSession::refreshCsrf), as the ajax path does.
    struct RawOptions {
        QUrl referer;
        std::function<bool(const QUrl &)> publicAllowed;
    };
    struct RawResponse {
        int status = 0;
        bool failed = false;        // transport error or a body over the limit
        QByteArray body;
        QByteArray contentType;
        QByteArray contentDisposition;
    };
    QNetworkReply *rawRequest(const QUrl &url, const QByteArray &form, qsizetype limit, const RawOptions &options,
                              std::function<void(const RawResponse &)> handler);
    // The request rawRequest sends, or an empty one when the address is refused.
    static QNetworkRequest rawNetworkRequest(const QUrl &portal, const QUrl &url, const QByteArray &cookie,
                                             bool allowLoopback,
                                             const std::function<bool(const QUrl &)> &publicAllowed = {});

    // An occupied key admits only matching subscribers to an idempotent buffered read.
    // Other duplicates, including mutations and uploads, are dropped without another POST.
    // Use distinct keys for distinct parameters that must run concurrently. A shared read
    // delivers data or a private error to each subscriber. Required reads emit failed once
    // per request. Optional lookups can deliver an empty fallback. Stopped backends and
    // stale account scopes discard replies, except for existing busy-control failures.
    // A read (OperationAccess::Read) that fails with a network error, a dropped connection or
    // HTTP 5xx repeats after tunables::kReadRetryDelaysMs while its account and freshness hold;
    // its key stays occupied meanwhile. Changes, 4xx, authorization failures and cancelled
    // requests fail at once.
    void webRequest(QUrl url, const Fields &fields, const QString &operation,
                    const QString &envelope, Handler onData, const QString &requestKey = {},
                    const std::shared_ptr<Session> &candidate = {}, bool includeResponseMeta = false,
                    std::optional<RequestPolicy> policyOverride = {});
    void webRequestRaw(QUrl url, QIODevice *body, const Headers &headers, const QString &operation,
                       const QString &envelope, Handler onData, const QString &requestKey = {},
                       const std::shared_ptr<Session> &candidate = {}, bool includeResponseMeta = false,
                       std::optional<RequestPolicy> policyOverride = {});
    QString scopedRequestKey(const QString &operation, RequestPolicy policy, const QString &requestKey = {}) const;

    static bool sessionUsable(const Session &session, bool allowLoopback);
    // Every request to the portal origin goes through this. HTTP/2 multiplexes all requests over one
    // connection, and aborting a timed-out stream keeps that connection cached: after a network change
    // every retry, F5 and catch-up then rides the same dead socket. HTTP/1.1 drops the socket of an
    // aborted reply, so the next request opens a fresh connection.
    static void usePortalTransport(QNetworkRequest &request);
    static constexpr qsizetype maxResponse = 2 * 1024 * 1024;
    static constexpr qsizetype maxRequests = 12;
    bool atCapacity() const { return m_requests.size() >= maxRequests; }
    bool contains(const QString &key) const { return m_inflightOperations.contains(key); }
    void reserve(const QString &key) { m_inflightOperations.insert(key, nullptr); }
    // Frees the key; a read waiting to repeat under it no longer repeats.
    void release(const QString &key);
    void track(QNetworkReply *reply) { m_requests.insert(reply, {}); }
    void untrack(QNetworkReply *reply) { m_requests.remove(reply); }

    using Requests = QHash<QNetworkReply *, QString>;
    Requests pendingRequests() const { return m_requests; }
    void reset(const Requests &pending);
    void abortAll();
    void cancelSessionRecovery();
    void resetHistoryRetries();
    void invalidateHistory(bool task);
    void beginHistory(const QString &dialog, bool task, bool retry);
    // Account reset: waiting read retries are dropped without a reply. abortAll() (a replaced
    // session) settles them as stale instead of repeating them.
    void cancelReadRetries();

    // Schedules a delayed call; tests replace it to run retries without waiting.
    using RetryTimer = std::function<void(int delayMs, std::function<void()> callback)>;
    void setRetryTimer(RetryTimer timer) { m_retryTimer = std::move(timer); }

private:
    PortalSession &m_session;
    QNetworkAccessManager &m_network;
    const OperationCatalog &m_catalog;
    struct InflightRequest;
    // rawRequest with the credentials to use; replayed — the one repeat after invalid_csrf was made.
    QNetworkReply *sendRaw(const QUrl &url, const QByteArray &form, qsizetype limit, const RawOptions &options,
                           std::function<void(const RawResponse &)> handler, const Session &session, bool replayed);
    void send(QUrl url, QIODevice *body, const Headers &headers, const QString &operation,
              const QString &envelope, Handler onData, const QString &requestKey,
              const std::shared_ptr<Session> &candidate, bool includeResponseMeta,
              std::optional<RequestPolicy> policyOverride, int attempt);
    QByteArray formBody(const Fields &fields, const QByteArray &csrf) const;
    void failRequest(const std::shared_ptr<InflightRequest> &pending, OperationKind kind,
                     const QString &failedOperation, QString detail);
    bool scheduleReadRetry(const QString &key, const std::shared_ptr<InflightRequest> &pending);
    void replayRead(const QString &key, const std::shared_ptr<InflightRequest> &pending);
    void settleStaleRead(const std::shared_ptr<InflightRequest> &pending);
    RetryTimer m_retryTimer;
    bool scheduleHistoryRetry(const QString &operation, quint64 revision, const std::shared_ptr<InflightRequest> &pending);
    QHash<QNetworkReply *, QString> m_requests;
    QNetworkReply *m_sessionRecoveryReply = nullptr;
    QMultiHash<QString, std::shared_ptr<InflightRequest>> m_inflightOperations;
    struct HistoryRetry {
        QString dialog;
        quint64 revision = 0;
        bool used = false;
    };
    HistoryRetry m_chatHistoryRetry;
    HistoryRetry m_taskHistoryRetry;
};

} // namespace bx
