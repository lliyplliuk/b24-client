#pragma once

#include <QString>
#include <QStringList>

namespace bx {

// One section of a record card: a titled group of fields in the order the card shows them, open or
// collapsed when the card opens (ENTITY_CONFIG section, crm.item.details.configuration element).
struct CardSection {
    QString id;
    QString title;
    QStringList fields{};
    bool collapsed = false;

    bool operator==(const CardSection &other) const
    {
        return id == other.id && title == other.title && fields == other.fields && collapsed == other.collapsed;
    }
};

} // namespace bx
