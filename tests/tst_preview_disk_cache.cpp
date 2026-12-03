#include "ui/preview_disk_cache.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <sys/stat.h>
#include <QTest>

using namespace bx;

// The entries of the cache of the previews: they live on the disk, they belong to an account
// and they survive a restart of the client.
class PreviewDiskCacheTest : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        m_root = std::make_unique<QTemporaryDir>();
        QVERIFY(m_root->isValid());
    }

    void cleanup() { m_root.reset(); }

    // The entry of a preview is still there after the client was closed and opened again.
    void entrySurvivesTheRestart()
    {
        const auto root = m_root->path();
        {
            bx::ui::PreviewDiskCache cache(root);
            cache.setAccountScope(QStringLiteral("account-one"));
            QVERIFY(cache.write(QStringLiteral("public-meta:https://example.test/page"),
                                 QByteArrayLiteral("metadata")));
        }
        bx::ui::PreviewDiskCache restarted(root);
        restarted.setAccountScope(QStringLiteral("account-one"));
        QCOMPARE(restarted.read(QStringLiteral("public-meta:https://example.test/page")),
                 QByteArrayLiteral("metadata"));
    }

    // The entries of another account are not read.
    void theCacheOfAnotherAccountIsNotRead()
    {
        bx::ui::PreviewDiskCache cache(m_root->path());
        cache.setAccountScope(QStringLiteral("account-one"));
        QVERIFY(cache.write(QStringLiteral("public-meta:key"), QByteArrayLiteral("metadata")));
        bx::ui::PreviewDiskCache other(m_root->path());
        other.setAccountScope(QStringLiteral("account-two"));
        QVERIFY(other.read(QStringLiteral("public-meta:key")).isEmpty());
    }

    // The entries that were not touched for ten days are removed.
    void theOldEntriesAreRemoved()
    {
        bx::ui::PreviewDiskCache cache(m_root->path());
        cache.setAccountScope(QStringLiteral("account-one"));
        QVERIFY(cache.write(QStringLiteral("public-meta:old"), QByteArrayLiteral("metadata")));
        setLastAccess(cache, QStringLiteral("public-meta:old"), QDateTime::currentDateTimeUtc().addDays(-11));
        bx::ui::PreviewDiskCache::cleanup(m_root->path(), bx::tunables::kPreviewDiskCacheMaxBytes,
                                          bx::tunables::kPreviewDiskCacheRetentionDays);
        QVERIFY(!QFileInfo::exists(entryFile(cache, QStringLiteral("public-meta:old"))));
    }

    // The entries above the limit go away: the ones that were not touched for the longest time
    // go first.
    void theOldestEntriesGoFirstAboveTheLimit()
    {
        bx::ui::PreviewDiskCache cache(m_root->path());
        cache.setAccountScope(QStringLiteral("account-one"));
        QVERIFY(cache.write(QStringLiteral("public-meta:first"), QByteArray(64, 'a')));
        QVERIFY(cache.write(QStringLiteral("public-meta:second"), QByteArray(64, 'b')));
        QVERIFY(cache.write(QStringLiteral("public-meta:third"), QByteArray(64, 'c')));
        const auto now = QDateTime::currentDateTimeUtc();
        setLastAccess(cache, QStringLiteral("public-meta:first"), now.addSecs(-20));
        setLastAccess(cache, QStringLiteral("public-meta:second"), now.addSecs(-10));
        setLastAccess(cache, QStringLiteral("public-meta:third"), now);
        // The limit is small: only the newest entries fit into it.
        const auto removed = bx::ui::PreviewDiskCache::cleanup(m_root->path(), 100,
                                                               bx::tunables::kPreviewDiskCacheRetentionDays);
        QVERIFY(removed > 0);
        // The entries that were not touched for the longest time go first. The files are
        // looked at directly: a read would count as an access and would keep the entry alive.
        QVERIFY(!QFileInfo::exists(entryFile(cache, QStringLiteral("public-meta:first"))));
        QVERIFY(!QFileInfo::exists(entryFile(cache, QStringLiteral("public-meta:second"))));
        QVERIFY(QFileInfo::exists(entryFile(cache, QStringLiteral("public-meta:third"))));
    }

    // The limit of the cache is checked on its own: the entry that does not fit is removed.
    void theLimitIsCheckedWhenTheEntryIsWritten()
    {
        bx::ui::PreviewDiskCache cache(m_root->path(), 100);
        cache.setAccountScope(QStringLiteral("account-one"));
        QVERIFY(cache.write(QStringLiteral("public-meta:first"), QByteArray(64, 'a')));
        QTest::qWait(20);
        QVERIFY(cache.write(QStringLiteral("public-meta:second"), QByteArray(64, 'b')));
        // The cleanup of the entries above the limit runs in the background. The files are
        // looked at directly: a read would count as an access and would keep the entry alive.
        QTRY_VERIFY(!QFileInfo::exists(entryFile(cache, QStringLiteral("public-meta:first"))));
        QVERIFY(QFileInfo::exists(entryFile(cache, QStringLiteral("public-meta:second"))));
    }

    // The background work starts again after the stop: a new session of the same process works
    // with the cache.
    void theCacheWorksAgainAfterTheStop()
    {
        bx::ui::PreviewDiskCache cache(m_root->path());
        cache.setAccountScope(QStringLiteral("account-one"));
        bx::ui::PreviewDiskCache::stop();
        QVERIFY(!cache.write(QStringLiteral("public-meta:key"), QByteArrayLiteral("metadata")));
        QVERIFY(cache.read(QStringLiteral("public-meta:key")).isEmpty());
        // A new session of the same process: the cache works again.
        bx::ui::PreviewDiskCache::resume();
        QVERIFY(cache.write(QStringLiteral("public-meta:key"), QByteArrayLiteral("metadata")));
        QCOMPARE(cache.read(QStringLiteral("public-meta:key")), QByteArrayLiteral("metadata"));
        // The cleanup works again too.
        bx::ui::PreviewDiskCache::cleanup(m_root->path(), 0, bx::tunables::kPreviewDiskCacheRetentionDays);
        QVERIFY(!QFileInfo::exists(entryFile(cache, QStringLiteral("public-meta:key"))));
    }

    // The entries that are written while the cache is cleaned up are cleaned up in one more
    // pass: the cache fits into the limit at the end.
    void theEntriesWrittenDuringTheCleanupAreCleanedUp()
    {
        bx::ui::PreviewDiskCache cache(m_root->path(), 100);
        cache.setAccountScope(QStringLiteral("account-one"));
        QVERIFY(cache.write(QStringLiteral("public-meta:first"), QByteArray(64, 'a')));
        QVERIFY(cache.write(QStringLiteral("public-meta:second"), QByteArray(64, 'b')));
        // The cache fits into the limit at the end: the entry that was not touched for the
        // longest time is gone.
        QTRY_VERIFY(!QFileInfo::exists(entryFile(cache, QStringLiteral("public-meta:first"))));
        QVERIFY(QFileInfo::exists(entryFile(cache, QStringLiteral("public-meta:second"))));
    }

    // The size of the cache is the size of the files on the disk: the cleanup counts the same
    // size as the write.
    void theSizeOfTheCacheIsTheSizeOfTheFiles()
    {
        bx::ui::PreviewDiskCache cache(m_root->path());
        cache.setAccountScope(QStringLiteral("account-one"));
        QVERIFY(cache.write(QStringLiteral("public-meta:key"), QByteArray(64, 'a')));
        const auto fileSize = QFileInfo(entryFile(cache, QStringLiteral("public-meta:key"))).size();
        QCOMPARE(bx::ui::PreviewDiskCache::totalSize(m_root->path()), fileSize);
        // The entry fits into the limit of its own size.
        bx::ui::PreviewDiskCache::cleanup(m_root->path(), fileSize,
                                          bx::tunables::kPreviewDiskCacheRetentionDays);
        QVERIFY(QFileInfo::exists(entryFile(cache, QStringLiteral("public-meta:key"))));
        // The entry does not fit into a smaller limit.
        bx::ui::PreviewDiskCache::cleanup(m_root->path(), fileSize - 1,
                                          bx::tunables::kPreviewDiskCacheRetentionDays);
        QVERIFY(!QFileInfo::exists(entryFile(cache, QStringLiteral("public-meta:key"))));
    }

    // The account left the portal: the cache of the account goes away, the cache of the other
    // accounts stays and a record that is still on its way does not bring the directory back.
    void theCacheOfTheAccountIsRemovedOnLogout()
    {
        bx::ui::PreviewDiskCache first(m_root->path());
        first.setAccountScope(QStringLiteral("account-one"));
        QVERIFY(first.write(QStringLiteral("public-meta:one"), QByteArrayLiteral("one")));
        bx::ui::PreviewDiskCache second(m_root->path());
        second.setAccountScope(QStringLiteral("account-two"));
        QVERIFY(second.write(QStringLiteral("public-meta:two"), QByteArrayLiteral("two")));
        QVERIFY(QFileInfo::exists(first.accountPath()));
        QVERIFY(QFileInfo::exists(second.accountPath()));
        // The account leaves the portal.
        QVERIFY(bx::ui::PreviewDiskCache::removeAccount(QStringLiteral("account-one"), m_root->path()));
        QVERIFY(!QFileInfo::exists(first.accountPath()));
        QVERIFY(QFileInfo::exists(second.accountPath()));
        QCOMPARE(second.read(QStringLiteral("public-meta:two")), QByteArrayLiteral("two"));
        // A record that is still on its way does not bring the directory of the account back.
        first.writeAsync(QStringLiteral("public-meta:late"), QByteArrayLiteral("late"));
        bx::ui::PreviewDiskCache::waitForBackgroundWork();
        QVERIFY(!QFileInfo::exists(first.accountPath()));
        // The new records of the scope are not accepted any more.
        QVERIFY(!first.write(QStringLiteral("public-meta:after"), QByteArrayLiteral("after")));
        QVERIFY(!QFileInfo::exists(first.accountPath()));
    }

    // The account left the portal and came back in the same process: the cache of the account
    // works again and the record of the old session does not come into the new directory.
    void theClosedScopeIsReleasedForTheNextSession()
    {
        bx::ui::PreviewDiskCache first(m_root->path());
        first.setAccountScope(QStringLiteral("account-one"));
        QVERIFY(first.write(QStringLiteral("public-meta:one"), QByteArrayLiteral("one")));
        // The account leaves the portal.
        QVERIFY(bx::ui::PreviewDiskCache::removeAccount(QStringLiteral("account-one"), m_root->path()));
        QVERIFY(!QFileInfo::exists(first.accountPath()));
        // A record of the old session that is still on its way.
        first.writeAsync(QStringLiteral("public-meta:late"), QByteArrayLiteral("late"));
        bx::ui::PreviewDiskCache::waitForBackgroundWork();
        QVERIFY(!QFileInfo::exists(first.accountPath()));
        // A new session of the same process: the cache of the account works again.
        bx::ui::PreviewDiskCache::resume();
        QVERIFY(first.write(QStringLiteral("public-meta:after"), QByteArrayLiteral("after")));
        QVERIFY(QFileInfo::exists(first.accountPath()));
        QCOMPARE(first.read(QStringLiteral("public-meta:after")), QByteArrayLiteral("after"));
        // The record of the old session did not come into the new directory.
        QVERIFY(!QFileInfo::exists(entryFile(first, QStringLiteral("public-meta:late"))));
    }

    // The cache of the pictures of the chats belongs to the user alone.
    void theCacheBelongsToTheUserAlone()
    {
#ifdef Q_OS_UNIX
        bx::ui::PreviewDiskCache cache(m_root->path());
        cache.setAccountScope(QStringLiteral("account-one"));
        QVERIFY(cache.write(QStringLiteral("public-meta:key"), QByteArrayLiteral("metadata")));
        const auto directory = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;
        // The mode of the file system is looked at directly: the permissions of a directory
        // that Qt reports do not show the mode of the file system.
        QCOMPARE(modeOf(m_root->path()), 0700);
        QCOMPARE(modeOf(cache.accountPath()), 0700);
        QCOMPARE(modeOf(entryFile(cache, QStringLiteral("public-meta:key"))), 0600);
#endif
    }

    // The account is not known yet: nothing is read and nothing is written.
    void theEmptyAccountScopeStoresNothing()
    {
        bx::ui::PreviewDiskCache cache(m_root->path());
        cache.setAccountScope(QString());
        QVERIFY(cache.accountPath().isEmpty());
        QVERIFY(!cache.write(QStringLiteral("public-meta:key"), QByteArrayLiteral("metadata")));
        QVERIFY(cache.read(QStringLiteral("public-meta:key")).isEmpty());
        QVERIFY(!cache.contains(QStringLiteral("public-meta:key")));
    }

    // A damaged entry does not break the client: it is skipped and removed.
    void aDamagedEntryIsRemoved()
    {
        bx::ui::PreviewDiskCache cache(m_root->path());
        cache.setAccountScope(QStringLiteral("account-one"));
        QVERIFY(cache.write(QStringLiteral("public-meta:key"), QByteArrayLiteral("metadata")));
        const auto file = entryFile(cache, QStringLiteral("public-meta:key"));
        QVERIFY(QFileInfo::exists(file));
        QFile damaged(file);
        QVERIFY(damaged.open(QIODevice::WriteOnly | QIODevice::Truncate));
        damaged.write(QByteArrayLiteral("damaged"));
        damaged.close();
        QVERIFY(cache.read(QStringLiteral("public-meta:key")).isEmpty());
        QVERIFY(!QFileInfo::exists(file));
    }

private:
    // The mode of a file of the file system.
    static quint32 modeOf(const QString &path)
    {
        struct stat status {};
        if (::stat(QFile::encodeName(path).constData(), &status) != 0)
            return 0;
        return quint32(status.st_mode & 07777);
    }

    // The file of an entry: the name is the digest of the key.
    static QString entryFile(const bx::ui::PreviewDiskCache &cache, const QString &key)
    {
        const auto name = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex()
            + QStringLiteral(".bin");
        return QDir(cache.accountPath()).filePath(name);
    }

    // The moment of the last access is kept in the header of the entry: the test writes it.
    static void setLastAccess(const bx::ui::PreviewDiskCache &cache, const QString &key, const QDateTime &moment)
    {
        QFile entry(entryFile(cache, key));
        if (!entry.open(QIODevice::ReadWrite))
            return;
        entry.seek(24);
        QByteArray access(8, '\0');
        const auto value = quint64(moment.toMSecsSinceEpoch());
        for (int index = 0; index < 8; ++index)
            access[index] = char((value >> (8 * (7 - index))) & 0xff);
        entry.write(access);
        entry.close();
    }

    std::unique_ptr<QTemporaryDir> m_root;
};

QTEST_MAIN(PreviewDiskCacheTest)
#include "tst_preview_disk_cache.moc"
