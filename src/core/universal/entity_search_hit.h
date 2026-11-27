#pragma once

#include <QString>
#include <QUrl>

namespace bx {

// One entity found by EntitySearch: a person, a department, a CRM item, a catalogue element.
struct EntitySearchHit {
    QString entityType; // "user", "department", "crm:contact", "iblock:element"
    QString id;
    QString title;
    QString subtitle{}; // position, company, section: what tells two equal titles apart
    QUrl avatar{};
};

} // namespace bx
