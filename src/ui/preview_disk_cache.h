#pragma once

#include "core/tunables.h"

#include <QByteArray>
#include <QString>

#include <functional>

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
    // A record of the cache is written in the background: the work of the job happens in the
    // task of the pool of the cache, the interface is not blocked. The epoch of the scope is
    // checked before the work starts, so a record that is still on its way when the account
    // leaves the portal does not write any more. The job gets a cache of the scope of the
    // account that is ready to write.
    static void writeInBackground(const QString &root, const QString &scope,
                                  const std::function<void(PreviewDiskCache &)> &job,
                                  qint64 maxBytes = tunables::kPreviewDiskCacheMaxBytes);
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
    // The background work stops: no new record of the cache is accepted. The records that are
    // already on their way are done by waitForBackgroundWork().
    static void stop();
    // The background work starts again and the scopes that left the portal are released: a new
    // session of the same process (a logout and a login again) works with the cache of the
    // account again. The records of the old session are done before the release, so a late
    // record of them does not come into the new directory.
    static void resume();
    // The records of the account go away: the account left the portal. The background work of
    // the cache is done first, so a late record does not bring the directory back, and the new
    // records of the scope are not accepted any more. The cache of the other accounts stays.
    static bool removeAccount(const QString &scope, const QString &root = {});
    // The background records of the cache are done.
    static void waitForBackgroundWork();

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
