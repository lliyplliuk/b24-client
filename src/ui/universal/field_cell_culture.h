#pragma once

#include "core/portal_culture.h"

#include <QLocale>
#include <QString>
#include <QTimeZone>

namespace bx::ui {

// How list cells write dates, times and numbers: the date format and zone of the portal culture
// (PortalCulture) and the client's language. Invalid zone: the system local time.
struct FieldCellCulture {
    QTimeZone zone{};
    QLocale names{QLocale::Russian, QLocale::Russia};
    QString dateFormat = QStringLiteral("dd.MM.yyyy"); // a date; a moment is the date, two spaces and HH:mm

    static FieldCellCulture from(const PortalCulture &portal)
    {
        FieldCellCulture culture;
        culture.zone = portal.zone;
        culture.dateFormat = portal.dateFormat;
        return culture;
    }
};

} // namespace bx::ui
