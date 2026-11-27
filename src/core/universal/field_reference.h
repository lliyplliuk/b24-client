#pragma once

#include <QString>
#include <QUrl>

namespace bx {

// Id of a user, department, option, stage, iblock or hlblock element, with the display data the
// portal sent alongside (name, avatar, page). Display data is not identity: equality is by id only,
// so a fresher title is not a change and not a conflict.
struct FieldReference {
    QString id;
    QString title{};
    QUrl avatar{};
    QUrl url{};

    bool operator==(const FieldReference &other) const { return id == other.id; }
};

} // namespace bx
