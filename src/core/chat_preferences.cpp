#include "core/chat_preferences.h"
#include "core/backend.h"

#include <QCryptographicHash>

namespace bx {

QSettings chatPreferences()
{
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("bitrix24-client"),
                     QStringLiteral("bitrix24-client"));
}

QString chatPreferenceKey(const QString &accountScope, QLatin1String preference)
{
    if (accountScope.isEmpty())
        return {};
    const auto key = QCryptographicHash::hash(accountScope.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QStringLiteral("ui/accounts/") + QString::fromLatin1(key) + QLatin1Char('/') + preference;
}

// Backend has no dedicated .cpp file; its account-scoped chat preference lives here.
bool Backend::showDismissedChats() const
{
    if (!m_showDismissedChats) {
        const auto key = chatPreferenceKey(settingsScope(), QLatin1String("showDismissedChats"));
        m_showDismissedChats = !key.isEmpty() && chatPreferences().value(key, false).toBool();
    }
    return *m_showDismissedChats;
}

void Backend::setShowDismissedChats(bool show)
{
    if (show == showDismissedChats())
        return;
    const auto key = chatPreferenceKey(settingsScope(), QLatin1String("showDismissedChats"));
    if (key.isEmpty() && !isDemo())
        return;
    if (!key.isEmpty())
        chatPreferences().setValue(key, show);
    m_showDismissedChats = show;
    emit showDismissedChatsChanged();
}

} // namespace bx
