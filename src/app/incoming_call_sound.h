#pragma once

#include <QHash>
#include <QElapsedTimer>
#include <QObject>
#include <QStringList>

class QProcess;

namespace bx::desktop {

// Stock notification sound while at least one incoming call is ringing.
class IncomingCallSound final : public QObject {
public:
    explicit IncomingCallSound(QObject *parent = nullptr) : QObject(parent) {}
    ~IncomingCallSound() override;
    void setRinging(QObject *source, bool ringing);

private:
    void start();
    void stop();
    QHash<QObject *, QMetaObject::Connection> m_ringing;
#ifdef Q_OS_LINUX
    void tryNextPlayer();
    QProcess *m_player = nullptr;
    QElapsedTimer m_playStarted;
    QStringList m_remainingPlayers;
#endif
};

} // namespace bx::desktop
