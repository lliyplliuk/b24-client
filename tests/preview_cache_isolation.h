#pragma once

#include "ui/preview_disk_cache.h"

#include <QDir>
#include <QStandardPaths>
#include <QThreadPool>

namespace test_isolation {

// The cache of the previews belongs to the test: every test starts with an empty one, the
// pictures of the other tests are not read and the cache of the owner is never touched.
inline void useEmptyPreviewCache()
{
    // The paths of the test mode are not the paths of the owner: the cache of the application
    // is not touched by a test.
    QStandardPaths::setTestModeEnabled(true);
    // The background writes of the preview cache are done before the cache is emptied: a write
    // that is still running must not write into the cache of the next test.
    bx::ui::PreviewDiskCache::waitForBackgroundWork();
    QThreadPool::globalInstance()->waitForDone();
    QDir(bx::ui::PreviewDiskCache::defaultRoot()).removeRecursively();
}

} // namespace test_isolation
