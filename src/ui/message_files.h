#pragma once

#include "ui/chat_video_previews.h"
#include "ui/status_line.h"

#include <QImage>
#include <QList>
#include <QPointer>
#include <QThreadPool>

class QDialog;
class QFileDialog;
class QListWidget;

namespace bx::ui {

// The chat, task card and notifications share the same in-flight downloads and previews.
class MessageFiles final : public QObject {
public:
    // The status of a download: the plain text of the status line and the sign of a one-time
    // result, which hides itself.
    using DownloadStatus = std::function<void(QWidget *, const StatusMessage &)>;

    MessageFiles(Backend *backend, ChatVideoPreviews::Changed changed,
                 ChatVideoPreviews::ShowError videoError, DownloadStatus downloadStatus, bool readOnly = false);
    ~MessageFiles() override;

    void bindMessageFiles(QListWidget *list);
    void openMessagePhoto(const MessageFile &file, QWidget *parent, const QVector<MessageFile> &loaded);
    void playMessageVideo(const MessageFile &file, QWidget *parent, std::function<bool()> stillVisible);
    void playMessageVoice(const MessageFile &file, QWidget *parent, std::function<bool()> stillVisible);
    void saveMessageFile(const MessageFile &file, QWidget *parent, const QImage &preview = {});
    void downloadFailed(const QString &reason);
    ChatImagePreviews &imagePreviews() { return m_chatImagePreviews; }
    // Shows the picture of a preview that is stored on the disk: the backend is not asked for it.
    // False means that there is nothing on the disk.
    bool restoreImagePreview(const QUrl &url);
    void requestVideo(const MessageFile &file) { m_chatVideoPreviews.request(file); }

private:
    void finishVoiceDownload(QWidget *parent, const QString &path);
    void repaintBoundLists();
    std::function<bool()> m_voiceVisible;
    std::shared_ptr<QTemporaryDir> m_voiceDownload;
    std::shared_ptr<QTemporaryDir> m_playingVoice;

    void bindPolls(QListWidget *list);
    ChatVideoPreviews::Changed m_voiceChanged;
    Backend *m_backend;
    const bool m_readOnly;
    DownloadStatus m_downloadStatus;
    ChatImagePreviews m_chatImagePreviews;
    ChatVideoPreviews m_chatVideoPreviews;
    QList<QPointer<QListWidget>> m_boundLists;
    QPointer<QFileDialog> m_messageSaveDialog;
    QUrl m_messageDownloadUrl;
    QString m_messageDownloadPath;
    QPointer<QWidget> m_messageDownloadParent;
    QPointer<QDialog> m_chatPhoto;
    QThreadPool m_chatPhotoDecodePool;
};

} // namespace bx::ui
