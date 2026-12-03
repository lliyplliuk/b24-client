#include "app/autostart.h"
#include "app/desktop_notification.h"
#include "app/unread_attention.h"
#include "app/incoming_call_presenter.h"
#include "app/sections.h"
#include "app/silent_session_restore.h"
#include "app/single_instance.h"
#include "chromesignin/chrome_signin.h"
#include "cloud/cloud_backend.h"
#include "core/demo_backend.h"
#include "core/operations.h"
#include "core/origin_guard.h"
#include "core/visible_areas.h"
#include "signin/session_restore.h"
#include "signin/session_store.h"
#include "ui/connection_dialog.h"
#include "ui/dialog_chrome.h"
#include "ui/main_window.h"
#include "ui/preview_disk_cache.h"
#include "ui/prompt_dialogs.h"
#include "ui/theme.h"
#include "ui/typography.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QIcon>
#include <QJsonDocument>
#include <QLibraryInfo>
#include <QLoggingCategory>
#include <QMenu>
#include <QPointer>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QTranslator>
#include <QVersionNumber>
#include <QWindow>
#include <algorithm>
#include <cstdio>
#include <optional>

// Packaged builds (Windows ZIP, Linux AppImage) carry a version marker and check GitHub releases.
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
#define BX_CLIENT_UPDATES
#include "app/client_update.h"

#include <QDesktopServices>
#include <QDir>
#include <QMessageBox>
#include <QScopeGuard>
#include <QPushButton>
#include <memory>
#endif

using namespace bx;

namespace {

Q_LOGGING_CATEGORY(appLog, "bitrix24.app")

constexpr qsizetype sessionFrameLimit = 64 * 1024;
const auto lastPortalKey = QLatin1String(signin::lastPortalPreferenceKey);

QUrl asOrigin(QUrl url) {
    url.setPath(QString());
    url.setQuery(QString());
    url.setFragment(QString());
    if (url.scheme() == QStringLiteral("https") && url.port() == 443)
        url.setPort(-1);
    return url;
}

bool safeHeader(const QByteArray &value) {
    return !value.isEmpty() && value.size() < 16384
        && std::all_of(value.cbegin(), value.cend(), [](char character) {
            const auto byte = static_cast<unsigned char>(character);
            return byte >= 32 && byte != 127;
        });
}

bool validSession(const Session &session, bool allowLoopback) {
    const auto &url = session.origin;
    const bool allowed = url.scheme() == QStringLiteral("https")
                         || (allowLoopback && url.scheme() == QStringLiteral("http")
                             && OriginGuard::isLoopback(url));
    return session.isValid() && allowed && !url.authority().contains(QLatin1Char('@'))
        && safeHeader(session.cookie) && safeHeader(session.csrf);
}

Session parseSessionFrame(const QByteArray &line) {
    if (line.size() >= sessionFrameLimit)
        return {};
    const auto values = QJsonDocument::fromJson(line).object();
    const auto origin = values.value(QStringLiteral("origin"));
    const auto cookie = values.value(QStringLiteral("cookie"));
    const auto csrf = values.value(QStringLiteral("csrf"));
    if (!origin.isString() || !cookie.isString() || !csrf.isString())
        return {};

    const QUrl url(origin.toString(), QUrl::StrictMode);
    return {asOrigin(url), cookie.toString().toUtf8(), csrf.toString().toUtf8()};
}

Session sessionFromPipe() {
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly, QFileDevice::DontCloseHandle))
        return {};
    return parseSessionFrame(input.readLine(sessionFrameLimit + 1));
}

void installTrayMenu(QSystemTrayIcon &tray, QMenu &menu, const std::function<void()> &open,
                     const std::function<void()> &quit)
{
    menu.addAction(QStringLiteral("Открыть Битрикс24"), &tray, open);
    menu.addAction(QStringLiteral("Выйти"), &tray, quit);
    tray.setContextMenu(&menu);
    tray.setToolTip(QStringLiteral("Битрикс24"));
    QObject::connect(&tray, &QSystemTrayIcon::activated, &tray, [open](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger)
            open();
    });
    tray.show();
}

Session sessionFromBrowser(const QString &enteredPortal, bool portalGiven, const QString &feedback = {},
                           bool recoverCurrent = false, bool *minimized = nullptr) {
    using signin::RestoreStatus;
    QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
    const auto requested = ConnectionDialog::normalizePortal(
        portalGiven ? enteredPortal : settings.value(lastPortalKey).toString());
    ConnectionDialog dialog(requested);
    if (!feedback.isEmpty())
        dialog.setError(feedback);
    ChromeSignin signIn;
    signin::SessionStore store;
    signin::SessionRestore restore;
    SilentSessionRestore startup;
    Session session;
    Session restoring;
    Session pendingSave;
    QUrl attemptedRestore;
    QUrl activeBrowser;
    bool openOnFallback = false;

    const auto accept = [&](const Session &candidate) {
        session = candidate;
        if (!recoverCurrent)
            settings.setValue(lastPortalKey, candidate.origin.toString(QUrl::FullyEncoded));
        dialog.accept();
        startup.finish();
    };
    const auto launchBrowser = [&](const QUrl &portal) {
        restore.cancel();
        store.cancel();
        pendingSave = {};
        activeBrowser = portal;
        dialog.setWaiting(recoverCurrent
            ? QStringLiteral("Войдите под тем же аккаунтом на странице Битрикс24. Рабочее окно обновится автоматически.")
            : QStringLiteral("Завершите вход на странице Битрикс24. Клиент откроется автоматически."));
        signIn.start(portal);
    };
    const auto handleBlockedRestore = [&] {
        if (!signin::isSessionRestoreBlocked(settings, attemptedRestore))
            return false;
        if (openOnFallback)
            launchBrowser(attemptedRestore);
        else {
            dialog.setError(QStringLiteral("Чтобы открыть этот портал снова, войдите через браузер."));
            startup.finish();
        }
        return true;
    };
    const auto startRestore = [&](const QUrl &portal, bool openBrowserIfNeeded) {
        activeBrowser.clear();
        signIn.cancel();
        attemptedRestore = portal;
        openOnFallback = openBrowserIfNeeded;
        if (handleBlockedRestore())
            return;
        dialog.setCheckingSavedSession();
        store.load(portal);
    };
    const auto cancel = [&] {
        activeBrowser.clear();
        attemptedRestore.clear();
        pendingSave = {};
        signIn.cancel();
        store.cancel();
        restore.cancel();
    };
    QObject::connect(&dialog, &ConnectionDialog::connectRequested, &signIn, [&](const QUrl &portal) {
        if (recoverCurrent) {
            if (portal == requested)
                launchBrowser(portal);
            else
                dialog.setError(QStringLiteral("Введите адрес текущего портала, чтобы восстановить этот вход."));
        } else if (attemptedRestore != portal)
            startRestore(portal, true);
        else
            launchBrowser(portal);
    });
    QObject::connect(&dialog, &ConnectionDialog::addressEdited, &signIn, cancel);
    QObject::connect(&dialog, &QDialog::rejected, &signIn, cancel);
    QObject::connect(&store, &signin::SessionStore::loaded, &dialog, [&](const QByteArray &payload) {
        if (attemptedRestore.isEmpty() || attemptedRestore != dialog.portal() || handleBlockedRestore())
            return;
        const auto candidate = signin::sessionFromStoredPayload(payload, attemptedRestore);
        if (candidate.isValid()) {
            restoring = candidate;
            restore.verify(candidate);
        } else if (openOnFallback) {
            launchBrowser(attemptedRestore);
        } else {
            dialog.resetFeedback();
            startup.finish();
        }
    });
    QObject::connect(&restore, &signin::SessionRestore::verified, &dialog,
                     [&](RestoreStatus status, const Session &candidate) {
        if (attemptedRestore.isEmpty() || attemptedRestore != dialog.portal() || handleBlockedRestore())
            return;
        if (status == RestoreStatus::Authenticated) {
            if (candidate.cookie != restoring.cookie || candidate.csrf != restoring.csrf) {
                pendingSave = candidate;
                store.save(candidate);
            } else {
                accept(candidate);
            }
        } else {
            switch (restoreFailureAction(status, openOnFallback)) {
            case RestoreFailureAction::OfferRetry:
                attemptedRestore.clear();
                dialog.setError(QStringLiteral("Не удалось проверить сохранённый вход. Проверьте подключение и повторите попытку."));
                startup.finish();
                break;
            case RestoreFailureAction::OpenBrowser:
                launchBrowser(attemptedRestore);
                break;
            case RestoreFailureAction::OfferBrowser:
                dialog.setError(QStringLiteral("Портал отклонил сохранённый вход. Откройте браузер, чтобы обновить подключение."));
                startup.finish();
                break;
            }
        }
    });
    QObject::connect(&signIn, &ChromeSignin::failed, &dialog, [&](const QString &message) {
        if (!activeBrowser.isEmpty() && activeBrowser == dialog.portal())
            dialog.setError(message);
    });
    QObject::connect(&signIn, &ChromeSignin::sessionReady, &dialog, [&](const Session &candidate) {
        if (activeBrowser.isEmpty() || activeBrowser != dialog.portal() || candidate.origin != activeBrowser)
            return;
        if (!validSession(candidate, false)) {
            dialog.setError(QStringLiteral("Портал не подтвердил вход. Откройте браузер и попробуйте ещё раз."));
            return;
        }
        if (recoverCurrent) {
            accept(candidate);
            return;
        }
        pendingSave = candidate;
        store.save(candidate);
    });
    QObject::connect(&store, &signin::SessionStore::saved, &dialog, [&](bool persisted) {
        if (!pendingSave.isValid() || pendingSave.origin != dialog.portal())
            return;
        if (persisted)
            signin::clearSessionRestoreBlock(settings, pendingSave.origin);
        accept(pendingSave);
    });

    QMenu menu;
    QSystemTrayIcon tray(QApplication::windowIcon());
    QEventLoop awaitingOpen;
    bool quit = false;
    if (minimized && autostart::startInTray(*minimized, QSystemTrayIcon::isSystemTrayAvailable())) {
        installTrayMenu(tray, menu, [&] {
            *minimized = false;
            awaitingOpen.quit();
        }, [&] {
            quit = true;
            cancel();
            startup.finish();
            awaitingOpen.quit();
        });
    }
    const auto allowDialog = [&] {
        if (!quit && minimized && *minimized && tray.isVisible())
            awaitingOpen.exec();
        tray.hide();
        return !quit;
    };
    if (!requested.isEmpty() && !recoverCurrent) {
        startup.run(dialog, [&] { startRestore(requested, false); }, allowDialog);
    } else if (allowDialog()) {
        if (!requested.isEmpty())
            QTimer::singleShot(0, &dialog, [&] { launchBrowser(requested); });
        dialog.exec();
    }
    return session;
}

class ReadProbe final : public QObject {
public:
    ReadProbe(CloudBackend *backend, QObject *parent) : QObject(parent), m_backend(backend) {
        connect(backend, &Backend::recentChatsLoaded, this, [this](const QVector<Chat> &items) {
            if (m_result.contains(QStringLiteral("chats")))
                return;
            record(QStringLiteral("chats"), int(items.size()));
            if (!items.isEmpty())
                m_backend->requestChatMessages(items.first().id);
        });
        connect(backend, &Backend::chatMessagesLoaded, this, [this](const QString &, const QVector<Message> &items) {
            record(QStringLiteral("messages"), int(items.size()));
        });
        connect(backend, &Backend::projectsLoaded, this, [this](const QVector<Project> &items) {
            if (m_result.contains(QStringLiteral("projects")))
                return;
            record(QStringLiteral("projects"), int(items.size()));
            for (const auto &project : items.mid(0, 4))
                m_projects.append(project.id);
            nextBoard();
        });
        connect(backend, &Backend::boardLoaded, this, [this](const QString &, const QVector<Stage> &stages) {
            int taskCount = 0;
            QString firstTask;
            for (const auto &stage : stages) {
                taskCount += int(stage.tasks.size());
                if (firstTask.isEmpty() && !stage.tasks.isEmpty())
                    firstTask = stage.tasks.front().id;
            }
            record(QStringLiteral("stages"), int(stages.size()));
            record(QStringLiteral("boardTasks"), taskCount);
            if (firstTask.isEmpty()) {
                nextBoard();
                return;
            }
            m_backend->requestTask(firstTask);
        });
        connect(backend, &Backend::taskLoaded, this, [this](const Task &task) {
            record(QStringLiteral("task"), true);
            m_backend->requestTaskMessages(task.id);
        });
        connect(backend, &Backend::taskMessagesLoaded, this, [this](const QString &, const QVector<Message> &items) {
            record(QStringLiteral("taskMessages"), int(items.size()));
        });
        connect(backend, &Backend::notificationsLoaded, this, [this](const QVector<Notification> &items) {
            record(QStringLiteral("notifications"), int(items.size()));
        });
        connect(backend, &Backend::connectionChanged, this, [this](bool online) {
            if (online)
                record(QStringLiteral("pushConnected"), true);
        });
        connect(backend, &Backend::failed, this, [this](const QString &operation, const QString &) {
            const auto kind = parseOperation(operation).kind;
            m_result.insert(QStringLiteral("failed:") + operationName(kind), true);
            if (kind == OperationKind::Board)
                nextBoard();
        });
        QTimer::singleShot(15000, this, [this] { finish(false); });
        backend->setForeground(false);
        backend->start();
        backend->requestRecentChats();
        backend->requestProjects();
        backend->requestNotifications();
    }

private:
    void nextBoard() {
        if (!m_projects.isEmpty())
            m_backend->requestProjectBoard(m_projects.takeFirst());
    }

    void record(const QString &key, const QJsonValue &value) {
        m_result.insert(key, value);
        if (m_result.contains(QStringLiteral("messages")) && m_result.contains(QStringLiteral("task"))
            && m_result.contains(QStringLiteral("taskMessages"))
            && m_result.contains(QStringLiteral("notifications"))
            && m_result.contains(QStringLiteral("pushConnected"))) {
            finish(true);
        }
    }

    void finish(bool ok) {
        if (m_finished)
            return;
        m_finished = true;
        const auto output = QJsonDocument(m_result).toJson(QJsonDocument::Compact);
        fprintf(stdout, "%s\n", output.constData());
        QTimer::singleShot(0, qApp, [ok] { QCoreApplication::exit(ok ? 0 : 2); });
    }

    CloudBackend *m_backend;
    QStringList m_projects;
    QJsonObject m_result;
    bool m_finished = false;
};

struct WorkspaceResult {
    int exitCode;
    bool loggedOut;
    // The scope of the account of the session: the cache of the previews of the account goes
    // away when the account leaves the portal.
    QString accountScope;
};

bool forgetPortal(const QUrl &origin)
{
    signin::SessionStore store;
    QEventLoop wait;
    bool forgotten = false;
    QObject::connect(&store, &signin::SessionStore::forgotten, &wait, [&](bool success) {
        forgotten = success;
        wait.quit();
    });
    store.forget(origin);
    wait.exec();

    if (forgotten) {
        QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
        signin::clearSessionRestoreBlock(settings, origin);
    }
    // The id of the account goes away with the session of the portal: the account left the portal.
    {
        QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
        signin::forgetAccountId(settings, origin);
    }
    return forgotten;
}

WorkspaceResult runWorkspace(QApplication &app, const QIcon &icon, Backend &backend,
                             CloudBackend *cloud, bool readOnly, bool minimized, const QUrl &logoutPortal = {},
                             ClientUpdateFeed *updates = nullptr)
{
    // A new session of the same process (a logout and a login again) works with the cache of
    // the previews again.
    ui::PreviewDiskCache::resume();
    app.setQuitOnLastWindowClosed(true);
    std::optional<bool> connectionOnline;
    QSystemTrayIcon tray(icon);
    desktop::UnreadAttention unreadAttention(backend, tray, icon);
    QObject::connect(&backend, &Backend::connectionChanged, &tray,
                     [&connectionOnline](bool online) { connectionOnline = online; });

    QMenu trayMenu;
    ui::SectionRegistry sections;
    bx::app::registerSections(sections);
    QPointer<MainWindow> window;
    bool loggedOut = false;
    enum class Recovery { None, WaitingForWindow, Browser, Identity, Manual };
    Recovery recovery = Recovery::None;
    bool reauthDialogOpen = false;
    ChromeSignin passiveSignin;
    QElapsedTimer recoveryElapsed;
    QTimer identityDeadline;
    identityDeadline.setSingleShot(true);
    quint64 recoveryAttempt = 0;
    signin::SessionStore sessionStore;
    Session pendingSession;
    bool savingSession = false;
    const auto saveLatestSession = [&] {
        if (loggedOut || savingSession || !pendingSession.isValid())
            return;
        savingSession = true;
        sessionStore.save(pendingSession);
        pendingSession = {};
    };
    const auto canRecover = cloud && !readOnly && !logoutPortal.isEmpty();
    const auto restoreAllowed = [&] {
        if (loggedOut || reauthDialogOpen || !window || !window->isVisible())
            return false;
        QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
        return !signin::isSessionRestoreBlocked(settings, logoutPortal);
    };
    const auto requireManualSignin = [&] {
        if (recovery != Recovery::Browser && recovery != Recovery::Identity
            && recovery != Recovery::WaitingForWindow)
            return;
        const bool verifying = recovery == Recovery::Identity;
        recovery = Recovery::Manual;
        ++recoveryAttempt;
        identityDeadline.stop();
        passiveSignin.cancel();
        if (verifying)
            cloud->cancelSessionRecovery();
        if (window && !loggedOut) {
            qInfo("Portal background sign-in did not recover authorization");
            window->setSessionRecoveryAvailable(true);
        }
    };
    const auto startPassiveSignin = [&] {
        if (recovery != Recovery::WaitingForWindow || !window || !window->isVisible())
            return;
        if (!restoreAllowed()) {
            requireManualSignin();
            return;
        }
        recovery = Recovery::Browser;
        ++recoveryAttempt;
        recoveryElapsed.start();
        qInfo("Portal background sign-in started");
        passiveSignin.restoreInBackground(logoutPortal);
    };
    if (canRecover) {
        QObject::connect(&identityDeadline, &QTimer::timeout, &tray, requireManualSignin);
        QObject::connect(&passiveSignin, &ChromeSignin::failed, &tray, [&] {
            if (recovery == Recovery::Browser)
                requireManualSignin();
        });
        QObject::connect(&passiveSignin, &ChromeSignin::sessionReady, &tray, [&](const Session &candidate) {
            if (recovery != Recovery::Browser)
                return;
            const auto remaining = ChromeSignin::backgroundDeadlineMs - recoveryElapsed.elapsed();
            if (remaining <= 0 || candidate.origin != logoutPortal || !restoreAllowed()) {
                requireManualSignin();
                return;
            }
            recovery = Recovery::Identity;
            identityDeadline.start(static_cast<int>(remaining));
            const auto attempt = recoveryAttempt;
            cloud->recoverSession(candidate, [&, attempt] {
                return recovery == Recovery::Identity && attempt == recoveryAttempt
                    && !recoveryElapsed.hasExpired(ChromeSignin::backgroundDeadlineMs) && restoreAllowed();
            });
        });
        QObject::connect(cloud, &Backend::failed, &tray, [&](const QString &operation, const QString &) {
            if (recovery == Recovery::Identity && parseOperation(operation).kind == OperationKind::SessionRecovery)
                requireManualSignin();
        });
        QObject::connect(&sessionStore, &signin::SessionStore::saved, &tray, [&](bool) {
            savingSession = false;
            saveLatestSession();
        });
        QObject::connect(cloud, &CloudBackend::sessionUpdated, &tray, [&](const Session &session) {
            pendingSession = session;
            saveLatestSession();
        });
        QObject::connect(cloud, &CloudBackend::sessionRejected, &tray, [&] {
            recovery = Recovery::WaitingForWindow;
            QTimer::singleShot(0, &tray, startPassiveSignin);
        });
        QObject::connect(cloud, &CloudBackend::sessionRecovered, &tray, [&] {
            recovery = Recovery::None;
            identityDeadline.stop();
            if (window) {
                window->setSessionRecoveryAvailable(false);
                window->setStatus(QStringLiteral("Вход в портал обновлён"), false, true);
            }
        });
    }
    const auto updateWorkspaceActivity = [&] {
        const auto *native = window ? window->windowHandle() : nullptr;
        const bool visible = native && native->isVisible() && native->visibility() != QWindow::Minimized;
        cloud->setWorkspaceVisible(visible);
        cloud->setForeground(visible && app.applicationState() == Qt::ApplicationActive);
    };
    if (cloud)
        QObject::connect(&app, &QGuiApplication::applicationStateChanged, &tray, updateWorkspaceActivity);
    const auto showWindow = [&] {
        if (loggedOut)
            return;
        const bool creating = !window;
        if (creating) {
            window = new MainWindow(&backend, sections, readOnly);
            if (updates)
                window->setClientUpdateFeed(updates);
            window->setLogoutAvailable(!logoutPortal.isEmpty());
            QObject::connect(window, &MainWindow::logoutRequested, &tray, [&] {
                if (logoutPortal.isEmpty() || loggedOut)
                    return;
                if (!window->confirmWorkspaceClose())
                    return;
                QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
                if (!signin::blockSessionRestore(settings, logoutPortal)) {
                    window->setStatus(QStringLiteral("Не удалось сохранить выход из портала. Проверьте доступность настроек."));
                    return;
                }
                loggedOut = true;
                requireManualSignin();
                sessionStore.cancel();
                pendingSession = {};
                // The cache of the previews of the account goes away with the account: it is
                // removed in one place, when the workspace of the session ends.
                window->hide();
                tray.hide();
                app.exit(0);
            });
            if (connectionOnline)
                window->onConnectionChanged(*connectionOnline);
            window->setSessionRecoveryAvailable(recovery == Recovery::Manual);
            window->setAttribute(Qt::WA_DeleteOnClose);
            if (cloud) {
                QObject::connect(window, &MainWindow::historyClosed, cloud, &CloudBackend::clearOpenHistory);
                QObject::connect(window, &QObject::destroyed, cloud, [cloud] {
                    cloud->setForeground(false);
                    cloud->setWorkspaceVisible(false);
                    cloud->clearOpenHistory(false);
                    cloud->clearOpenHistory(true);
                });
            }
            if (canRecover) {
                QObject::connect(window, &QObject::destroyed, &tray, [&] {
                    if (recovery == Recovery::Browser || recovery == Recovery::Identity)
                        requireManualSignin();
                });
                QObject::connect(window, &MainWindow::sessionRecoveryRequested, &tray, [&] {
                    if (recovery != Recovery::Manual || reauthDialogOpen || loggedOut)
                        return;
                    reauthDialogOpen = true;
                    const auto candidate = sessionFromBrowser(logoutPortal.toString(), true, {}, true);
                    reauthDialogOpen = false;
                    if (!loggedOut && candidate.isValid())
                        cloud->recoverSession(candidate);
                });
            }
        }
        if (window->isMinimized())
            window->setWindowState(window->windowState() & ~Qt::WindowMinimized);
        window->show();
        if (creating)
            unreadAttention.setWindow(window);
        if (cloud && creating && window->windowHandle())
            QObject::connect(window->windowHandle(), &QWindow::visibilityChanged, &tray, updateWorkspaceActivity);
        window->raise();
        window->activateWindow();
        if (recovery == Recovery::WaitingForWindow)
            QTimer::singleShot(0, &tray, startPassiveSignin);
        if (cloud)
            updateWorkspaceActivity();
    };

    const bool trayAvailable = QSystemTrayIcon::isSystemTrayAvailable();
    if (trayAvailable) {
        app.setQuitOnLastWindowClosed(false);
        installTrayMenu(tray, trayMenu, showWindow, [&] {
            if (!window || window->closeWorkspace())
                app.exit(0);
        });
        if (cloud)
            QObject::connect(&tray, &QSystemTrayIcon::messageClicked, &tray, showWindow);
    }
    if (cloud) {
        QObject::connect(cloud, &CloudBackend::notificationReceived, &tray, [&](const Notification &notice) {
            if (desktop::shouldShowNotification(app.applicationState(), loggedOut))
                desktop::showNotification(tray, notice, cloud);
        });
    }

    desktop::IncomingCallPresenter incomingCalls(backend, tray);
    if (cloud)
        unreadAttention.setPopupOwner(cloud);

    if (!autostart::startInTray(minimized, trayAvailable))
        showWindow();
    else if (cloud)
        updateWorkspaceActivity();
    backend.start();
    const auto exitCode = app.exec();
    requireManualSignin();
    if (cloud)
        desktop::closeNotifications(*cloud);
    // The scope of the account is taken before the backend stops: the stop clears the user of
    // the account, and the scope of an empty user is empty.
    const auto accountScope = backend.settingsScope();
    backend.stop();
    app.setQuitOnLastWindowClosed(false);
    delete window.data();
    return {exitCode, loggedOut, accountScope};
}

} // namespace

int main(int argc, char **argv) {
#ifdef Q_OS_LINUX
    // QTBUG-119136: Qt Wayland before 6.6.2 unmaximizes the window when minimizing it.
    const auto qtVersion = QVersionNumber::fromString(QLatin1String(qVersion()));
    if (qtVersion < QVersionNumber(6, 6, 2) && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")
        && qgetenv("XDG_SESSION_TYPE") == "wayland" && !qEnvironmentVariableIsEmpty("DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "xcb;wayland");
#endif
    QApplication app(argc, argv);
    // The background work of the cache of the previews is stopped when the process really goes
    // away: a new session of the same process (a logout and a login again) still works with the
    // cache. The guard is destroyed before the application: the records that are still on their
    // way are done before the process leaves.
    const auto stopPreviewCache = qScopeGuard([] {
        ui::PreviewDiskCache::stop();
        ui::PreviewDiskCache::waitForBackgroundWork();
    });
    ui::installApplicationTypography(app);
    theme::installPalette(app);
    ui::installDialogChrome(app);
    QTranslator qtTranslator;
    if (qtTranslator.load(QStringLiteral("qtbase_ru"), QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&qtTranslator);
    app.setQuitOnLastWindowClosed(false);
    QCoreApplication::setApplicationName(QStringLiteral("bitrix24-client"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0-pilot"));
#ifdef BX_CLIENT_UPDATES
#ifdef Q_OS_WIN
    const auto &updatePackage = update::windowsPackage();
#else
    const auto &updatePackage = update::linuxPackage();
#endif
    // A source build has no marker next to the executable and never checks for updates.
    const auto packagedVersion = update::readPackageVersion(
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("bitrix24-version.txt")));
    if (!packagedVersion.isEmpty())
        QCoreApplication::setApplicationVersion(packagedVersion);
#endif
    app.setDesktopFileName(desktop::desktopEntryId());
    QIcon icon;
    for (const auto size : {16, 22, 24, 32, 48, 64, 128, 256})
        icon.addFile(QStringLiteral(":/app-icon/%1.png").arg(size), QSize(size, size));
    app.setWindowIcon(icon);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Лёгкий клиент облачного Битрикс24."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption demoOpt(QStringLiteral("demo"), QStringLiteral("Демо-режим без сети."));
    const QCommandLineOption portalOpt(QStringLiteral("portal"), QStringLiteral("Адрес портала."),
                                       QStringLiteral("url"));
    const QCommandLineOption stdinOpt(QStringLiteral("session-stdin"),
                                      QStringLiteral("Импортировать сессию через stdin. Режим чтения."));
    const QCommandLineOption probeOpt(QStringLiteral("probe"),
                                      QStringLiteral("Проверить чтение и Push&Pull без окна."));
    const QCommandLineOption loopbackOpt(QStringLiteral("allow-loopback"),
                                         QStringLiteral("Разрешить loopback для локальных тестов."));
    const QCommandLineOption minimizedOpt(QStringLiteral("minimized"),
                                          QStringLiteral("Запустить свёрнутым в системный трей."));
    parser.addOptions({minimizedOpt, demoOpt, portalOpt, stdinOpt, probeOpt, loopbackOpt});
    parser.process(app);

    bool minimized = parser.isSet(minimizedOpt);
    const bool readOnly = parser.isSet(stdinOpt);
    const bool probe = parser.isSet(probeOpt);
    const bool allowLoopback = parser.isSet(loopbackOpt);
    const bool demo = parser.isSet(demoOpt);
    const bool portalGiven = parser.isSet(portalOpt);
    if ((probe && !readOnly) || (readOnly && (demo || portalGiven)) || (demo && portalGiven)) {
        fputs("Use --probe with --session-stdin. Choose only one of --session-stdin, --portal and --demo.\n",
              stderr);
        return 1;
    }

    if (demo) {
        DemoBackend backend;
        return runWorkspace(app, icon, backend, nullptr, false, minimized).exitCode;
    }
    if (readOnly) {
        auto session = sessionFromPipe();
        if (!validSession(session, allowLoopback)) {
            fputs("Invalid session input. Expected HTTPS origin, cookie and csrf.\n", stderr);
            return 1;
        }
        CloudBackend backend(std::move(session), allowLoopback);
        if (probe) {
            ReadProbe diagnostic(&backend, &app);
            return app.exec();
        }
        return runWorkspace(app, icon, backend, &backend, true, minimized).exitCode;
    }

    const SingleInstance instance;
    if (instance.status() == SingleInstance::AlreadyRunning && !ui::confirmSecondInstance())
        return 0;

    ClientUpdateFeed updates;
#ifdef BX_CLIENT_UPDATES
    QPointer<QMessageBox> updateNotice;
    std::unique_ptr<update::ClientUpdateChecker> updateChecker;
    if (!packagedVersion.isEmpty()) {
        updateChecker = std::make_unique<update::ClientUpdateChecker>(updatePackage, packagedVersion,
            [&updateNotice, &icon, &minimized, &updates, &updatePackage](const update::ClientRelease &release) {
                if (autostart::startInTray(minimized, QSystemTrayIcon::isSystemTrayAvailable())
                    && !QApplication::activeWindow()) {
                    updates.publish(release.tag, release.downloadUrl, updatePackage.platform,
                                    updatePackage.downloadLabel);
                    return;
                }
                if (updateNotice)
                    updateNotice->close();
                auto *notice = new QMessageBox(QMessageBox::Information, QStringLiteral("Доступно обновление"),
                    QStringLiteral("Доступна версия Битрикс24 %1 для %2.").arg(release.tag, updatePackage.platform),
                    QMessageBox::Close);
                updateNotice = notice;
                notice->setAttribute(Qt::WA_DeleteOnClose);
                notice->setAttribute(Qt::WA_ShowWithoutActivating);
                notice->setWindowModality(Qt::NonModal);
                notice->setTextFormat(Qt::PlainText);
                notice->setWindowIcon(icon);
                auto *download = notice->addButton(updatePackage.downloadLabel, QMessageBox::AcceptRole);
                notice->setDefaultButton(QMessageBox::Close);
                QObject::connect(download, &QPushButton::clicked, notice, [url = release.downloadUrl] {
                    QDesktopServices::openUrl(url);
                });
                notice->show();
            },
            [&updates, &updatePackage](const update::ClientRelease &release) {
                updates.publish(release.tag, release.downloadUrl, updatePackage.platform, updatePackage.downloadLabel);
            });
        updateChecker->start();
    }
#endif

    auto session = sessionFromBrowser(parser.value(portalOpt), portalGiven, {}, false, &minimized);
    while (session.isValid()) {
        const auto origin = session.origin;
        {
            CloudBackend backend(std::move(session), allowLoopback);
            // The id of the account is remembered with the session of the portal: the cache of the
            // previews of the account goes away when the account leaves the portal, even when the
            // portal did not answer this time.
            QObject::connect(&backend, &Backend::accountScopeChanged, &backend, [&backend, &origin] {
                QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
                signin::saveAccountId(settings, origin, backend.currentUserId());
            });
            const auto result = runWorkspace(app, icon, backend, &backend, false, minimized, origin, &updates);
            minimized = false;
            if (!result.loggedOut)
                return result.exitCode;
            // The account left the portal: the cache of the previews of the account goes away.
            // The scope of the account is the scope of the session; when the portal did not answer
            // this time, it is the scope of the account of the last session. A failure of the
            // removal does not stop the logout.
            QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
            const auto scope = result.accountScope.isEmpty()
                ? CloudBackend::accountScope(origin, signin::savedAccountId(settings, origin))
                : result.accountScope;
            if (!ui::PreviewDiskCache::removeAccount(scope))
                qCWarning(appLog) << "The cache of the previews of the account is not removed";
        }
        const auto feedback = forgetPortal(origin) ? QString{}
            : QStringLiteral("Не удалось удалить сохранённую сессию: вход по ней заблокирован. "
                             "Введите адрес портала, чтобы продолжить.");

        // A command-line portal only selects the initial workspace.
        session = sessionFromBrowser({}, true, feedback);
    }
    return 0;
}
