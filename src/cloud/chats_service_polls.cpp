#include "chats_service.h"
#include "cloud_rows.h"
#include "core/origin_guard.h"

#include <QNetworkReply>

namespace bx {

void ChatsService::requestMessagePoll(const QString &messageId)
{
    if (!cloud_rows::numericId(messageId).isEmpty())
        fetchPoll(messageId, {}, {});
}

void ChatsService::voteInMessage(const QString &messageId, const QString &questionId, const QString &answerId)
{
    if (cloud_rows::numericId(messageId) != messageId || messageId.isEmpty()
        || cloud_rows::numericId(questionId) != questionId || questionId.isEmpty()
        || cloud_rows::numericId(answerId) != answerId || answerId.isEmpty()) {
        emit failed(operationKey(OperationKind::MessageVote, messageId), QStringLiteral("Некорректный вариант опроса"));
        return;
    }
    fetchPoll(messageId, questionId, answerId);
}

void ChatsService::fetchPoll(const QString &messageId, const QString &questionId, const QString &answerId)
{
    const bool vote = !answerId.isEmpty();
    const auto readKey = operationKey(OperationKind::MessagePoll, messageId);
    const auto voteKey = operationKey(OperationKind::MessageVote, messageId);
    const auto waitingKey = m_portalHttp.scopedRequestKey(readKey, RequestPolicy::AccountScoped);
    if (!m_session.started() || m_portalHttp.contains(voteKey)
        || (!vote && (m_portalHttp.contains(readKey) || m_portalHttp.contains(waitingKey))))
        return;

    if (!vote && m_portalHttp.atCapacity()) {
        // Multiple history rows may need details in the same event. Keep their keys
        // distinct and submit them when the existing transport has a free slot.
        const auto pending = m_portalHttp.pendingRequests();
        m_portalHttp.reserve(waitingKey);
        connect(pending.constBegin().key(), &QNetworkReply::finished, this,
                [this, messageId, waitingKey, scope = m_session.accountScopeRevision()] {
            // A deferred read has no reply of its own for PortalHttp::reset() to abort.
            m_portalHttp.release(waitingKey);
            if (scope != m_session.accountScopeRevision())
                return;
            if (!m_supersededPollReads.remove(messageId))
                requestMessagePoll(messageId);
        }, Qt::QueuedConnection);
        return;
    }
    const auto operation = vote ? voteKey : readKey;
    Fields fields{{QStringLiteral("moduleId"), QStringLiteral("im")},
                  {QStringLiteral("entityType"), QStringLiteral("Bitrix\\Vote\\Attachment\\ImMessageConnector")},
                  {QStringLiteral("entityId"), messageId}};
    if (vote)
        fields.append({QStringLiteral("ballot[%1][]").arg(questionId), answerId});
    const auto path = vote ? QStringLiteral("/rest/vote.AttachedVote.vote.json")
                           : QStringLiteral("/rest/vote.AttachedVote.get.json");
    m_portalHttp.webRequest(OriginGuard(m_session.portalOrigin()).resolve(path), fields, operation,
                            QStringLiteral("result"), PortalHttp::Handler{[this, messageId, operation, vote, readKey, waitingKey](const QJsonValue &result) {
        if (!vote && m_supersededPollReads.remove(messageId))
            return;
        const auto attach = result.toObject().value(QStringLiteral("attach")).toObject();
        const auto entity = cloud_rows::field(attach, {"entityId"});
        auto poll = cloud_rows::messagePoll(attach);
        if (!poll || poll->options.isEmpty() || (!entity.isEmpty() && entity != messageId)) {
            if (vote)
                emit failed(operation, QStringLiteral("Портал не подтвердил голосование"));
            emit messagePollUnavailable(messageId);
            return;
        }
        if (vote && (m_portalHttp.contains(readKey) || m_portalHttp.contains(waitingKey)))
            m_supersededPollReads.insert(messageId);
        poll->needsDetails = false;
        emit messagePollUpdated(messageId, *poll);
    }, [this, messageId, vote](const QString &) {
        if (vote || !m_supersededPollReads.remove(messageId))
            emit messagePollUnavailable(messageId);
    }});
}

} // namespace bx
