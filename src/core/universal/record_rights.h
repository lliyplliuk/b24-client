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
    QSet<QString> hiddenFields{}; // fields the user may not see: views do not show them at all

    bool canView(const QString &field) const { return read && !hiddenFields.contains(field); }
    bool canEdit(const QString &field) const
    {
        return update && !lockedFields.contains(field) && !hiddenFields.contains(field);
    }
};

} // namespace bx
