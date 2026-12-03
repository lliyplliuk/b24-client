#pragma once

#include "core/tunables.h"

#include <QByteArray>
#include <QString>

namespace bx::ui {

// The disk cache of the ready previews: the metadata of a link preview with its picture and the
// picture of a message preview. The entries live in the cache directory of the application, in a
// subdirectory of their own for every account, and they survive a restart.
//
// An entry lives 10 days from the last access to it, the whole cache is limited to 500 MB. The
// cleanup of the old entries and of the entries above the limit runs in the background, the
// interface is never blocked. The limits are approved by the owner 2026-12-03.
//
// The cache holds the pictures of the chats of the user: the directories and the files belong to
// the user alone, like the profile of the browser.
class PreviewDiskCache final {
public:
    // The root of the cache, the cache directory of the application when it is empty. The limit
    // of the whole cache is the approved one, a smaller one is for the tests.
    explicit PreviewDiskCache(const QString &root = {}, qint64 maxBytes = tunables::kPreviewDiskCacheMaxBytes);
    ~PreviewDiskCache();

    // The scope of the account: the entries of another account are not read. An empty scope
    // means that the account is not known yet: nothing is read and nothing is written.
    void setAccountScope(const QString &scope);
    QString accountScope() const { return m_accountScope; }
    // The directory of the entries of the account.
    QString accountPath() const;
    // The root of the cache of the previews.
    QString root() const { return m_root; }

    // The bytes of the entry. An empty array when there is nothing stored or when the entry is
    // damaged: a damaged entry is removed and the preview is asked for the network again.
    QByteArray read(const QString &key);
    // Stores the bytes of the entry. The entries above the limit are cleaned up in the background.
    bool write(const QString &key, const QByteArray &bytes);
    // The same in the background: the interface is not blocked.
    void writeAsync(const QString &key, const QByteArray &bytes);
    void remove(const QString &key);
    bool contains(const QString &key) const;

    // The directory of the whole cache of the previews.
    static QString defaultRoot();
    // Removes the entries that were not touched for maxAgeDays and the entries that do not fit
    // into maxBytes: the entries that were not touched for the longest time go first. The whole
    // cache is measured, the entries of every account together. Returns the number of the
    // removed entries.
    static int cleanup(const QString &root, qint64 maxBytes, int maxAgeDays);
    // The same cleanup in the background: the interface is not blocked.
    static void cleanupInBackground(const QString &root = {}, qint64 maxBytes = tunables::kPreviewDiskCacheMaxBytes,
                                    int maxAgeDays = tunables::kPreviewDiskCacheRetentionDays);
    // The size of the whole cache of the previews in bytes.
    static qint64 totalSize(const QString &root);
    // The background work stops: the exit of the application is not delayed by the cleanup.
    static void stop();
    // The background work starts again: a new session of the same process (a logout and a
    // login again) works with the cache.
    static void resume();

private:
    // One pass of the cleanup: it removes the old entries and the entries above the limit.
    // It returns true when the cache does not fit into the limit even after the pass.
    static bool cleanOnce(const QString &path, qint64 maxBytes, int maxAgeDays, int &removed);
    QString entryPath(const QString &key) const;

    QString m_root;
    QString m_accountScope;
    qint64 m_maxBytes = tunables::kPreviewDiskCacheMaxBytes;
};

} // namespace bx::ui
