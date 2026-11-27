#include "ui/message_files.h"

#include "core/backend.h"
#include "core/origin_guard.h"

#include <QDesktopServices>
#include <QFile>
#include <QFileDialog>
#include <QMimeDatabase>
#include <QTemporaryDir>

#include <utility>

namespace bx::ui {
namespace {

// Choose the association from the downloaded content. Never dispatch a remote filename.
QString audioSuffix(const QString &path)
{
    const auto mime = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchContent);
    if (mime.inherits(QStringLiteral("application/ogg")) || mime.name() == QStringLiteral("audio/opus"))
        return QStringLiteral("ogg");
    if (mime.inherits(QStringLiteral("audio/mp4")) || mime.name() == QStringLiteral("video/mp4"))
        return QStringLiteral("m4a");
    if (mime.name() == QStringLiteral("audio/webm") || mime.name() == QStringLiteral("video/webm"))
        return QStringLiteral("webm");
    if (mime.name().startsWith(QStringLiteral("audio/"))) {
        const auto suffix = mime.preferredSuffix();
        for (const auto allowed : {"wav", "mp3", "aac", "flac", "amr", "m4a", "opus", "ogg"})
            if (suffix == QLatin1String(allowed))
                return suffix;
    }
    return {};
}

} // namespace

void MessageFiles::playMessageVoice(const MessageFile &file, QWidget *parent, std::function<bool()> stillVisible)
{
    if (!file.isVoice || !OriginGuard(m_backend->messageMediaOrigin()).isSameOrigin(file.downloadUrl)
        || file.downloadUrl.host().isEmpty() || !file.downloadUrl.userInfo().isEmpty()) {
        m_downloadStatus(parent, QStringLiteral("Голосовое сообщение недоступно"), false);
        return;
    }
    if (m_messageSaveDialog || !m_messageDownloadUrl.isEmpty())
        return;
    auto directory = std::make_shared<QTemporaryDir>();
    if (!directory->isValid()) {
        m_downloadStatus(parent, QStringLiteral("Не удалось подготовить файл для воспроизведения"), false);
        return;
    }
    m_voiceDownload = std::move(directory);
    m_voiceVisible = std::move(stillVisible);
    m_messageDownloadParent = parent;
    m_messageDownloadPath = m_voiceDownload->filePath(QStringLiteral("audio"));
    m_messageDownloadUrl = file.downloadUrl;
    m_downloadStatus(parent, QStringLiteral("Загружаем голосовое сообщение…"), true);
    m_voiceChanged(true);
    // A backend may complete synchronously. Completion clears the tracked path.
    const auto target = m_messageDownloadPath;
    m_backend->downloadMessageFile(file.downloadUrl, target);
}

void MessageFiles::finishVoiceDownload(QWidget *parent, const QString &path)
{
    auto directory = std::exchange(m_voiceDownload, {});
    const auto visible = std::exchange(m_voiceVisible, {});
    m_voiceChanged(true);
    if (!parent || !visible || !visible()) {
        m_downloadStatus(parent, {}, false);
        return;
    }
    const QFileInfo info(path);
    const auto suffix = audioSuffix(path);
    const auto playable = directory->filePath(QStringLiteral("voice.") + suffix);
    if (!info.isFile() || info.isSymLink() || suffix.isEmpty() || !QFile::rename(path, playable)) {
        m_downloadStatus(parent, QStringLiteral("Не удалось прочитать аудиофайл"), false);
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(playable))) {
        m_downloadStatus(parent, QStringLiteral("Не удалось открыть системный проигрыватель"), false);
        return;
    }
    m_playingVoice = std::move(directory);
    m_downloadStatus(parent, QStringLiteral("Открыто в системном проигрывателе"), false);
}

} // namespace bx::ui
