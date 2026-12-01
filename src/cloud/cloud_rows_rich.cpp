#include "cloud/cloud_rows.h"

#include "core/message_markup.h"

#include <QJsonArray>
#include <QUrl>
#include <algorithm>

namespace bx::cloud_rows {
namespace {

QJsonArray orderedRows(const QJsonValue &value)
{
    if (value.isArray())
        return value.toArray();
    const auto indexed = value.toObject();
    QVector<QJsonObject> rows;
    for (auto it = indexed.begin(); it != indexed.end(); ++it)
        rows.append(it.value().toObject());
    std::stable_sort(rows.begin(), rows.end(), [](const auto &left, const auto &right) {
        const auto first = field(left, {"C_SORT"}).toInt();
        const auto second = field(right, {"C_SORT"}).toInt();
        if (first != second)
            return first < second;
        return field(left, {"ID", "id"}).toLongLong() < field(right, {"ID", "id"}).toLongLong();
    });
    QJsonArray result;
    for (const auto &row : rows)
        result.append(row);
    return result;
}

bool hasPayload(const QJsonValue &value)
{
    if (value.isArray())
        return !value.toArray().isEmpty();
    if (value.isObject())
        return !value.toObject().isEmpty();
    return !string(value).isEmpty();
}

// --- link preview cards -----------------------------------------------------
// The portal renders a link from the text of a message as a card: ATTACH → BLOCKS with
// LINK / RICH_LINK / GRID / IMAGE / MESSAGE / USER blocks (Bitrix24 REST, ATTACH block
// collection). The card repeats the link of the text, so it must not make the message
// "unsupported"; a card of an unknown shape still does.

bool previewBlockType(const QString &type)
{
    return type == QLatin1String("LINK") || type == QLatin1String("RICH_LINK")
        || type == QLatin1String("GRID") || type == QLatin1String("DELIMITER")
        || type == QLatin1String("IMAGE") || type == QLatin1String("MESSAGE")
        || type == QLatin1String("USER");
}

bool previewMetadataKey(const QString &key)
{
    return key == QLatin1String("ID") || key == QLatin1String("COLOR")
        || key == QLatin1String("COLOR_TOKEN");
}

QString blockLink(const QJsonObject &object)
{
    for (const char *key : {"LINK", "link", "URL", "url"}) {
        const auto value = object.value(QLatin1String(key));
        if (!value.isString())
            continue;
        const auto text = value.toString().trimmed();
        if (!text.isEmpty())
            return text;
    }
    return {};
}

QStringList textUrls(const QString &text)
{
    return markup::messageWebLinks(text);
}

// The link of a card or of the text, resolved: a relative address belongs to the portal,
// an absolute one speaks for itself.
QUrl resolvedLink(const QString &address, const QUrl &portal)
{
    const QUrl url(address, QUrl::StrictMode);
    if (!url.isValid() || !url.userInfo().isEmpty())
        return {};
    if (!url.isRelative())
        return url;
    // A relative link without a known host of the portal cannot be compared with anything.
    if (!portal.isValid() || portal.host().isEmpty())
        return {};
    const auto resolved = portal.resolved(url);
    return resolved.isValid() && resolved.userInfo().isEmpty() ? resolved : QUrl();
}

// Two links are the same when the scheme and the host (both without case), the port (the
// default one is no port), the path and the query match.
QString linkFingerprint(const QUrl &url)
{
    const auto adjusted = url.adjusted(QUrl::NormalizePathSegments | QUrl::StripTrailingSlash
                                        | QUrl::RemoveFragment);
    const auto scheme = adjusted.scheme().toLower();
    auto fingerprint = scheme + QLatin1String("://") + adjusted.host().toLower();
    const auto port = adjusted.port();
    if (port > 0 && !((scheme == QLatin1String("https") && port == 443)
        || (scheme == QLatin1String("http") && port == 80)))
        fingerprint += QLatin1Char(':') + QString::number(port);
    fingerprint += adjusted.path();
    const auto query = adjusted.query(QUrl::FullyEncoded);
    if (!query.isEmpty())
        fingerprint += QLatin1Char('?') + query;
    return fingerprint;
}

void collectTypeLinks(const QString &type, const QJsonValue &value, QStringList &links)
{
    if (type == QLatin1String("MESSAGE")) {
        // The card may repeat the link as plain text.
        if (value.isString()) {
            links.append(textUrls(value.toString()));
            return;
        }
        for (const auto &item : value.toArray()) {
            const auto object = item.toObject();
            for (const char *key : {"MESSAGE", "message", "text"}) {
                const auto text = object.value(QLatin1String(key));
                if (text.isString())
                    links.append(textUrls(text.toString()));
            }
        }
        return;
    }
    if (type == QLatin1String("GRID")) {
        for (const auto &item : value.toArray()) {
            const auto link = blockLink(item.toObject());
            if (!link.isEmpty())
                links.append(link);
        }
        return;
    }
    if (type == QLatin1String("IMAGE"))
        return; // The image link points to a picture, not to the page of the message.
    const auto append = [&](const QJsonValue &item) {
        const auto link = blockLink(item.toObject());
        if (!link.isEmpty())
            links.append(link);
    };
    if (value.isArray()) {
        for (const auto &item : value.toArray())
            append(item);
    } else {
        append(value);
    }
}

void collectBlockLinks(const QJsonValue &value, QStringList &links, bool &known)
{
    if (value.isArray()) {
        for (const auto &item : value.toArray())
            collectBlockLinks(item, links, known);
        return;
    }
    if (!value.isObject()) {
        known = false;
        return;
    }
    const auto object = value.toObject();
    const auto blocks = oneOf(object, {"BLOCKS", "blocks"});
    if (!blocks.isUndefined()) {
        collectBlockLinks(blocks, links, known);
        return;
    }
    bool handled = false;
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (previewMetadataKey(it.key()))
            continue;
        if (!previewBlockType(it.key())) {
            known = false;
            continue;
        }
        handled = true;
        collectTypeLinks(it.key(), it.value(), links);
    }
    if (!handled)
        known = false;
}

// The attachment is a preview of links that are already in the text of the message: every
// block is a known preview block, the card carries links, and every one of them is in the
// text. A relative link of the card belongs to the portal, so it needs a known portal.
bool isLinkPreviewOf(const QJsonValue &attach, const QString &text, const QUrl &portal)
{
    QStringList addresses;
    bool known = true;
    collectBlockLinks(attach, addresses, known);
    if (!known || addresses.isEmpty())
        return false;
    QStringList candidates;
    for (const auto &candidate : textUrls(text)) {
        const auto url = resolvedLink(candidate, portal);
        if (!url.isEmpty())
            candidates.append(linkFingerprint(url));
    }
    if (candidates.isEmpty())
        return false;
    for (const auto &address : addresses) {
        const auto url = resolvedLink(address, portal);
        if (url.isEmpty() || !candidates.contains(linkFingerprint(url)))
            return false;
    }
    return true;
}

QString stickerUri(const QJsonObject &ref, const QJsonArray &stickers)
{
    if (const auto uri = field(ref, {"uri", "url", "URI", "URL"}); !uri.isEmpty())
        return uri;
    const auto id = field(ref, {"id", "stickerId", "ID", "STICKER_ID"});
    const auto pack = field(ref, {"packId", "PACK_ID"});
    const auto packType = field(ref, {"packType", "PACK_TYPE"});
    if (id.isEmpty() || pack.isEmpty() || packType.isEmpty())
        return {};
    for (const auto &value : stickers) {
        const auto row = value.toObject();
        if (field(row, {"id"}) == id && field(row, {"packId"}) == pack && field(row, {"packType"}) == packType)
            return field(row, {"uri"});
    }
    return {};
}

} // namespace

std::optional<MessagePoll> messagePoll(const QJsonObject &attach)
{
    auto questions = orderedRows(oneOf(attach, {"QUESTIONS", "questions"}));
    if (questions.isEmpty())
        questions.append(attach);
    const auto first = questions.first().toObject();
    const bool singleQuestion = questions.size() == 1;
    MessagePoll poll;
    poll.question = field(first, {"QUESTION", "question"});
    if (poll.question.isEmpty())
        return std::nullopt;
    if (singleQuestion)
        poll.questionId = numericId(field(first, {"questionId", "ID", "id"}));
    else
        poll.question.clear(); // Each displayed answer includes its own question.
    const auto anonymous = oneOf(attach, {"anonymous", "isAnonymous", "ANONYMITY", "anonymity"});
    poll.anonymous = notificationFlag(anonymous);
    if (!poll.anonymous && (string(anonymous) == QLatin1String("0") || string(anonymous) == QLatin1String("1")))
        poll.anonymous = string(anonymous) == QLatin1String("1");
    poll.needsDetails = !attach.contains(QStringLiteral("canVote"));
    poll.closed = attach.value(QStringLiteral("isFinished")).toBool();
    poll.voted = attach.value(QStringLiteral("isVoted")).toBool();
    const auto fieldType = field(first, {"FIELD_TYPE", "fieldType"});
    const bool radio = fieldType.isEmpty() || fieldType == QLatin1String("0");
    poll.canVote = radio && !poll.questionId.isEmpty() && attach.value(QStringLiteral("canVote")).toBool()
        && !poll.closed;
    for (const auto &entry : questions) {
        const auto row = entry.toObject();
        const auto title = field(row, {"QUESTION", "question"});
        const auto originalCount = poll.options.size();
        const auto answers = orderedRows(oneOf(row, {"ANSWERS", "answers", "options", "OPTIONS"}));
        for (const auto &value : answers) {
            const auto answer = value.toObject();
            PollOption option;
            option.text = value.isString() ? value.toString() : field(answer, {"MESSAGE", "message", "text", "label"});
            if (option.text.isEmpty())
                continue;
            if (!singleQuestion)
                option.text = title + QStringLiteral(" — ") + option.text;
            option.id = numericId(field(answer, {"ID", "id"}));
            bool ok = false;
            const int votes = field(answer, {"COUNTER", "counter", "votes"}).toInt(&ok);
            if (ok && votes >= 0)
                option.votes = votes;
            const auto percent = oneOf(answer, {"PERCENT", "percent"});
            const auto percentage = percent.toVariant().toDouble(&ok);
            if (ok && percentage >= 0 && percentage <= 100)
                option.percent = percentage;
            poll.options.append(std::move(option));
        }
        if (!singleQuestion && !title.isEmpty() && poll.options.size() == originalCount)
            poll.options.append({title});
    }
    return poll;
}

QString decodeRichContent(Message &entry, const QJsonObject &message, const QJsonObject &params,
                          const QJsonArray &stickers, const QUrl &portal)
{
    const auto fromMessage = [&](std::initializer_list<const char *> keys) {
        const auto value = oneOf(params, keys);
        return value.isUndefined() ? oneOf(message, keys) : value;
    };
    const auto component = string(fromMessage({"componentId", "COMPONENT_ID"})).toLower();
    const auto details = fromMessage({"componentParams", "COMPONENT_PARAMS"}).toObject();
    const auto attach = fromMessage({"attach", "ATTACH"});
    auto sticker = fromMessage({"stickerParams", "STICKER_PARAMS", "sticker", "STICKER"}).toObject();
    auto poll = fromMessage({"vote", "VOTE", "poll", "POLL"}).toObject();
    const auto readAttachment = [&](const QJsonObject &item) {
        if (poll.isEmpty())
            poll = oneOf(item, {"poll", "POLL", "vote", "VOTE"}).toObject();
        if (sticker.isEmpty())
            sticker = oneOf(item, {"sticker", "STICKER"}).toObject();
        if (poll.isEmpty() && item.contains(QStringLiteral("QUESTIONS")))
            poll = item;
    };
    const auto attachments = attach.isArray() ? attach.toArray() : QJsonArray{attach};
    for (const auto &value : attachments) {
        const auto item = value.toObject();
        readAttachment(item);
        for (const auto &block : oneOf(item, {"BLOCKS", "blocks"}).toArray())
            readAttachment(block.toObject());
    }
    if (component == QLatin1String("votemessage") || component == QLatin1String("vote")
        || component == QLatin1String("poll") || !poll.isEmpty()) {
        if (poll.isEmpty())
            poll = details.value(QStringLiteral("data")).toObject();
        auto decoded = messagePoll(poll.isEmpty() ? details : poll);
        // A bare vote reference (only its id) is a placeholder: the UI loads the poll body by message id.
        const bool placeholder = poll.isEmpty() && details.contains(QStringLiteral("id"))
            && !details.contains(QStringLiteral("data"));
        if (decoded)
            entry.poll = std::move(decoded);
        else if (placeholder)
            entry.poll = MessagePoll{};
        else
            entry.unsupportedContent = true;
        return {};
    }
    if (component == QLatin1String("stickermessage") || component == QLatin1String("sticker") || !sticker.isEmpty()) {
        for (auto &file : entry.files) {
            if (file.isImage && !file.previewUrl.isEmpty()) {
                file.isSticker = true;
                entry.stickerUrl = file.previewUrl;
                return {};
            }
        }
        entry.unsupportedContent = true; // cleared when the URI passes portal image registration
        return stickerUri(sticker.isEmpty() ? details : sticker, stickers);
    }
    const bool defaultComponent = component.isEmpty() || component == QLatin1String("defaultmessage")
        || (component == QLatin1String("filemessage") && !entry.files.isEmpty())
        || ((component == QLatin1String("systemmessage") || component == QLatin1String("smilemessage"))
            && !entry.text.isEmpty());
    const bool linkPreview = isLinkPreviewOf(attach, entry.text, portal);
    entry.unsupportedContent = !defaultComponent || (hasPayload(attach) && !linkPreview)
        || (entry.files.isEmpty() && hasPayload(fromMessage({"FILE_ID", "fileId", "file_id", "fileIds", "files"})));
    return {};
}

} // namespace bx::cloud_rows
