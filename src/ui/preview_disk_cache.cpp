#include "ui/preview_disk_cache.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QThreadPool>

#include <algorithm>
#include <atomic>
#include <optional>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace bx::ui {
namespace {

constexpr char kMagic[4] = {'B', 'X', 'P', '1'};
// The header of an entry: the magic, the size of the payload, the digest of the payload and the
// moment of the last access to the entry.
constexpr qint64 kHeaderSize = 32;
constexpr qint64 kMagicSize = 4;
constexpr qint64 kSizeOffset = 4;
constexpr qint64 kDigestOffset = 8;
constexpr qint64 kDigestSize = 16;
constexpr qint64 kAccessOffset = 24;

quint32 readUInt32(const QByteArray &data, qint64 offset)
{
    return (quint32(quint8(data.at(offset))) << 24) | (quint32(quint8(data.at(offset + 1))) << 16)
        | (quint32(quint8(data.at(offset + 2))) << 8) | quint32(quint8(data.at(offset + 3)));
}

quint64 readUInt64(const QByteArray &data, qint64 offset)
{
    quint64 value = 0;
    for (qint64 index = 0; index < 8; ++index)
        value = (value << 8) | quint64(quint8(data.at(offset + index)));
    return value;
}

void writeUInt32(QByteArray &data, qint64 offset, quint32 value)
{
    data[offset] = char((value >> 24) & 0xff);
    data[offset + 1] = char((value >> 16) & 0xff);
    data[offset + 2] = char((value >> 8) & 0xff);
    data[offset + 3] = char(value & 0xff);
}

void writeUInt64(QByteArray &data, qint64 offset, quint64 value)
{
    for (qint64 index = 0; index < 8; ++index)
        data[offset + index] = char((value >> (8 * (7 - index))) & 0xff);
}

QByteArray digestOf(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).left(kDigestSize);
}

// The cache holds the pictures of the chats of the user: the directories and the files belong to
// the user alone, like the profile of the browser.
bool makePrivateDirectory(const QString &path)
{
    if (!QDir().mkpath(path))
        return false;
#ifdef Q_OS_UNIX
    return ::chmod(QFile::encodeName(path).constData(), 0700) == 0;
#else
    return true;
#endif
}

bool makePrivateFile(const QString &path)
{
#ifdef Q_OS_UNIX
    return ::chmod(QFile::encodeName(path).constData(), 0600) == 0;
#else
    Q_UNUSED(path);
    return true;
#endif
}

// The state of the cache that is shared by the instances of the process: the known size of the
// cache, the roots whose cleanup is running and the bytes that were written meanwhile.
struct CacheState {
    QMutex mutex;
    // The known size of the cache of every root. An unknown size is not a zero: the scan tells
    // it, until then the cache is measured again.
    QHash<QString, std::optional<qint64>> totals;
    // The roots whose cleanup is running: a second cleanup of the same root waits.
    QSet<QString> cleaning;
    // The roots whose cleanup did not fit into the limit: a new entry does not start a scan of
    // the whole cache again and again.
    QSet<QString> overLimit;
    // The files that were written or removed while a scan of the root was running: the scan
    // does not count them twice and does not lose them.
    QHash<QString, QSet<QString>> changed;
    // The background work stops when the application goes away.
    std::atomic_bool stopped{false};
};

CacheState &cacheState()
{
    static CacheState state;
    return state;
}

QString accountDirectory(const QString &scope)
{
    QString name;
    name.reserve(scope.size());
    for (const QChar &symbol : scope) {
        if (symbol.isLetterOrNumber() || symbol == QLatin1Char('-') || symbol == QLatin1Char('_')
            || symbol == QLatin1Char('.'))
            name.append(symbol);
        else
            name.append(QLatin1Char('_'));
    }
    if (name.isEmpty())
        name = QStringLiteral("account");
    // The digest keeps the accounts of the same name apart.
    const auto digest = QCryptographicHash::hash(scope.toUtf8(), QCryptographicHash::Sha1).toHex().left(8);
    return name + QLatin1Char('-') + digest;
}

QString entryName(const QString &key)
{
    return QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex() + QStringLiteral(".bin");
}

} // namespace

PreviewDiskCache::PreviewDiskCache(const QString &root, qint64 maxBytes)
    : m_root(root.isEmpty() ? defaultRoot() : root), m_maxBytes(maxBytes)
{
}

PreviewDiskCache::~PreviewDiskCache() = default;

QString PreviewDiskCache::defaultRoot()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/previews");
}

void PreviewDiskCache::setAccountScope(const QString &scope)
{
    m_accountScope = scope;
}

QString PreviewDiskCache::accountPath() const
{
    // The account is not known yet: there is no place for the entries of the cache.
    if (m_accountScope.isEmpty())
        return {};
    return m_root + QLatin1Char('/') + accountDirectory(m_accountScope);
}

QString PreviewDiskCache::entryPath(const QString &key) const
{
    const auto directory = accountPath();
    if (directory.isEmpty())
        return {};
    return directory + QLatin1Char('/') + entryName(key);
}

QByteArray PreviewDiskCache::read(const QString &key)
{
    if (key.isEmpty())
        return {};
    const auto path = entryPath(key);
    if (path.isEmpty())
        return {};
    QFile file(path);
    if (!file.exists())
        return {};
    // The entry is opened for writing: the moment of the access is kept in the header.
    if (!file.open(QIODevice::ReadWrite) && !file.open(QIODevice::ReadOnly)) {
        QFile::remove(path);
        return {};
    }
    const auto header = file.read(kHeaderSize);
    const bool damaged = header.size() != kHeaderSize || memcmp(header.constData(), kMagic, kMagicSize) != 0;
    if (damaged) {
        file.close();
        QFile::remove(path);
        return {};
    }
    const auto size = readUInt32(header, kSizeOffset);
    const auto payload = file.read(size);
    if (payload.size() != size || digestOf(payload) != header.mid(kDigestOffset, kDigestSize)) {
        file.close();
        QFile::remove(path);
        return {};
    }
    // The entry was read: the moment of the access is now.
    if (file.isWritable()) {
        QByteArray access(8, '\0');
        writeUInt64(access, 0, QDateTime::currentMSecsSinceEpoch());
        if (file.seek(kAccessOffset) && file.write(access) == access.size())
            file.flush();
    }
    file.close();
    return payload;
}

bool PreviewDiskCache::write(const QString &key, const QByteArray &bytes)
{
    if (key.isEmpty() || bytes.isEmpty() || cacheState().stopped.load())
        return false;
    const auto directory = accountPath();
    if (directory.isEmpty())
        return false;
    // The root of the cache and the directory of the account belong to the user alone. The root
    // is made private last: the creation of the directory of the account walks the root and
    // gives it the permissions of a shared directory.
    if (!makePrivateDirectory(directory) || !makePrivateDirectory(m_root))
        return false;
    const auto path = entryPath(key);
    // The old entry is counted out of the size of the cache: a rewritten entry does not grow it.
    // The size of a file is counted the same way everywhere: the file on the disk, the header
    // of the entry and its picture.
    const qint64 oldSize = QFileInfo::exists(path) ? QFileInfo(path).size() : 0;
    QByteArray header(kHeaderSize, '\0');
    memcpy(header.data(), kMagic, kMagicSize);
    writeUInt32(header, kSizeOffset, quint32(bytes.size()));
    const auto digest = digestOf(bytes);
    memcpy(header.data() + kDigestOffset, digest.constData(), kDigestSize);
    writeUInt64(header, kAccessOffset, QDateTime::currentMSecsSinceEpoch());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        file.cancelWriting();
        return false;
    }
    if (file.write(header) != header.size() || file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return false;
    }
    if (!file.commit())
        return false;
    makePrivateFile(path);
    // The cache may be above the limit now: the cleanup runs in the background.
    const qint64 change = QFileInfo(path).size() - oldSize;
    bool overLimit = false;
    {
        QMutexLocker locker(&cacheState().mutex);
        auto &total = cacheState().totals[m_root];
        if (!total.has_value()) {
            // The size is unknown: the background scan tells it.
            overLimit = !cacheState().overLimit.contains(m_root);
        } else {
            *total += change;
            if (*total <= m_maxBytes)
                cacheState().overLimit.remove(m_root);
            overLimit = *total > m_maxBytes && !cacheState().overLimit.contains(m_root);
        }
        // The scan that is running right now does not lose the entry and does not count it
        // twice.
        if (cacheState().cleaning.contains(m_root))
            cacheState().changed[m_root].insert(path);
    }
    if (overLimit)
        cleanupInBackground(m_root, m_maxBytes);
    return true;
}

void PreviewDiskCache::writeAsync(const QString &key, const QByteArray &bytes)
{
    if (key.isEmpty() || bytes.isEmpty() || m_accountScope.isEmpty())
        return;
    if (cacheState().stopped.load())
        return;
    const auto root = m_root;
    const auto maxBytes = m_maxBytes;
    const auto scope = m_accountScope;
    QThreadPool::globalInstance()->start([root, maxBytes, scope, key, bytes] {
        PreviewDiskCache cache(root, maxBytes);
        cache.setAccountScope(scope);
        cache.write(key, bytes);
    });
}

void PreviewDiskCache::remove(const QString &key)
{
    if (key.isEmpty())
        return;
    const auto path = entryPath(key);
    if (path.isEmpty())
        return;
    const qint64 size = QFileInfo::exists(path) ? QFileInfo(path).size() : 0;
    if (!QFile::remove(path))
        return;
    {
        QMutexLocker locker(&cacheState().mutex);
        auto &total = cacheState().totals[m_root];
        if (total.has_value())
            *total -= size;
        if (cacheState().cleaning.contains(m_root))
            cacheState().changed[m_root].insert(path);
    }
}

bool PreviewDiskCache::contains(const QString &key) const
{
    const auto path = entryPath(key);
    if (path.isEmpty())
        return false;
    return QFileInfo::exists(path);
}

qint64 PreviewDiskCache::totalSize(const QString &root)
{
    const QString path = root.isEmpty() ? defaultRoot() : root;
    QDir rootDir(path);
    if (!rootDir.exists())
        return 0;
    qint64 total = 0;
    for (const auto &account : rootDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QDir accountDir(rootDir.filePath(account));
        for (const auto &name : accountDir.entryList(QDir::Files | QDir::NoDotAndDotDot))
            total += QFileInfo(accountDir.filePath(name)).size();
    }
    return total;
}

int PreviewDiskCache::cleanup(const QString &root, qint64 maxBytes, int maxAgeDays)
{
    const QString path = root.isEmpty() ? defaultRoot() : root;
    int removed = 0;
    // The entries that are written while the cache is cleaned up are cleaned up in one more
    // pass: the pass repeats while the cache does not fit into the limit.
    for (int pass = 0; pass < 2; ++pass) {
        if (!cleanOnce(path, maxBytes, maxAgeDays, removed))
            break;
    }
    return removed;
}

bool PreviewDiskCache::cleanOnce(const QString &path, qint64 maxBytes, int maxAgeDays, int &removed)
{
    QDir rootDir(path);
    if (!rootDir.exists())
        return false;
    struct Entry {
        QString file;
        qint64 size = 0;
        qint64 lastAccess = 0;
    };
    QVector<Entry> entries;
    // What the scan counted for every file: the size of the file on the disk, the header of the
    // entry and its picture.
    QHash<QString, qint64> counted;
    qint64 total = 0;
    for (const auto &account : rootDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QDir accountDir(rootDir.filePath(account));
        for (const auto &name : accountDir.entryList(QDir::Files | QDir::NoDotAndDotDot)) {
            // The application goes away: the cleanup does not delay the exit.
            if (cacheState().stopped.load())
                return false;
            const auto file = accountDir.filePath(name);
            QFile entry(file);
            if (!entry.open(QIODevice::ReadOnly)) {
                // The entry cannot be read: it is damaged and goes away.
                QFile::remove(file);
                continue;
            }
            const auto header = entry.read(kHeaderSize);
            entry.close();
            if (header.size() != kHeaderSize || memcmp(header.constData(), kMagic, kMagicSize) != 0) {
                QFile::remove(file);
                continue;
            }
            Entry item;
            item.file = file;
            item.size = QFileInfo(file).size();
            item.lastAccess = qint64(readUInt64(header, kAccessOffset));
            entries.append(item);
            counted[item.file] = item.size;
            total += item.size;
        }
    }
    // The entries that were not touched for a long time.
    const auto oldest = QDateTime::currentMSecsSinceEpoch()
        - qint64(maxAgeDays) * 24 * 60 * 60 * 1000;
    for (const auto &entry : entries) {
        if (entry.lastAccess >= oldest)
            continue;
        if (QFile::remove(entry.file)) {
            total -= entry.size;
            counted[entry.file] = 0;
            ++removed;
        }
    }
    // The entries above the limit: the ones that were not touched for the longest time go first.
    if (total > maxBytes) {
        std::sort(entries.begin(), entries.end(), [](const Entry &left, const Entry &right) {
            return left.lastAccess < right.lastAccess;
        });
        for (const auto &entry : entries) {
            if (total <= maxBytes)
                break;
            if (!QFileInfo::exists(entry.file))
                continue;
            if (QFile::remove(entry.file)) {
                total -= entry.size;
                counted[entry.file] = 0;
                ++removed;
            }
        }
    }
    {
        QMutexLocker locker(&cacheState().mutex);
        // The entries that were written or removed while the scan was running: the scan counts
        // them once, with the size they have now.
        const auto changed = cacheState().changed.take(path);
        for (const auto &changedPath : changed) {
            const auto now = QFileInfo::exists(changedPath) ? QFileInfo(changedPath).size() : 0;
            total += now - counted.value(changedPath, 0);
        }
        cacheState().totals[path] = total;
        // The flag follows the result of the cleanup itself: a cache that does not fit does not
        // start a scan of the whole cache on every new entry.
        const bool over = total > maxBytes;
        if (over)
            cacheState().overLimit.insert(path);
        else
            cacheState().overLimit.remove(path);
        return over;
    }
}

void PreviewDiskCache::cleanupInBackground(const QString &root, qint64 maxBytes, int maxAgeDays)
{
    const QString path = root.isEmpty() ? defaultRoot() : root;
    if (cacheState().stopped.load())
        return;
    {
        QMutexLocker locker(&cacheState().mutex);
        if (cacheState().cleaning.contains(path))
            return;
        cacheState().cleaning.insert(path);
    }
    QThreadPool::globalInstance()->start([path, maxBytes, maxAgeDays] {
        cleanup(path, maxBytes, maxAgeDays);
        QMutexLocker locker(&cacheState().mutex);
        cacheState().cleaning.remove(path);
    });
}

void PreviewDiskCache::stop()
{
    cacheState().stopped.store(true);
}

void PreviewDiskCache::resume()
{
    cacheState().stopped.store(false);
}

} // namespace bx::ui
