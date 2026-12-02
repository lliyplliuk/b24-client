#include "cloud/portal_http.h"

#include "core/operation_catalog.h"
#include "core/origin_guard.h"
#include "core/tunables.h"
#include "signin/session_capture.h"
#include "signin/session_restore.h"

#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QTimer>
#include <QUrlQuery>
#include <algorithm>
#include <utility>

namespace bx {
namespace {

// Set on replies the client aborts on purpose; such requests are cancelled, never retried.
const char *const cancelledReply = "bx-cancelled";

void cancel(QNetworkReply *reply)
{
    reply->setProperty(cancelledReply, true);
    reply->abort();
}

// Transport failures worth repeating for a read; TLS and redirect failures will not heal.
bool networkFailure(QNetworkReply::NetworkError error)
{
    switch (error) {
    case QNetworkReply::ConnectionRefusedError:
    case QNetworkReply::RemoteHostClosedError:
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::TimeoutError:
    case QNetworkReply::OperationCanceledError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::UnknownNetworkError:
        return true;
    default:
        return false;
    }
}

const QByteArray formContentType = "application/x-www-form-urlencoded; charset=UTF-8";

constexpr int readRetryCount = static_cast<int>(std::size(tunables::kReadRetryDelaysMs));

bool safeHeader(const QByteArray &header)
{
    return !header.isEmpty() && header.size() < 16384
        && std::none_of(header.cbegin(), header.cend(), [](char character) {
            const auto byte = static_cast<unsigned char>(character);
            return byte < 32 || byte == 127;
        });
}

// The code of an error of the portal: a name or a number.
QString errorCode(const QJsonValue &value)
{
    if (value.isString())
        return value.toString().trimmed();
    if (value.isDouble())
        return QString::number(value.toInteger());
    return {};
}

// The portal refuses an action with HTTP 200 and names the reason in the body. That text is the real
// cause of the refusal; without it the caller gets the general text of an unexpected answer.
QString portalErrorText(const QJsonObject &object)
{
    QString text;
    QString code;
    const auto errors = object.value(QStringLiteral("errors")).toArray();
    if (!errors.isEmpty()) {
        const auto first = errors.first();
        if (first.isObject()) {
            const auto entry = first.toObject();
            text = entry.value(QStringLiteral("message")).toString().trimmed();
            if (text.isEmpty())
                text = entry.value(QStringLiteral("description")).toString().trimmed();
            code = errorCode(entry.value(QStringLiteral("code")));
        } else {
            text = first.toString().trimmed();
        }
    }
    if (text.isEmpty()) {
        text = object.value(QStringLiteral("error_description")).toString().trimmed();
        if (text.isEmpty()) {
            const auto error = object.value(QStringLiteral("error"));
            if (error.isString()) {
                text = error.toString().trimmed();
            } else if (error.isObject()) {
                const auto entry = error.toObject();
                text = entry.value(QStringLiteral("message")).toString().trimmed();
                if (text.isEmpty())
                    text = entry.value(QStringLiteral("description")).toString().trimmed();
                if (code.isEmpty())
                    code = errorCode(entry.value(QStringLiteral("code")));
            }
        }
    }
    if (text.isEmpty())
        return {};
    return code.isEmpty() ? text : QStringLiteral("%1 (код %2)").arg(text, code);
}

} // namespace

PortalHttp::PortalHttp(PortalSession &session, QNetworkAccessManager &network, const OperationCatalog &catalog,
                       QObject *parent)
    : QObject(parent), m_session(session), m_network(network), m_catalog(catalog),
      m_retryTimer([this](int delayMs, std::function<void()> callback) {
          QTimer::singleShot(delayMs, this, std::move(callback));
      })
{
}

void PortalHttp::ajax(const QString &action, Fields fields, const QString &operation, Handler handler,
                      const QString &requestKey)
{
    webRequest(actionUrl(action), fields, operation, QStringLiteral("data"), std::move(handler), requestKey);
}

QUrl PortalHttp::actionUrl(const QString &action) const
{
    QUrl url = OriginGuard(m_session.currentSession().origin).resolve(QStringLiteral("/bitrix/services/main/ajax.php"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("action"), action);
    url.setQuery(query);
    return url;
}

void PortalHttp::ajaxJson(const QString &action, const QJsonObject &body, const QString &operation,
                          Handler handler, const QString &requestKey)
{
    ajaxJson(actionUrl(action), body, operation, std::move(handler), requestKey);
}

void PortalHttp::ajaxJson(QUrl url, const QJsonObject &body, const QString &operation,
                          Handler handler, const QString &requestKey)
{
    auto *buffer = new QBuffer;
    buffer->setData(QJsonDocument(body).toJson(QJsonDocument::Compact));
    buffer->open(QIODevice::ReadOnly);
    webRequestRaw(std::move(url), buffer, {{"Content-Type", "application/json"}}, operation,
                  QStringLiteral("data"), std::move(handler), requestKey);
}

void PortalHttp::componentAction(const QString &component, const QString &action, const Fields &fields,
                                 const QString &operation, Handler handler, const QString &requestKey)
{
    QUrl url = OriginGuard(m_session.currentSession().origin).resolve(QStringLiteral("/bitrix/services/main/ajax.php"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("mode"), QStringLiteral("class"));
    query.addQueryItem(QStringLiteral("c"), component);
    query.addQueryItem(QStringLiteral("action"), action);
    url.setQuery(query);
    webRequest(url, fields, operation, QStringLiteral("data"), std::move(handler), requestKey);
}

void PortalHttp::restBatch(const BatchCommands &commands, const QString &operation, Handler handler,
                           const QString &requestKey)
{
    Fields fields{{QStringLiteral("halt"), QStringLiteral("0")}};
    for (const auto &[name, command] : commands)
        fields.append({QStringLiteral("cmd[%1]").arg(name), command});
    const auto url = OriginGuard(m_session.currentSession().origin).resolve(QStringLiteral("/rest/batch.json"));
    webRequest(url, fields, operation, QStringLiteral("result"), std::move(handler), requestKey);
}

QNetworkRequest PortalHttp::rawNetworkRequest(const QUrl &portal, const QUrl &url, const QByteArray &cookie,
                                              bool allowLoopback,
                                              const std::function<bool(const QUrl &)> &publicAllowed)
{
    const bool publicDownload = publicAllowed && url.scheme() == u"https" && url.userInfo().isEmpty()
        && !url.hasFragment() && publicAllowed(url);
    if (!publicDownload && (!OriginGuard(portal).isSameOrigin(url) || !url.userInfo().isEmpty() || url.hasFragment()
        || (url.scheme() != u"https" && !(allowLoopback && OriginGuard::isLoopback(url)))))
        return {};

    QNetworkRequest request(url);
    usePortalTransport(request);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    if (!publicDownload)
        request.setRawHeader("Cookie", cookie);
    request.setTransferTimeout(12000);
    return request;
}

QNetworkReply *PortalHttp::rawRequest(const QUrl &url, const QByteArray &form, qsizetype limit,
                                      const RawOptions &options, std::function<void(const RawResponse &)> handler)
{
    return sendRaw(url, form, limit, options, std::move(handler), m_session.currentSession(), false);
}

namespace {

// The token of a raw POST lives in `sessid` of the form or of the address (timeman); a replay after
// invalid_csrf carries the token the portal named in both places where the request had one.
QByteArray withSessid(const QByteArray &form, const QByteArray &token)
{
    auto parts = form.split('&');
    for (auto &part : parts) {
        if (part.startsWith("sessid="))
            part = "sessid=" + QUrl::toPercentEncoding(QString::fromLatin1(token));
    }
    return parts.join('&');
}

QUrl withSessid(QUrl url, const QByteArray &token)
{
    QUrlQuery query(url);
    if (!query.hasQueryItem(QStringLiteral("sessid")))
        return url;
    query.removeAllQueryItems(QStringLiteral("sessid"));
    query.addQueryItem(QStringLiteral("sessid"), QString::fromLatin1(token));
    url.setQuery(query);
    return url;
}

} // namespace

QNetworkReply *PortalHttp::sendRaw(const QUrl &url, const QByteArray &form, qsizetype limit, const RawOptions &options,
                                   std::function<void(const RawResponse &)> handler, const Session &session,
                                   bool replayed)
{
    if (!m_session.started() || m_session.authExpired() || !session.isValid() || atCapacity()
        || session.cookie.contains('\r') || session.cookie.contains('\n'))
        return nullptr;

    auto request = rawNetworkRequest(session.origin, url, session.cookie, m_session.allowLoopback(),
                                     form.isEmpty() ? options.publicAllowed : nullptr);
    if (request.url().isEmpty())
        return nullptr;
    if (!form.isEmpty()) {
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded; charset=UTF-8");
        request.setRawHeader("Accept", "application/json");
        request.setRawHeader("X-Requested-With", "XMLHttpRequest");
        request.setRawHeader("BX-Ajax", "true");
        request.setRawHeader("Origin", session.origin.toEncoded(QUrl::RemovePath));
        request.setRawHeader("Referer", options.referer.toEncoded());
        // The same token header the ajax requests carry (send()).
        if (safeHeader(session.csrf))
            request.setRawHeader("X-Bitrix-Csrf-Token", session.csrf);
    }

    auto *reply = form.isEmpty() ? m_network.get(request) : m_network.post(request, form);
    track(reply);
    reply->setReadBufferSize(limit + 1);
    QTimer::singleShot(15000, reply, [reply] {
        if (!reply->isFinished())
            reply->abort();
    });
    connect(reply, &QIODevice::readyRead, this, [reply, limit] {
        if (reply->bytesAvailable() > limit)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, url, form, limit, options, replayed, revision = m_session.sessionRevision(),
             scope = m_session.accountScopeRevision(), handler = std::move(handler)] {
        untrack(reply);
        reply->deleteLater();
        m_session.scheduleRefresh();
        if (!m_session.started() || scope != m_session.accountScopeRevision() || !handler)
            return;
        RawResponse response;
        response.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        response.failed = reply->error() != QNetworkReply::NoError || reply->bytesAvailable() > limit;
        response.contentType = reply->rawHeader("Content-Type");
        response.contentDisposition = reply->rawHeader("Content-Disposition");
        // A refusal with HTTP 403 is an error reply whose body still names the new token.
        const auto body = reply->bytesAvailable() <= limit ? reply->readAll() : QByteArray();
        if (!response.failed)
            response.body = body;
        if (!form.isEmpty() && !replayed && revision == m_session.sessionRevision()) {
            // invalid_csrf: the portal refused the token before doing anything. As on the ajax path the
            // session takes the token it named (refreshCsrf), and this POST goes once more with it.
            auto retry = signin::csrfRetrySession(m_session.currentSession(), *reply,
                                                  QJsonDocument::fromJson(body).object());
            if (retry.isValid()) {
                m_session.refreshCsrf(retry, revision);
                if (sendRaw(withSessid(url, retry.csrf), withSessid(form, retry.csrf), limit, options, handler,
                            retry, true))
                    return;
            }
        }
        handler(response);
    });
    return reply;
}

void PortalHttp::fetchPortalHtml(const QUrl &url, std::function<void(QString)> handler)
{
    const auto &credentials = m_session.currentSession();
    if (!m_session.started() || m_session.authExpired() || !sessionUsable(credentials, m_session.allowLoopback())
        || !OriginGuard(credentials.origin).isSameOrigin(url) || !url.userInfo().isEmpty() || url.hasFragment()
        || atCapacity()) {
        handler({});
        return;
    }
    QNetworkRequest request(url);
    usePortalTransport(request);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    request.setRawHeader("Cookie", credentials.cookie);
    request.setRawHeader("Accept", "text/html");
    request.setTransferTimeout(8000);
    auto *reply = m_network.get(request);
    track(reply);
    reply->setReadBufferSize(maxResponse + 1);
    QTimer::singleShot(8000, reply, [reply] {
        if (!reply->isFinished())
            reply->abort();
    });
    connect(reply, &QIODevice::readyRead, this, [reply] {
        if (reply->bytesAvailable() > maxResponse)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, scope = m_session.accountScopeRevision(), handler = std::move(handler)] {
        untrack(reply);
        reply->deleteLater();
        if (!m_session.started() || scope != m_session.accountScopeRevision())
            return;
        m_session.scheduleRefresh();
        const auto contentType = reply->rawHeader("Content-Type").split(';').first().trimmed().toLower();
        if (reply->error() != QNetworkReply::NoError
            || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200
            || contentType != "text/html" || reply->bytesAvailable() > maxResponse) {
            handler({});
            return;
        }
        handler(QString::fromUtf8(reply->readAll()));
    });
}

void PortalHttp::usePortalTransport(QNetworkRequest &request)
{
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
}

bool PortalHttp::sessionUsable(const Session &session, bool allowLoopback)
{
    if (!session.isValid() || !session.origin.userInfo().isEmpty()
        || !safeHeader(session.cookie) || !safeHeader(session.csrf))
        return false;
    return session.origin.scheme() == QLatin1String("https")
        || (allowLoopback && OriginGuard::isLoopback(session.origin)
            && session.origin.scheme() == QLatin1String("http"));
}

void PortalHttp::webRequest(QUrl url, const Fields &fields, const QString &operation,
                            const QString &envelope, Handler onData, const QString &requestKey,
                            const std::shared_ptr<Session> &candidate, bool includeResponseMeta,
                            std::optional<RequestPolicy> policyOverride)
{
    auto *buffer = new QBuffer;
    buffer->setData(formBody(fields, candidate ? candidate->csrf : m_session.currentSession().csrf));
    buffer->open(QIODevice::ReadOnly);
    send(std::move(url), buffer, {{"Content-Type", formContentType}}, operation, envelope, std::move(onData),
         requestKey, candidate, includeResponseMeta, policyOverride, 0);
}

QByteArray PortalHttp::formBody(const Fields &fields, const QByteArray &csrf) const
{
    QByteArray encoded;
    const auto appendField = [&encoded](const QString &key, const QString &value) {
        if (!encoded.isEmpty())
            encoded += '&';
        encoded += QUrl::toPercentEncoding(key);
        encoded += '=';
        encoded += QUrl::toPercentEncoding(value);
    };
    appendField(QStringLiteral("sessid"), QString::fromLatin1(csrf));
    for (const auto &field : fields)
        appendField(field.first, field.second);
    return encoded;
}

QString PortalHttp::scopedRequestKey(const QString &operation, RequestPolicy policy, const QString &requestKey) const
{
    if (policy == RequestPolicy::AccountScoped)
        return operation + QLatin1Char(':') + QString::number(m_session.accountScopeRevision());
    return requestKey.isEmpty() ? operation : requestKey;
}

struct PortalHttp::InflightRequest {
    QUrl url;
    Headers headers;
    std::optional<QByteArray> bufferedBody;
    QString operation;
    RequestPolicy policy;
    QString envelope;
    quint64 scope;
    quint64 revision;
    std::shared_ptr<Session> candidate;
    bool includeResponseMeta;
    QList<Handler> handlers;
    int attempt;
    bool waitingForHistoryRetry = false;
    bool waitingForReadRetry = false;

    void notify(PortalHttp *http, const QJsonValue &value, const QString &error = {}) const
    {
        QPointer<PortalHttp> alive(http);
        for (const auto &handler : handlers) {
            if (!alive || !http->m_session.started() || scope != http->m_session.accountScopeRevision())
                return;
            if (error.isEmpty())
                handler.onData(value);
            else
                handler.reject(error, policy == RequestPolicy::Optional);
        }
    }
};

void PortalHttp::webRequestRaw(QUrl url, QIODevice *body, const Headers &headers,
                               const QString &operation, const QString &envelope, Handler onData,
                               const QString &requestKey, const std::shared_ptr<Session> &candidate,
                               bool includeResponseMeta, std::optional<RequestPolicy> policyOverride)
{
    send(std::move(url), body, headers, operation, envelope, std::move(onData), requestKey, candidate,
         includeResponseMeta, policyOverride, 0);
}

void PortalHttp::send(QUrl url, QIODevice *body, const Headers &headers, const QString &operation,
                      const QString &envelope, Handler onData, const QString &requestKey,
                      const std::shared_ptr<Session> &candidate, bool includeResponseMeta,
                      std::optional<RequestPolicy> policyOverride, int attempt)
{
    std::unique_ptr<QIODevice> ownedBody(body);
    const auto accountScope = m_session.accountScopeRevision();
    const auto parsed = m_catalog.parse(operation);
    const auto kind = parsed.kind;
    const auto *spec = parsed.spec;
    const auto policy = policyOverride.value_or(spec ? spec->policy : RequestPolicy::Required);
    const auto key = scopedRequestKey(operation, policy, requestKey);
    const bool historySnapshot = policy == RequestPolicy::HistorySnapshot;
    const bool latestHistory = historySnapshot || policy == RequestPolicy::HistoryRead;
    const auto historyRevision = (latestHistory && parseOperation(key).kind == OperationKind::TaskMessages
        ? m_taskHistoryRetry : m_chatHistoryRetry).revision;
    const auto failedOperation = latestHistory ? key : operation;
    const auto rejectRequest = [&](const QString &reason) {
        const bool optional = policy == RequestPolicy::Optional;
        QPointer<PortalHttp> alive(this);
        const auto detail = optional && onData.accepts ? onData.invalidMessage : reason;
        if (!optional || onData.accepts)
            m_session.portalRequestFailed(failedOperation, detail);
        if (alive && accountScope == m_session.accountScopeRevision())
            onData.reject(detail, optional);
    };
    auto *buffer = qobject_cast<QBuffer *>(body);
    const auto revision = m_session.sessionRevision();
    if (m_inflightOperations.contains(key)) {
        const auto pending = m_inflightOperations.value(key);
        if (buffer && pending && spec && spec->shared && pending->scope == accountScope
            && pending->revision == revision && pending->policy == policy && pending->candidate == candidate
            && pending->operation == operation && pending->url == url && pending->headers == headers && pending->bufferedBody
            && *pending->bufferedBody == buffer->data() && pending->envelope == envelope
            && pending->includeResponseMeta == includeResponseMeta)
            pending->handlers.append(std::move(onData));
        return;
    }
    const auto &credentials = candidate ? *candidate : m_session.currentSession();
    if (m_session.authExpired() && !candidate) {
        rejectRequest(QStringLiteral("Вход в портал истёк. Обновите подключение."));
        return;
    }
    if (!sessionUsable(credentials, m_session.allowLoopback()) || credentials.origin != m_session.currentSession().origin
        || !url.userInfo().isEmpty() || url.hasFragment() || !OriginGuard(m_session.currentSession().origin).isSameOrigin(url)) {
        rejectRequest(QStringLiteral("Импортируйте действующую веб-сессию портала"));
        return;
    }
    if (atCapacity()) {
        rejectRequest(QStringLiteral("Дождитесь завершения текущих запросов"));
        if (kind == OperationKind::Push)
            m_session.reconnectPortal();
        return;
    }
    if (!body || !body->isReadable()) {
        rejectRequest(QStringLiteral("Не удалось прочитать данные запроса"));
        return;
    }
    QNetworkRequest request(url);
    usePortalTransport(request);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    bool upload = false;
    for (const auto &[name, value] : headers) {
        const auto normalized = name.toLower();
        if ((normalized != "content-type" && normalized != "content-range"
             && !normalized.startsWith("x-upload-")) || !safeHeader(value)) {
            rejectRequest(QStringLiteral("Некорректные параметры запроса"));
            return;
        }
        upload = upload || normalized == "x-upload-content-name";
        request.setRawHeader(name, value);
    }
    request.setTransferTimeout(upload ? 60000 : 12000);
    request.setRawHeader("Cookie", credentials.cookie);
    request.setRawHeader("X-Bitrix-Csrf-Token", credentials.csrf);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("X-Requested-With", "XMLHttpRequest");
    request.setRawHeader("BX-Ajax", "true");
    const auto online = OriginGuard(m_session.currentSession().origin).resolve(QStringLiteral("/online/"));
    request.setRawHeader("Origin", online.toEncoded(QUrl::RemovePath));
    request.setRawHeader("Referer", online.toEncoded());

    auto *reply = m_network.post(request, body);
    ownedBody.release()->setParent(reply);
    m_requests.insert(reply, key);
    auto pending = std::make_shared<InflightRequest>(InflightRequest{
        url, headers, buffer ? std::optional<QByteArray>(buffer->data()) : std::nullopt, operation, policy, envelope,
        accountScope, revision, candidate, includeResponseMeta, {std::move(onData)}, attempt});
    m_inflightOperations.insert(key, pending);
    if (kind == OperationKind::SessionRecovery)
        m_sessionRecoveryReply = reply;
    reply->setReadBufferSize(maxResponse + 1);
    auto *deadline = new QTimer(reply);
    deadline->setSingleShot(true);
    connect(deadline, &QTimer::timeout, reply, &QNetworkReply::abort); // a timeout, not a cancellation
    deadline->start(upload ? 300000 : 15000);
    connect(reply, &QIODevice::readyRead, this, [reply] {
        if (reply->bytesAvailable() > maxResponse)
            cancel(reply);
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, operation, parsed, kind, spec, policy, key, envelope, revision, candidate, historySnapshot, latestHistory, historyRevision, failedOperation,
             accountScope, includeResponseMeta, pending] {
        m_requests.remove(reply);
        reply->deleteLater();
        if (kind == OperationKind::SessionRecovery) {
            if (m_sessionRecoveryReply != reply)
                return;
            m_sessionRecoveryReply = nullptr;
        }
        m_inflightOperations.remove(key, pending);
        if (!m_session.started())
            return;
        if (accountScope != m_session.accountScopeRevision()) {
            // These operations leave controls busy until they receive a terminal signal.
            if (key == operation && policy == RequestPolicy::NotifyAccountChange)
                m_session.portalRequestFailed(operation, QStringLiteral("Аккаунт изменился. Результат запроса не подтверждён."));
            return;
        }
        m_session.scheduleRefresh();
        if (!m_session.isCurrentResponse(parsed, key))
            return;

        const QPointer<PortalHttp> alive(this);
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool redirect = status >= 300 && status < 400;
        const bool complete = reply->isOpen() && reply->bytesAvailable() <= maxResponse && !redirect;
        const auto document = complete ? QJsonDocument::fromJson(reply->readAll()) : QJsonDocument();
        const auto object = document.object();
        const auto location = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        const bool denied = signin::isAuthorizationRejection(status, object, reply->url(), location);
        // Chat creation also accepts a top-level result when no AJAX status or data is present.
        const auto ajaxStatus = object.value(QStringLiteral("status"));
        const bool bareCreateResult = kind == OperationKind::CreateChat && envelope == QLatin1String("data")
            && ajaxStatus.isUndefined() && !object.contains(envelope) && object.contains(QStringLiteral("result"));
        const auto result = object.value(bareCreateResult ? QStringLiteral("result") : envelope);
        const auto errors = object.value(QStringLiteral("errors"));
        const bool ajaxRejected = envelope == QLatin1String("data")
            && ((!bareCreateResult && ajaxStatus != QLatin1String("success"))
                || (!errors.isUndefined() && !errors.isNull() && (!errors.isArray() || !errors.toArray().isEmpty())));
        const bool failed = reply->error() != QNetworkReply::NoError || redirect || !document.isObject()
            || object.contains(QStringLiteral("error")) || ajaxRejected || result.isUndefined();

        if (failed) {
            const auto error = reply->error();
            const bool transientConnection = status == 0
                && (error == QNetworkReply::TimeoutError || error == QNetworkReply::OperationCanceledError
                    || error == QNetworkReply::RemoteHostClosedError || error == QNetworkReply::TemporaryNetworkFailureError
                    || error == QNetworkReply::ConnectionRefusedError || error == QNetworkReply::NetworkSessionFailedError);
            const bool temporary = transientConnection || (status >= 500 && status < 600);
            if (historySnapshot && !denied && !m_session.authExpired()
                && (temporary || (status >= 200 && status < 300))) {
                // The separate message list can still be usable if the full chat snapshot fails.
                pending->notify(this, {});
                return;
            }
            if (latestHistory && !denied && temporary && scheduleHistoryRetry(key, historyRevision, pending))
                return;
            if (kind == OperationKind::CsrfRefresh) {
                if (denied && revision == m_session.sessionRevision())
                    m_session.rejectSession();
                return;
            }
            const bool cancelled = reply->property(cancelledReply).toBool();
            const bool repeatable = (status >= 500 && status < 600)
                || (networkFailure(error) && !cancelled && (status == 0 || (status >= 200 && status < 300)));
            if (spec && spec->access == OperationAccess::Read && repeatable && !denied && !latestHistory
                && !candidate && !m_session.authExpired() && scheduleReadRetry(key, pending))
                return;
            // Some optional endpoints may deny access while the main routes are still usable.
            const bool lookup = policy == RequestPolicy::Optional;
            bool refreshing = false;
            if (denied && (!lookup || kind == OperationKind::SessionKeepalive)
                && !candidate && revision == m_session.sessionRevision()) {
                auto retry = signin::csrfRetrySession(m_session.currentSession(), *reply, object);
                refreshing = retry.isValid() && m_session.refreshCsrf(std::move(retry), revision);
                if (!refreshing) {
                    if (kind == OperationKind::SessionKeepalive) {
                        m_session.rejectSession();
                    } else {
                        m_session.confirmPortalSession(revision);
                        refreshing = true;
                    }
                }
            }
            QString detail;
            if (refreshing)
                detail = QStringLiteral("Клиент проверяет вход в портал. Повторите действие после проверки");
            else if (denied && revision != m_session.sessionRevision() && !m_session.authExpired())
                detail = QStringLiteral("Параметры входа обновлены. Повторите действие");
            else if (denied)
                detail = QStringLiteral("Действие требует новой веб-сессии портала");
            else if (status == 403)
                detail = QStringLiteral("Портал запретил действие");
            else if (status >= 200 && status < 300) {
                // The portal refuses an action with HTTP 200 and names the reason in the body.
                const auto portalText = portalErrorText(object);
                detail = portalText.isEmpty()
                    ? QStringLiteral("Портал отклонил действие или вернул другой формат (HTTP %1)").arg(status)
                    : portalText;
            } else if (status > 0)
                detail = QStringLiteral("Портал отклонил действие или вернул другой формат (HTTP %1)").arg(status);
            else
                detail = QStringLiteral("Ошибка сети или истекло время ожидания");
            if (spec)
                detail += spec->hint();
            failRequest(pending, kind, failedOperation, std::move(detail));
            return;
        }
        if (candidate) {
            *candidate = signin::updatedSession(*candidate, *reply);
        } else if (revision == m_session.sessionRevision()) {
            m_session.applyRenewedSession(signin::updatedSession(m_session.currentSession(), *reply));
        }
        if (!alive || !m_session.started() || accountScope != m_session.accountScopeRevision())
            return;
        const auto value = includeResponseMeta ? QJsonValue(object) : result;
        const auto &first = pending->handlers.first();
        if (first.accepts && !first.accepts(value)) {
            m_session.portalRequestFailed(failedOperation, first.invalidMessage);
            if (alive)
                pending->notify(this, {}, first.invalidMessage);
            return;
        }
        pending->notify(this, value);
    });
}

void PortalHttp::failRequest(const std::shared_ptr<InflightRequest> &pending, OperationKind kind,
                             const QString &failedOperation, QString detail)
{
    const QPointer<PortalHttp> alive(this);
    const bool lookup = pending->policy == RequestPolicy::Optional;
    const auto &first = pending->handlers.first();
    if (lookup && first.accepts)
        detail = first.invalidMessage;
    if (!lookup || first.accepts)
        m_session.portalRequestFailed(failedOperation, detail);
    if (alive)
        pending->notify(this, {}, detail);
    if (kind == OperationKind::Push && alive && !m_session.authExpired())
        m_session.reconnectPortal();
}

bool PortalHttp::scheduleReadRetry(const QString &key, const std::shared_ptr<InflightRequest> &pending)
{
    if (pending->attempt >= readRetryCount || !pending->bufferedBody)
        return false;
    // The key stays occupied: duplicates join or wait as they would for a request in flight.
    pending->waitingForReadRetry = true;
    m_inflightOperations.insert(key, pending);
    m_retryTimer(tunables::kReadRetryDelaysMs[pending->attempt], [alive = QPointer<PortalHttp>(this), key, pending] {
        if (alive)
            alive->replayRead(key, pending);
    });
    return true;
}

void PortalHttp::replayRead(const QString &key, const std::shared_ptr<InflightRequest> &pending)
{
    if (!pending->waitingForReadRetry)
        return; // cancelled with the account
    pending->waitingForReadRetry = false;
    m_inflightOperations.remove(key, pending);
    if (!m_session.started() || pending->scope != m_session.accountScopeRevision()
        || !m_session.isCurrentResponse(m_catalog.parse(pending->operation), key)) {
        settleStaleRead(pending);
        return;
    }
    auto body = *pending->bufferedBody;
    const bool form = std::any_of(pending->headers.cbegin(), pending->headers.cend(), [](const auto &header) {
        return header.first.toLower() == "content-type" && header.second == formContentType;
    });
    if (form) {
        // The session token may have been renewed while the read waited.
        QUrlQuery fields(QString::fromUtf8(body));
        fields.removeAllQueryItems(QStringLiteral("sessid"));
        body = formBody(fields.queryItems(QUrl::FullyDecoded), m_session.currentSession().csrf);
    }
    auto *buffer = new QBuffer;
    buffer->setData(body);
    buffer->open(QIODevice::ReadOnly);
    // The repeat validates with the first subscriber's check and answers every subscriber.
    const auto &first = pending->handlers.first();
    Handler relay([this, pending](QJsonValue result) { pending->notify(this, result); },
                  [this, pending](const QString &error) { pending->notify(this, {}, error); });
    relay.invalidMessage = first.invalidMessage;
    relay.accepts = first.accepts;
    send(pending->url, buffer, pending->headers, pending->operation, pending->envelope, std::move(relay), key,
         {}, pending->includeResponseMeta, pending->policy, pending->attempt + 1);
}

void PortalHttp::settleStaleRead(const std::shared_ptr<InflightRequest> &pending)
{
    // A newer view may have deferred its refresh while this key was occupied.
    if (m_session.started() && pending->scope == m_session.accountScopeRevision())
        m_session.scheduleRefresh();
    pending->notify(this, {}, QStringLiteral("Чтение больше не актуально"));
}

void PortalHttp::release(const QString &key)
{
    for (const auto &pending : m_inflightOperations.values(key)) {
        if (pending)
            pending->waitingForReadRetry = false;
    }
    m_inflightOperations.remove(key);
}

void PortalHttp::cancelReadRetries()
{
    m_inflightOperations.removeIf([](decltype(m_inflightOperations)::iterator it) {
        if (!it.value() || !it.value()->waitingForReadRetry)
            return false;
        it.value()->waitingForReadRetry = false;
        return true;
    });
}

void PortalHttp::resetHistoryRetries()
{
    // Waiting reads have no live reply for the account reset to abort.
    m_inflightOperations.removeIf([](decltype(m_inflightOperations)::iterator it) {
        return it.value() && it.value()->waitingForHistoryRetry;
    });
    m_chatHistoryRetry = {};
    m_taskHistoryRetry = {};
}

bool PortalHttp::scheduleHistoryRetry(const QString &operation, quint64 revision,
                                      const std::shared_ptr<InflightRequest> &pending)
{
    const auto parsed = parseOperation(operation);
    const bool task = parsed.kind == OperationKind::TaskMessages;
    const auto key = parsed.ids.value(0);
    auto &attempt = task ? m_taskHistoryRetry : m_chatHistoryRetry;
    const auto dialog = attempt.dialog;
    const auto scope = m_session.accountScopeRevision();
    const auto current = [this, task, key, dialog, revision, scope] {
        return m_session.started() && !m_session.authExpired() && scope == m_session.accountScopeRevision()
            && m_session.isCurrentHistory(task, key, dialog)
            && (task ? m_taskHistoryRetry : m_chatHistoryRetry).revision == revision;
    };
    if (attempt.used || !current())
        return false;
    attempt.used = true;
    pending->waitingForHistoryRetry = true;
    m_inflightOperations.insert(operation, pending);
    QTimer::singleShot(350, this, [this, key, dialog, task, current, operation, pending] {
        m_inflightOperations.remove(operation, pending);
        if (!current()) {
            // A newer view may have deferred its refresh while this key was occupied.
            if (pending->scope == m_session.accountScopeRevision())
                m_session.scheduleRefresh();
            pending->notify(this, {}, QStringLiteral("Чтение истории больше не актуально"));
            return;
        }
        if (pending->handlers.size() == 1) {
            m_session.retryHistory(key, dialog, task);
            return;
        }
        // Subscribers need the failed stage's response. A fresh chat snapshot could
        // contain messages inline and skip the message-list request they subscribed to.
        QUrlQuery form(QString::fromUtf8(*pending->bufferedBody));
        form.removeAllQueryItems(QStringLiteral("sessid"));
        Handler subscribers{
            [this, pending](QJsonValue result) { pending->notify(this, result); },
            [this, pending](const QString &error) { pending->notify(this, {}, error); }
        };
        // A replay must retain the effective policy of the request its subscribers joined.
        webRequest(pending->url, form.queryItems(QUrl::FullyDecoded), pending->operation,
                   pending->envelope, std::move(subscribers), operation, pending->candidate,
                   pending->includeResponseMeta, pending->policy);
    });
    return true;
}

void PortalHttp::cancelSessionRecovery()
{
    if (auto *reply = std::exchange(m_sessionRecoveryReply, nullptr)) {
        m_requests.remove(reply);
        m_inflightOperations.remove(operationKey(OperationKind::SessionRecovery));
        cancel(reply);
    }
}

void PortalHttp::abortAll()
{
    const auto pending = m_requests.keys();
    for (auto *reply : pending)
        cancel(reply);
    // A replaced session must not repeat reads that were signed for the old one.
    QList<std::shared_ptr<InflightRequest>> waiting;
    m_inflightOperations.removeIf([&waiting](decltype(m_inflightOperations)::iterator it) {
        if (!it.value() || !it.value()->waitingForReadRetry)
            return false;
        it.value()->waitingForReadRetry = false;
        waiting.append(it.value());
        return true;
    });
    const QPointer<PortalHttp> alive(this);
    for (const auto &read : std::as_const(waiting)) {
        if (!alive)
            return;
        settleStaleRead(read);
    }
}

void PortalHttp::reset(const Requests &pending)
{
    // abort() can synchronously notify consumers. Only cancel requests from before the reset.
    for (const auto &[reply, key] : pending.asKeyValueRange()) {
        // The pending clipboard upload owns the staged file, which a new upload may still open.
        // Its account-specific key allows the new request, and its stale response cannot advance the upload.
        if (m_session.started() && parseOperation(key).kind == OperationKind::ChatImageUpload)
            continue;
        if (m_requests.contains(reply))
            cancel(reply);
    }
}

void PortalHttp::invalidateHistory(bool task)
{
    ++(task ? m_taskHistoryRetry : m_chatHistoryRetry).revision;
}

void PortalHttp::beginHistory(const QString &dialog, bool task, bool retry)
{
    auto &attempt = task ? m_taskHistoryRetry : m_chatHistoryRetry;
    attempt.dialog = dialog;
    ++attempt.revision;
    attempt.used = retry;
}

} // namespace bx
