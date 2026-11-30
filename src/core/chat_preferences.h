#pragma once

#include <QSettings>

namespace bx {

QSettings chatPreferences();
QString chatPreferenceKey(const QString &accountScope, QLatin1String preference);

} // namespace bx
