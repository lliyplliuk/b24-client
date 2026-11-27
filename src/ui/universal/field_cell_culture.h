#pragma once

#include <QLocale>
#include <QTimeZone>

namespace bx::ui {

// How list cells write dates, times and numbers: the user's zone (portal culture, И9) and the
// client's language. Invalid zone: the system local time.
struct FieldCellCulture {
    QTimeZone zone{};
    QLocale names{QLocale::Russian, QLocale::Russia};
};

} // namespace bx::ui
