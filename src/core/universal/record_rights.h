#pragma once

#include <QSet>
#include <QString>

namespace bx {

// What the current user may do with one record. Defaults deny writes: a source grants them.
struct RecordRights {
    bool read = true;
    bool update = false;
    bool remove = false;
    QSet<QString> lockedFields{}; // fields the user may not change even with update

    bool canEdit(const QString &field) const { return update && !lockedFields.contains(field); }
};

} // namespace bx
