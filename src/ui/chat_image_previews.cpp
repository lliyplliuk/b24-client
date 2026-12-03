#include "ui/chat_image_previews.h"
#include <QBuffer>
#include <QImageReader>

namespace bx::ui {

QImage decodeChatPreviewRaster(const QByteArray &bytes, const QSize &bounds, const QByteArray &contentType)
{
    if (bytes.isEmpty())
        return {};
    QBuffer buffer;
    buffer.setData(bytes);
    if (!buffer.open(QIODevice::ReadOnly))
        return {};
    QImageReader reader(&buffer);
    reader.setDecideFormatFromContent(true);
    const auto format = reader.format();
    if (format != "jpeg" && format != "png" && format != "webp" && format != "gif")
        return {};
    if (!contentType.isEmpty() && contentType != "image/" + format)
        return {};
    const auto source = reader.size();
    if (source.isEmpty() || source.width() > 4096 || source.height() > 4096
        || qint64(source.width()) * source.height() > 4 * 1024 * 1024)
        return {};
    if (source.width() > bounds.width() || source.height() > bounds.height()) {
        const auto scaled = source.scaled(bounds, Qt::KeepAspectRatio);
        reader.setScaledSize(QSize(qMax(1, scaled.width()), qMax(1, scaled.height())));
    }
    auto image = reader.read();
    if (image.width() > bounds.width() || image.height() > bounds.height())
        image = image.scaled(bounds, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}

QSize chatPreviewDisplaySize(const QSize &source, int availableWidth)
{
    const int width = qBound(1, availableWidth, 320);
    const auto aspect = source.isEmpty() ? QSize(4, 3) : source;
    const auto fitted = aspect.scaled(width, 190, Qt::KeepAspectRatio);
    return {qBound(qMin(width, 68), fitted.width(), width), qBound(54, fitted.height(), 190)};
}

bool ChatImagePreviews::begin(const QUrl &url)
{
    // A failed preview is asked for again: a one-off network failure must not stick to the
    // chat until the account changes. The answer of a known failure is not a change, so the
    // retry does not restart the visible pass, and a preview that failed twice is not asked
    // again until the cache of the failures dropped it.
    if (m_pending.size() >= 2 || !url.isValid() || url.scheme() != QStringLiteral("https") ||
        url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasFragment() ||
        m_pending.contains(url) || m_images.contains(url) || failures(url) >= 2)
        return false;
    m_pending.insert(url);
    return true;
}

ChatImagePreviews::Update ChatImagePreviews::complete(const QUrl &url, const QByteArray &bytes)
{
    if (!m_pending.remove(url))
        return Ignored;
    const auto update = store(url, bytes);
    // Only a picture that was decoded is stored on the disk: a broken one is asked again. The
    // write happens in the background: the interface is not blocked.
    if (!m_failedUrls.contains(url))
        m_diskCache.writeAsync(QStringLiteral("message-image:") + url.toString(QUrl::FullyEncoded), bytes);
    return update;
}

ChatImagePreviews::Update ChatImagePreviews::restore(const QUrl &url)
{
    // The picture of the preview may be on the disk: it is shown at once, without a request to
    // the backend. A damaged entry is skipped and removed by the disk cache.
    const auto bytes = m_diskCache.read(QStringLiteral("message-image:") + url.toString(QUrl::FullyEncoded));
    if (bytes.isEmpty())
        return Ignored;
    // The answer of the backend for this url is not expected any more.
    m_pending.remove(url);
    return store(url, bytes);
}

ChatImagePreviews::Update ChatImagePreviews::store(const QUrl &url, const QByteArray &bytes)
{
    const auto image = bytes.size() <= 512 * 1024 ? decodeChatPreviewRaster(bytes, QSize(640, 400)) : QImage{};
    if (image.isNull())
        return fail(url);
    auto *photo = new QPixmap(QPixmap::fromImage(image));
    if (photo->isNull()) {
        delete photo;
        return fail(url);
    }
    const auto pixels = qsizetype(photo->width()) * photo->height() * 4;
    const auto cost = qMax<qsizetype>(1, (pixels + 1023) / 1024);
    m_images.insert(url, photo, cost);
    // The picture is there: the failure of the earlier attempt does not count any more. The
    // mark of the failure is gone, so the client keeps the loaded preview and does not ask
    // for the original file.
    m_failedUrls.remove(url);
    m_failures.remove(url);
    // The raster cache drops the pixels of the previews that left it. The size stays known,
    // so a repeated decode of an evicted preview does not move the chat rows again.
    const auto size = photo->size();
    if (m_sizes.value(url) == size)
        return Unchanged;
    m_sizes.insert(url, size);
    return Changed;
}

ChatImagePreviews::Update ChatImagePreviews::fail(const QUrl &url)
{
    m_failures.insert(url, new int(failures(url) + 1));
    // The repeated failure of a known preview is not a change: the chat does not move its
    // rows and does not restart the visible pass.
    if (m_failedUrls.contains(url))
        return Unchanged;
    m_failedUrls.insert(url);
    return Changed;
}

int ChatImagePreviews::failures(const QUrl &url) const
{
    const auto *count = m_failures.object(url);
    return count ? *count : 0;
}

QUrl ChatImagePreviews::requestUrl(const QUrl &preferred, const QUrl &original) const
{
    // The broken preview gives way to the original file while the failure is cached. Without
    // an original the chat asks the preview again: the file may be readable already.
    if (preferred.isEmpty())
        return original;
    if (failed(preferred) && !original.isEmpty())
        return original;
    return preferred;
}

void ChatImagePreviews::clear()
{
    m_pending.clear();
    m_images.clear();
    m_sizes.clear();
    m_failedUrls.clear();
    m_failures.clear();
}

} // namespace bx::ui
