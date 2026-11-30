#pragma once

#include "core/worktime/colleague_workday.h"
#include "ui/glyphs.h"

#include <QColor>

#include <optional>

namespace bx::ui {

// The mark of a colleague's workday on a photo: a glyph in a token colour. None for a day not
// started (the words say it) and for an unknown one. Painters include this alone, without the watch.
struct ColleagueWorkdayBadge {
    Glyph glyph;
    QColor color;
};
std::optional<ColleagueWorkdayBadge> colleagueWorkdayBadge(ColleagueWorkday state);

} // namespace bx::ui
