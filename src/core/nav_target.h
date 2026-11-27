#pragma once

#include <QString>
#include <QVariantMap>

namespace bx {

// Where a portal link or a notification leads: a workspace section by its string id and
// an object inside it. The open set of sections never needs an enum.
struct NavTarget {
    QString sectionId;         // "chats", "projects", "calendar"
    QString entityType;        // "chat", "task", "event"
    QString entityId;
    QVariantMap params;        // message id, project id, instance date…
};

} // namespace bx
