#include "core/demo_backend.h"
#include "core/download_target.h"

#include <QFile>
#include <QSaveFile>

namespace bx {
namespace {
const QString voicePath = QStringLiteral("/demo/voice.ogg");
const QString videoPath = QStringLiteral("/demo/clip.mp4");
const QString stickerPath = QStringLiteral("/icons/128.png");

QByteArray resourceBytes(const QString &path)
{
    QFile file(QStringLiteral(":/demo") + path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

bool copySample(const QByteArray &bytes, const QString &path)
{
    QSaveFile out(path);
    out.setDirectWriteFallback(false);
    return !bytes.isEmpty() && QFileInfo(path).isAbsolute() && safeDownloadTarget(path)
        && out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit();
}
} // namespace

QUrl DemoBackend::messageMediaOrigin() const
{
    return QUrl(QStringLiteral("https://demo.invalid"));
}

void DemoBackend::addDemoRichMessages()
{
    const auto url = [this](const QString &path) { return messageMediaOrigin().resolved(QUrl(path)); };
    auto &messages = m_chatMessages[QStringLiteral("c-2")];
    const auto sample = [&](const QString &id) -> Message & {
        Message message;
        message.id = id;
        message.author = QStringLiteral("Ирина Соколова");
        message.createdAt = messages.last().createdAt.addSecs(1);
        messages.append(std::move(message));
        return messages.last();
    };
    MessageFile voice;
    voice.id = QStringLiteral("demo-voice");
    voice.name = QStringLiteral("Сообщение.ogg");
    voice.isVoice = true;
    voice.durationSeconds = 1;
    voice.downloadUrl = url(voicePath);
    sample(QStringLiteral("m-voice")).files.append(voice);

    MessageFile video;
    video.id = QStringLiteral("demo-video");
    video.name = QStringLiteral("Видеосообщение.mp4");
    video.isVideo = true;
    video.isVideoNote = true;
    video.downloadUrl = url(videoPath);
    video.previewUrl = url(stickerPath);
    video.previewSize = QSize(128, 128);
    sample(QStringLiteral("m-video")).files.append(video);
    MessageFile sticker;
    sticker.id = QStringLiteral("demo-sticker");
    sticker.name = QStringLiteral("Стикер");
    sticker.isImage = true;
    sticker.isSticker = true;
    sticker.previewUrl = url(stickerPath);
    sticker.previewSize = video.previewSize;
    auto &stickerMessage = sample(QStringLiteral("m-sticker"));
    stickerMessage.stickerUrl = sticker.previewUrl;
    stickerMessage.files.append(sticker);

    MessagePoll poll;
    poll.question = QStringLiteral("Когда покажем новую сборку?");
    poll.anonymous = true;
    poll.canVote = true;
    poll.needsDetails = false;
    poll.questionId = QStringLiteral("1");
    poll.options = {{QStringLiteral("Сегодня"), 3, 75, QStringLiteral("1")},
                    {QStringLiteral("Завтра"), 1, 25, QStringLiteral("2")}};
    sample(QStringLiteral("m-poll")).poll = std::move(poll);
}

void DemoBackend::requestMessageImage(const QUrl &url)
{
    emit messageImageLoaded(url, url == messageMediaOrigin().resolved(QUrl(stickerPath))
                                 ? resourceBytes(stickerPath) : QByteArray{});
}

void DemoBackend::downloadMessageFile(const QUrl &url, const QString &path)
{
    for (const auto &sample : {voicePath, videoPath}) {
        if (url == messageMediaOrigin().resolved(QUrl(sample)) && copySample(resourceBytes(sample), path)) {
            emit messageFileDownloaded(url, path);
            return;
        }
    }
    Backend::downloadMessageFile(url, path);
}

void DemoBackend::downloadMessageVideo(const QUrl &url, const QString &path)
{
    if (url == messageMediaOrigin().resolved(QUrl(videoPath)) && copySample(resourceBytes(videoPath), path))
        emit messageVideoDownloaded(url, path);
    else
        Backend::downloadMessageVideo(url, path);
}

} // namespace bx
