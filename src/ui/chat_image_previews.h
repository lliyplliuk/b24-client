#pragma once

#include <QCache>
#include <QHash>
#include <QPixmap>
#include <QSet>
#include <QUrl>

namespace bx::ui {

QImage decodeChatPreviewRaster(const QByteArray &bytes, const QSize &bounds, const QByteArray &contentType = {});

QSize chatPreviewDisplaySize(const QSize &source, int availableWidth);

class ChatImagePreviews final {
public:
    // The raster cache is an LRU: it drops the pixels of the previews that left the cache.
    // The size of a preview and its failure are known for good, so the chat layout never
    // depends on the pixels that the cache happened to keep.
    enum Update {
        Ignored,   // the url was not requested: the answer belongs to another preview cache
        Unchanged, // a known preview was decoded again: the chat layout stays the same
        Changed,   // a new size, a changed size or a new failure: the chat rows have to be redrawn
    };

    bool begin(const QUrl &url);
    Update complete(const QUrl &url, const QByteArray &bytes);
    QUrl requestUrl(const QUrl &preferred, const QUrl &original) const;
    bool pending(const QUrl &url) const { return m_pending.contains(url); }
    const QPixmap *photo(const QUrl &url) const { return m_images.object(url); }
    bool failed(const QUrl &url) const { return m_failures.contains(url); }
    bool known(const QUrl &url) const { return m_sizes.contains(url); }
    QSize size(const QUrl &url) const { return m_sizes.value(url); }
    void clear();

private:
    Update fail(const QUrl &url);
    int failures(const QUrl &url) const;

    QSet<QUrl> m_pending;
    QCache<QUrl, QPixmap> m_images{6 * 1024};
    // What the client knows about a preview for good: its size. The raster cache drops the
    // pixels, the chat layout must not depend on them.
    QHash<QUrl, QSize> m_sizes;
    // The previews that failed at least once: their repeated failure is not a change, so the
    // chat does not move its rows and does not restart the visible pass.
    QSet<QUrl> m_failedUrls;
    // How many times the last previews failed: while they are cached the chat asks for the
    // original file instead of the broken preview, a failed preview is asked once again and
    // after the cache dropped it the chat asks again as well.
    QCache<QUrl, int> m_failures{256};
};

} // namespace bx::ui
