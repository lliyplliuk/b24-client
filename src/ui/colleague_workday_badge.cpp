#include "ui/colleague_workday_badge.h"

#include "ui/theme.h"

namespace bx::ui {

std::optional<ColleagueWorkdayBadge> colleagueWorkdayBadge(ColleagueWorkday state)
{
    const auto &colors = theme::palette();
    switch (state) {
    case ColleagueWorkday::Running: return ColleagueWorkdayBadge{Glyph::Play, colors.accent};
    case ColleagueWorkday::Paused: return ColleagueWorkdayBadge{Glyph::Pause, colors.calendarOrange};
    case ColleagueWorkday::Finished: return ColleagueWorkdayBadge{Glyph::Stop, colors.muted};
    case ColleagueWorkday::NotStarted:
    case ColleagueWorkday::Unknown: break;
    }
    return std::nullopt;
}

} // namespace bx::ui
