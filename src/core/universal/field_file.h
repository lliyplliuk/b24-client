#pragma once

#include <QString>
#include <QUrl>

namespace bx {

// A file already on the portal (id), or a new one to upload: a local file (localPath) or an
// existing Disk object to attach (diskObjectId). Blank only when all three are empty.
struct FieldFile {
    QString id;
    QString name;
    QUrl url{};
    qint64 size = 0;
    QString localPath{};
    QString diskObjectId{};

    bool isUpload() const { return id.isEmpty() && (!localPath.isEmpty() || !diskObjectId.isEmpty()); }
    bool isBlank() const { return id.isEmpty() && localPath.isEmpty() && diskObjectId.isEmpty(); }

    bool operator==(const FieldFile &other) const
    {
        return id == other.id && name == other.name && url == other.url && size == other.size
            && localPath == other.localPath && diskObjectId == other.diskObjectId;
    }
};

} // namespace bx
