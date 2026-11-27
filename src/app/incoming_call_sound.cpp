#include "app/incoming_call_sound.h"

#include "core/tunables.h"

#include <QApplication>
#include <utility>

#ifdef Q_OS_WIN
#include <QLibrary>
#include <qt_windows.h>
#include <mmsystem.h>
#endif

#ifdef Q_OS_LINUX
#include <QProcess>
#include <QStandardPaths>
#endif

namespace bx::desktop {

#ifdef Q_OS_WIN
namespace {

void setSystemRingtone(bool enabled)
{
    // WinMM is an optional sound service on Windows installations.
    static const auto play = reinterpret_cast<decltype(&PlaySoundW)>(
        QLibrary::resolve(QStringLiteral("winmm"), "PlaySoundW"));
    if (play)
        play(enabled ? L"SystemNotification" : nullptr, nullptr,
             enabled ? SND_ALIAS | SND_ASYNC | SND_LOOP | SND_SYSTEM : 0);
}

} // namespace
#endif

IncomingCallSound::~IncomingCallSound()
{
    if (!m_ringing.isEmpty())
        stop();
}

void IncomingCallSound::setRinging(QObject *source, bool ringing)
{
    if (!source || m_ringing.contains(source) == ringing)
        return;
    if (ringing) {
        m_ringing.insert(source, connect(source, &QObject::destroyed, this, [this](QObject *object) {
            setRinging(object, false);
        }));
        if (m_ringing.size() == 1)
            start();
    } else {
        disconnect(m_ringing.take(source));
        if (m_ringing.isEmpty())
            stop();
    }
}

void IncomingCallSound::start()
{
#ifdef Q_OS_WIN
    setSystemRingtone(true);
#elif defined(Q_OS_LINUX)
    m_remainingPlayers = {QStringLiteral("canberra-gtk-play"), QStringLiteral("paplay"), QStringLiteral("pw-play")};
    m_player = new QProcess(this);
    // The melody repeats only after a player that really played; an instant exit would spin the CPU.
    connect(m_player, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (code != 0 || status != QProcess::NormalExit)
            tryNextPlayer();
        else if (m_playStarted.isValid() && m_playStarted.elapsed() >= bx::tunables::kIncomingCallRepeatMinPlayMs) {
            m_playStarted.start();
            m_player->start();
        }
    });
    connect(m_player, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            tryNextPlayer();
    });
    tryNextPlayer();
#else
    QApplication::beep();
#endif
}

#ifdef Q_OS_LINUX
void IncomingCallSound::tryNextPlayer()
{
    while (!m_remainingPlayers.isEmpty()) {
        const auto program = m_remainingPlayers.takeFirst();
        if (QStandardPaths::findExecutable(program).isEmpty())
            continue;
        QStringList args;
        if (program == QLatin1String("canberra-gtk-play")) {
            args.append(QStringLiteral("--id=message-new-instant"));
        } else {
            const auto sample = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                QStringLiteral("sounds/freedesktop/stereo/message-new-instant.oga"));
            if (sample.isEmpty())
                continue;
            args.append(sample);
        }
        m_player->setProgram(program);
        m_player->setArguments(args);
        m_playStarted.start();
        m_player->start();
        return;
    }
    QApplication::beep();
}
#endif

void IncomingCallSound::stop()
{
#ifdef Q_OS_WIN
    setSystemRingtone(false);
#elif defined(Q_OS_LINUX)
    if (auto *player = std::exchange(m_player, nullptr)) {
        player->disconnect(this);
        if (player->state() == QProcess::NotRunning) {
            player->deleteLater();
        } else {
            // Keep the object alive until Qt has reaped the stopped player.
            player->setParent(QCoreApplication::instance());
            connect(player, &QProcess::finished, player, &QObject::deleteLater);
            connect(player, &QProcess::errorOccurred, player, [player](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart)
                    player->deleteLater();
            });
            player->kill();
        }
    }
#endif
}

} // namespace bx::desktop
