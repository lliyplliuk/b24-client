#pragma once

#include <QString>
#include <QUrl>

namespace bx {

// Link to another entity (EntityLink, Client). Equality is by entity type and id; title, avatar
// and url are display data.
struct FieldLink {
    QString entityType; // "crm:contact", "disk:file"
    QString id;
    QString title{};
    QUrl avatar{};
    QUrl url{};

    bool operator==(const FieldLink &other) const { return entityType == other.entityType && id == other.id; }
};

} // namespace bx
