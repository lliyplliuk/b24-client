#pragma once

#include "core/session.h"

#include <QObject>
#include <QTimer>
#include <memory>

class QSettings;

namespace bx::signin {

inline constexpr char lastPortalPreferenceKey[] = "connection/lastPortal";

// The keyring call runs in a thread of its own: it is given this long to answer before the
// store gives it up. The number belongs to the store, the tests read it from here.
inline constexpr int keyringDeadlineMs = 3000;

// The portal session is kept in the system keyring where there is one: the Secret Service of
// the session bus on Linux. Where there is no keyring the store keeps nothing and answers at
// once: there is no deadline to wait for there.
bool keyringAvailable();

bool blockSessionRestore(QSettings &settings, const QUrl &portal);
bool isSessionRestoreBlocked(QSettings &settings, const QUrl &portal);
void clearSessionRestoreBlock(QSettings &settings, const QUrl &portal);

// The id of the portal user of the last session of the portal: the cache of the previews of the
// account goes away when the account leaves the portal, even when the portal did not answer this
// time. The id of the account is not a secret, so it is kept with the preferences of the portal
// and not in the keyring with the session.
QString savedAccountId(QSettings &settings, const QUrl &portal);
void saveAccountId(QSettings &settings, const QUrl &portal, const QString &userId);
void forgetAccountId(QSettings &settings, const QUrl &portal);

QByteArray storedSessionPayload(const Session &session);
Session sessionFromStoredPayload(const QByteArray &payload, const QUrl &requestedPortal);

class SessionStore final : public QObject {
    Q_OBJECT
public:
    explicit SessionStore(QObject *parent = nullptr);
    ~SessionStore() override;

    void load(const QUrl &portal);
    void save(const Session &session);
    void forget(const QUrl &portal);
    void cancel();

signals:
    void loaded(const QByteArray &payload);
    void saved(bool persisted);
    void forgotten(bool removed);

private:
    enum class Operation { Load, Save, Forget };
    struct Job;
    void start(const QUrl &portal, Operation operation, QByteArray payload = {});
    void finish(const std::shared_ptr<Job> &job);
    void report(Operation operation, bool succeeded, const QByteArray &payload = {});

    std::shared_ptr<Job> m_job;
    QTimer m_deadline;
};

} // namespace bx::signin
