#pragma once

#include <QLatin1String>

// Ids of the workspace areas the shell reports through Backend::setVisibleAreas.
// A section's id is its area id, so the shell and the cloud name the same thing the same way.
namespace bx::area {

inline constexpr QLatin1String chats{"chats"};
inline constexpr QLatin1String projects{"projects"};
inline constexpr QLatin1String notifications{"notifications"};
inline constexpr QLatin1String worktime{"worktime"};
inline constexpr QLatin1String calendar{"calendar"};
inline constexpr QLatin1String employees{"employees"};

} // namespace bx::area
