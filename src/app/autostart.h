#pragma once

#include <QString>

namespace bx::autostart {

bool isEnabled(const QString &location = {});
bool setEnabled(bool enabled, const QString &location = {});
bool startInTray(bool minimized, bool trayAvailable);

} // namespace bx::autostart
