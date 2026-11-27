#include "cloud/cloud_rows.h"

#include <QJsonArray>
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
                          const QJsonArray &stickers)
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
    entry.unsupportedContent = !defaultComponent || hasPayload(attach)
        || (entry.files.isEmpty() && hasPayload(fromMessage({"FILE_ID", "fileId", "file_id", "fileIds", "files"})));
    return {};
}

} // namespace bx::cloud_rows
