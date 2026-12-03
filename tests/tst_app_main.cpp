// The application shell (src/app/main.cpp) in-process: main.cpp is compiled into this test with its main()
// renamed to bx_client_main, and each ctest entry runs one scenario: `tst_app_main <scenario>`. A driver
// installed when the application object is created acts like the user (finds the sign-in dialog and the
// workspace window, types, clicks, closes) and checks what the user sees and what reaches the portal.
//
// Nothing real is touched: settings and data live in a temporary home, the session bus is a missing socket
// (no keyring, no notifications), Chrome is tests/fake_chrome.cpp on PATH, and the portal is CloudFixture,
// over HTTPS through TlsPortal with a test certificate trusted only inside this process.

#include "cloud_fixture.h"
#include "pilot_fixture.h"
#include "test_isolation.h"
#include "tls_portal.h"

#include "cloud/cloud_backend.h"
#include "signin/session_store.h"
#include "ui/preview_disk_cache.h"
#include "ui/connection_dialog.h"
#include "ui/main_window.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLockFile>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <cstdio>
#include <functional>
#include <memory>

int bx_client_main(int argc, char **argv);

namespace {

using namespace bx;

struct Step {
    QString name;
    std::function<bool()> ready;
    std::function<void()> act;
};

QStringList g_failures;
void expect(bool condition, const QString &what)
{
    if (!condition)
        g_failures.append(what);
}

template <typename Widget>
Widget *visibleTop()
{
    for (auto *widget : QApplication::topLevelWidgets()) {
        if (auto *match = qobject_cast<Widget *>(widget); match && match->isVisible())
            return match;
    }
    return nullptr;
}

QString dialogFeedback(ConnectionDialog *dialog)
{
    QStringList texts;
    for (auto *label : dialog->findChildren<QLabel *>()) {
        if (label->isVisible())
            texts.append(label->text());
    }
    return texts.join(QLatin1Char('\n'));
}

void submitAddress(ConnectionDialog *dialog, const QString &address)
{
    auto *edit = dialog->findChild<QLineEdit *>();
    if (!edit) {
        g_failures.append(QStringLiteral("no address field"));
        return;
    }
    if (!address.isNull()) {
        edit->selectAll();
        QTest::keyClicks(edit, address); // addressEdited: whatever was in flight is cancelled
    }
    QTest::keyClick(edit, Qt::Key_Return);
}

QStringList chromeMethods(const QString &log)
{
    QFile file(log);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

QString statusText();

// What the client logs about its portal session (qCInfo of bitrix24.session), counted by message.
QHash<QString, int> g_logged;
QtMessageHandler g_previousHandler = nullptr;
void countMessages(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    ++g_logged[message];
    if (g_previousHandler)
        g_previousHandler(type, context, message);
}
int renewals()
{
    return g_logged.value(QStringLiteral("Portal authorization renewed"));
}

// Advances the scenario on a timer; any step that waits too long fails the run and closes everything.
class Driver final : public QObject {
public:
    QList<Step> steps;
    std::function<void()> whenIdle;
    int timeoutMs = 25000;

    void begin()
    {
        m_tick.setInterval(50);
        QObject::connect(&m_tick, &QTimer::timeout, this, [this] { advance(); });
        m_tick.start();
        m_clock.start();
    }
    void then(const QString &name, std::function<bool()> ready, std::function<void()> act)
    {
        steps.append({name, std::move(ready), std::move(act)});
    }

private:
    void advance()
    {
        if (steps.isEmpty()) {
            if (whenIdle)
                whenIdle();
            return;
        }
        if (steps.first().ready()) {
            const auto step = steps.takeFirst();
            m_clock.restart();
            step.act();
            return;
        }
        if (m_clock.elapsed() > timeoutMs) {
            g_failures.append(QStringLiteral("timed out waiting: ") + steps.first().name
                              + QStringLiteral(" (status: ") + statusText() + QLatin1Char(')'));
            steps.clear();
            for (auto *widget : QApplication::topLevelWidgets()) {
                if (auto *dialog = qobject_cast<QDialog *>(widget); dialog && dialog->isVisible())
                    dialog->reject();
            }
            QTimer::singleShot(0, qApp, [] {
                for (auto *widget : QApplication::topLevelWidgets())
                    widget->close();
                QCoreApplication::exit(99);
            });
        }
    }

    QTimer m_tick;
    QElapsedTimer m_clock;
};

struct World {
    QTemporaryDir home;
    QString chromeLog;
    std::unique_ptr<QLockFile> instanceLock;
    std::unique_ptr<cloud_test::CloudFixture> fixture;
    std::unique_ptr<tls_test::TlsPortal> portal;
    Driver *driver = nullptr;

    QString https() const { return portal->origin().toString(); }
};

// The directory of the cache of the previews of the account of the session.
QString previewCachePath(const World &world)
{
    const auto scope = bx::CloudBackend::accountScope(QUrl(world.https()),
                                                      QString::number(world.fixture->currentUserId));
    bx::ui::PreviewDiskCache cache;
    cache.setAccountScope(scope);
    return cache.accountPath();
}

QString instanceLockPath()
{
    const QSettings settings(QSettings::IniFormat, QSettings::UserScope,
                             QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
    const QDir directory = QFileInfo(settings.fileName()).absoluteDir();
    expect(directory.mkpath(QStringLiteral(".")), QStringLiteral("create settings directory"));
    return directory.filePath(QStringLiteral("client-instance.lock"));
}

void holdInstanceLock(World &world)
{
    world.instanceLock = std::make_unique<QLockFile>(instanceLockPath());
    expect(world.instanceLock->tryLock(0), QStringLiteral("fixture owns the instance lock"));
}

World *g_world = nullptr;
std::function<void(World &)> g_prepare; // runs once the application object exists

void preRoutine()
{
    auto &world = *g_world;
    world.fixture = std::make_unique<cloud_test::CloudFixture>();
    expect(world.fixture->start(), QStringLiteral("fixture starts"));
    world.portal = std::make_unique<tls_test::TlsPortal>();
    expect(world.portal->start(world.fixture->session().origin.port()), QStringLiteral("TLS portal starts"));
    tls_test::trustTestCertificate();
    world.driver = new Driver;
    if (g_prepare)
        g_prepare(world);
    world.driver->begin();
}

QByteArray sessionLine(const QUrl &origin, const QByteArray &cookie, const QByteArray &csrf)
{
    return "{\"origin\":\"" + origin.toString().toUtf8() + "\",\"cookie\":\"" + cookie + "\",\"csrf\":\"" + csrf
        + "\"}\n";
}

void feedStdin(World &world, const QByteArray &line)
{
    const auto path = world.home.filePath(QStringLiteral("stdin"));
    QFile file(path);
    file.open(QIODevice::WriteOnly);
    file.write(line);
    file.close();
    if (!std::freopen(QFile::encodeName(path).constData(), "r", stdin))
        g_failures.append(QStringLiteral("stdin redirect"));
}

MainWindow *workspace()
{
    return visibleTop<MainWindow>();
}

QListWidget *chatList(MainWindow *window)
{
    return bx::test::findAccessible<QListWidget>(window, QStringLiteral("Недавние чаты"));
}

bool chatsShown()
{
    auto *window = workspace();
    auto *list = window ? chatList(window) : nullptr;
    for (int row = 0; list && row < list->count(); ++row) {
        if (list->item(row)->flags() & Qt::ItemIsSelectable)
            return true;
    }
    return false;
}

// Opens the next chat of the list each time, so each opening reads a history from the portal.
void openFirstChat()
{
    static int skip = 0;
    auto *list = chatList(workspace());
    int seen = 0;
    for (int row = 0; row < list->count(); ++row) {
        auto *item = list->item(row);
        if (!(item->flags() & Qt::ItemIsSelectable) || seen++ < skip)
            continue;
        ++skip;
        list->scrollToItem(item);
        QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualItemRect(item).center());
        return;
    }
    QStringList rows;
    for (int row = 0; row < list->count(); ++row)
        rows.append(list->item(row)->text() + QLatin1Char('/') + QString::number(int(list->item(row)->flags())));
    g_failures.append(QStringLiteral("no chat to open (skip %1): ").arg(skip) + rows.join(QStringLiteral("; ")));
}

QString statusText()
{
    auto *window = workspace();
    auto *label = window ? bx::test::findAccessible<QLabel>(window, QStringLiteral("Состояние")) : nullptr;
    return label && label->isVisible() ? label->text() : QString();
}

QAbstractButton *renewButton()
{
    auto *window = workspace();
    auto *button = window ? bx::test::findAccessible<QAbstractButton>(window, QStringLiteral("Восстановить подключение к порталу"))
                          : nullptr;
    return button && button->isVisible() ? button : nullptr;
}

void rejectSessionOnNextChat(World &world, bool reject)
{
    world.fixture->chatResponseOverride = reject
        ? QByteArray(R"({"status":"error","data":null,"errors":[{"code":"invalid_csrf"}]})") : QByteArray();
    world.fixture->denyCanonicalSession = reject;
}

struct Scenario {
    QStringList args;
    int exitCode = 0;
    std::function<void(World &)> prepare;
    std::function<void(World &)> verify;
};

QHash<QString, Scenario> scenarios()
{
    QHash<QString, Scenario> all;

    for (const QString &action : {QStringLiteral("abort"), QStringLiteral("enter"),
                                  QStringLiteral("escape"), QStringLiteral("ignore")}) {
        all.insert(QStringLiteral("duplicate-") + action, {{}, 0, [action](World &world) {
            holdInstanceLock(world);
            world.driver->then(QStringLiteral("duplicate warning before sign-in"),
                               [] { return visibleTop<QMessageBox>() || visibleTop<ConnectionDialog>(); },
                               [action, driver = world.driver] {
                auto *box = visibleTop<QMessageBox>();
                expect(box && !visibleTop<ConnectionDialog>(), QStringLiteral("warning comes before sign-in"));
                if (!box) {
                    visibleTop<ConnectionDialog>()->reject();
                    return;
                }
                const QStringList messages{box->windowTitle(), box->text(), box->informativeText()};
                expect(messages.contains(QStringLiteral("Битрикс24 уже запущен")), QStringLiteral("warning title"));
                expect(messages.contains(QStringLiteral("Вторая копия может показывать уведомления и счётчики дважды.")),
                       QStringLiteral("warning explains duplicate notifications and counters"));
                QAbstractButton *abort = nullptr;
                QAbstractButton *ignore = nullptr;
                for (auto *button : box->buttons()) {
                    if (button->text() == QStringLiteral("Прервать"))
                        abort = button;
                    if (button->text() == QStringLiteral("Игнорировать"))
                        ignore = button;
                }
                expect(abort && ignore, QStringLiteral("both choices available"));
                expect(abort && box->defaultButton() == abort, QStringLiteral("abort is the default"));
                if (action != QStringLiteral("ignore")) {
                    driver->whenIdle = [] {
                        if (auto *dialog = visibleTop<ConnectionDialog>()) {
                            expect(false, QStringLiteral("sign-in appeared on abort"));
                            dialog->reject();
                        } else if (auto *box = visibleTop<QMessageBox>()) {
                            expect(false, QStringLiteral("abort did not close the warning"));
                            box->reject();
                        }
                    };
                }
                if (!abort || !ignore)
                    box->reject();
                else if (action == QStringLiteral("enter"))
                    QTest::keyClick(box, Qt::Key_Return);
                else if (action == QStringLiteral("escape"))
                    QTest::keyClick(box, Qt::Key_Escape);
                else
                    QTest::mouseClick(action == QStringLiteral("ignore") ? ignore : abort, Qt::LeftButton);
            });
            if (action == QStringLiteral("ignore")) {
                world.driver->then(QStringLiteral("sign-in after ignoring the warning"),
                                   [] { return visibleTop<ConnectionDialog>(); },
                                   [] { visibleTop<ConnectionDialog>()->reject(); });
            }
        }, {}});
    }

    all.insert(QStringLiteral("instance-lock-error"), {{}, 0, [](World &world) {
        expect(QDir().mkdir(instanceLockPath()), QStringLiteral("directory obstructs the lock file"));
        world.driver->then(QStringLiteral("sign-in despite a lock file error"),
                           [] { return visibleTop<ConnectionDialog>() || visibleTop<QMessageBox>(); }, [] {
            if (auto *dialog = visibleTop<ConnectionDialog>())
                dialog->reject();
            else {
                expect(false, QStringLiteral("lock file error showed a warning"));
                visibleTop<QMessageBox>()->reject();
            }
        });
    }, {}});

    // Contradicting options are refused before any window.
    all.insert(QStringLiteral("options"), {{QStringLiteral("--probe")}, 1, {}, {}});
    all.insert(QStringLiteral("options-demo-portal"),
               {{QStringLiteral("--demo"), QStringLiteral("--portal"), QStringLiteral("https://portal.example")}, 1, {}, {}});

    // A session on stdin must be an HTTPS (or allowed loopback) origin with a cookie and a token.
    all.insert(QStringLiteral("stdin-invalid"),
               {{QStringLiteral("--session-stdin")}, 1,
                [](World &world) {
                    feedStdin(world, sessionLine(world.fixture->session().origin, "A=1", "token"));
                },
                {}});

    // The read probe reads chats, a board, a task and notifications without a window and reports them.
    all.insert(QStringLiteral("probe"),
               {{QStringLiteral("--session-stdin"), QStringLiteral("--allow-loopback"), QStringLiteral("--probe")}, 0,
                [](World &world) {
                    holdInstanceLock(world);
                    const auto session = world.fixture->session();
                    feedStdin(world, sessionLine(session.origin, session.cookie, session.csrf));
                },
                [](World &world) {
                    expect(!world.fixture->requestsFor(QStringLiteral("im.v2.Recent.list")).isEmpty()
                               || !world.fixture->requestsFor(QStringLiteral("im.v2.Recent.load")).isEmpty(),
                           QStringLiteral("probe reads the chats"));
                }});

    // A read-only workspace from stdin: the window opens, closing it ends the application.
    all.insert(QStringLiteral("readonly"),
               {{QStringLiteral("--session-stdin"), QStringLiteral("--allow-loopback")}, 0,
                [](World &world) {
                    holdInstanceLock(world);
                    world.fixture->richRecentFixture = true;
                    const auto session = world.fixture->session();
                    feedStdin(world, sessionLine(session.origin, session.cookie, session.csrf));
                    world.driver->then(QStringLiteral("workspace with chats"), chatsShown, [] {
                        auto *window = workspace();
                        expect(!window->findChild<QPushButton *>(QStringLiteral("logoutButton"))->isVisible(),
                               QStringLiteral("read-only workspace offers no logout"));
                        window->showMinimized();
                        QApplication::processEvents();
                        window->close();
                    });
                },
                {}});

    // The demo opens without a network; closing the window ends it.
    all.insert(QStringLiteral("demo"),
               {{QStringLiteral("--demo"), QStringLiteral("--minimized")}, 0,
                [](World &world) {
                    holdInstanceLock(world);
                    world.driver->then(QStringLiteral("demo window"), [] { return workspace() != nullptr; },
                                       [] { workspace()->close(); });
                },
                {}});

    // The sign-in window: without Chrome the user gets the reason, a new address cancels the attempt,
    // closing the window ends the application without a workspace.
    all.insert(QStringLiteral("signin-without-chrome"),
               {{QStringLiteral("--portal"), QStringLiteral("portal.example")}, 0,
                [](World &world) {
                    qputenv("PATH", QFile::encodeName(world.home.filePath(QStringLiteral("empty"))));
                    auto *driver = world.driver;
                    driver->then(QStringLiteral("sign-in window"), [] { return visibleTop<ConnectionDialog>(); },
                                 [] { submitAddress(visibleTop<ConnectionDialog>(), QString()); });
                    driver->then(QStringLiteral("no Chrome"),
                                 [] {
                                     auto *dialog = visibleTop<ConnectionDialog>();
                                     return dialog && dialogFeedback(dialog).contains(QStringLiteral("Установите Google Chrome"));
                                 },
                                 [] { submitAddress(visibleTop<ConnectionDialog>(), QStringLiteral("other.example")); });
                    driver->then(QStringLiteral("no Chrome for the other portal"),
                                 [] {
                                     auto *dialog = visibleTop<ConnectionDialog>();
                                     return dialog && dialog->portal() == QUrl(QStringLiteral("https://other.example"))
                                         && dialogFeedback(dialog).contains(QStringLiteral("Установите Google Chrome"));
                                 },
                                 [] { visibleTop<ConnectionDialog>()->reject(); });
                },
                [](World &) {
                    QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
                    expect(!settings.contains(QLatin1String(signin::lastPortalPreferenceKey)),
                           QStringLiteral("no portal is remembered without a sign-in"));
                }});

    // A logout blocked the restore of the remembered portal: the sign-in window asks for the browser.
    all.insert(QStringLiteral("signin-blocked"),
               {{}, 0,
                [](World &world) {
                    {
                        QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
                        settings.setValue(QLatin1String(signin::lastPortalPreferenceKey), world.https());
                        expect(signin::blockSessionRestore(settings, QUrl(world.https())), QStringLiteral("block restore"));
                        settings.setValue(QLatin1String(signin::lastPortalPreferenceKey), world.https());
                    }
                    world.driver->then(QStringLiteral("blocked restore asks for the browser"),
                                       [] {
                                           auto *dialog = visibleTop<ConnectionDialog>();
                                           return dialog && dialogFeedback(dialog).contains(QStringLiteral("войдите через браузер"));
                                       },
                                       [] { visibleTop<ConnectionDialog>()->reject(); });
                },
                [](World &world) {
                    expect(world.fixture->requests.isEmpty(), QStringLiteral("nothing reaches the portal"));
                }});

    // The account leaves the portal before the portal answers: the cache of the account of the
    // last run goes away with the account.
    all.insert(QStringLiteral("logout-before-answer"),
               {{QStringLiteral("--allow-loopback")}, 0,
                [](World &world) {
                    // The portal does not answer: the client does not learn the user of the account.
                    world.fixture->holdNextIdentityResponse = true;
                    world.fixture->holdNextOnlineResponse = true;
                    world.fixture->hold(QStringLiteral("im.v2.Recent.load"));
                    const auto userId = QString::number(world.fixture->currentUserId);
                    {
                        QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
                        // The portal of the last run is remembered.
                        settings.setValue(QLatin1String(signin::lastPortalPreferenceKey), world.https());
                        // The id of the account of the last run is remembered with the session.
                        signin::saveAccountId(settings, QUrl(world.https()), userId);
                    }
                    // The cache of the account of the last run is on the disk.
                    bx::ui::PreviewDiskCache cache;
                    cache.setAccountScope(bx::CloudBackend::accountScope(QUrl(world.https()), userId));
                    expect(cache.write(QStringLiteral("public-meta:key"), QByteArrayLiteral("metadata")),
                           QStringLiteral("the cache of the account is written"));
                    auto *driver = world.driver;
                    driver->then(QStringLiteral("sign-in window for the remembered portal"),
                                 [&world] {
                                     auto *dialog = visibleTop<ConnectionDialog>();
                                     return dialog && dialog->portal() == QUrl(world.https());
                                 },
                                 [] { submitAddress(visibleTop<ConnectionDialog>(), QString()); });
                    driver->then(QStringLiteral("workspace before the answer of the portal"),
                                 [] { return workspace() != nullptr; },
                                 [] {
                                     auto *logout = workspace()->findChild<QPushButton *>(QStringLiteral("logoutButton"));
                                     expect(logout && logout->isVisible(), QStringLiteral("logout offered"));
                                     logout->click();
                                 });
                    // After the logout the sign-in window asks for the browser again.
                    driver->then(QStringLiteral("sign-in after logout"),
                                 [] { return visibleTop<ConnectionDialog>() != nullptr; },
                                 [] { visibleTop<ConnectionDialog>()->reject(); });
                },
                [](World &world) {
                    // The cache of the previews of the account goes away with the account.
                    expect(!QFileInfo::exists(previewCachePath(world)),
                           QStringLiteral("the cache of the account is gone"));
                    QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
                    expect(signin::savedAccountId(settings, QUrl(world.https())).isEmpty(),
                           QStringLiteral("the id of the account goes away with the session"));
                }});

    // The whole cloud path: the remembered portal, a browser sign-in, the workspace, an expired session
    // renewed in the background, then renewed by hand, then logout.
    all.insert(QStringLiteral("browser-workspace"),
               {{QStringLiteral("--allow-loopback")}, 0,
                [](World &world) {
                    qputenv("FAKE_CHROME_MODE", "late-csrf");
                    world.fixture->richRecentFixture = true;
                    {
                        QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
                        settings.setValue(QLatin1String(signin::lastPortalPreferenceKey), world.https());
                    }
                    auto *driver = world.driver;
                    const QString log = world.chromeLog;
                    driver->then(QStringLiteral("sign-in window for the remembered portal"),
                                 [&world] {
                                     auto *dialog = visibleTop<ConnectionDialog>();
                                     return dialog && dialog->portal() == QUrl(world.https());
                                 },
                                 [] { submitAddress(visibleTop<ConnectionDialog>(), QString()); });
                    driver->then(QStringLiteral("workspace after the browser"), chatsShown, [&world] {
                        expect(!world.fixture->requestsFor(QStringLiteral("im.v2.Recent.load")).isEmpty(),
                               QStringLiteral("the portal was checked"));
                        rejectSessionOnNextChat(world, true);
                        openFirstChat();
                    });
                    // The portal rejects the session: a background Chrome renews it once the portal accepts again.
                    driver->then(QStringLiteral("background sign-in starts"),
                                 [log] { return chromeMethods(log).count(QStringLiteral("Target.getTargets")) >= 2; },
                                 [&world] { rejectSessionOnNextChat(world, false); });
                    driver->then(QStringLiteral("renewed in the background"),
                                 [] { return renewals() == 1 && !renewButton(); },
                                 [&world] {
                                     qputenv("FAKE_CHROME_MODE", "exit");
                                     rejectSessionOnNextChat(world, true);
                                     openFirstChat();
                                 });
                    // The background Chrome fails this time: the user renews by hand.
                    driver->then(QStringLiteral("manual renewal offered"), [] { return renewButton() != nullptr; },
                                 [&world] {
                                     rejectSessionOnNextChat(world, false);
                                     qputenv("FAKE_CHROME_MODE", "late-csrf");
                                     QTimer::singleShot(0, renewButton(), [] { renewButton()->click(); });
                                 });
                    driver->then(QStringLiteral("renewed by hand"),
                                 [] { return !visibleTop<ConnectionDialog>() && !renewButton() && renewals() == 2; },
                                 [&world] {
                                     auto *logout = workspace()->findChild<QPushButton *>(QStringLiteral("logoutButton"));
                                     expect(logout && logout->isVisible(), QStringLiteral("logout offered"));
                                     // The cache of the previews of the account is there before the logout.
                                     const auto scope = bx::CloudBackend::accountScope(
                                         QUrl(world.https()), QString::number(world.fixture->currentUserId));
                                     bx::ui::PreviewDiskCache cache;
                                     cache.setAccountScope(scope);
                                     expect(cache.write(QStringLiteral("public-meta:key"),
                                                        QByteArrayLiteral("metadata")),
                                            QStringLiteral("the cache of the account is written"));
                                     expect(QFileInfo::exists(cache.accountPath()),
                                            QStringLiteral("the cache of the account is there"));
                                     logout->click();
                                 });
                    // After logout the keyring entry cannot be removed (no keyring): the sign-in window says so.
                    driver->then(QStringLiteral("sign-in after logout"),
                                 [] {
                                     auto *dialog = visibleTop<ConnectionDialog>();
                                     return dialog && dialogFeedback(dialog).contains(QStringLiteral("Не удалось удалить сохранённую сессию"));
                                 },
                                 [] { visibleTop<ConnectionDialog>()->reject(); });
                },
                [](World &world) {
                    QSettings settings(QStringLiteral("bitrix24-client"), QStringLiteral("bitrix24-client"));
                    expect(signin::isSessionRestoreBlocked(settings, QUrl(world.https())),
                           QStringLiteral("logout blocks the restore again"));
                    expect(world.fixture->requestsFor(QStringLiteral("main.bitrix.main.controller.loadext.resolveextensions")).size() >= 2,
                           QStringLiteral("each renewal checked the account"));
                    // The cache of the previews of the account goes away with the account.
                    expect(!QFileInfo::exists(previewCachePath(world)),
                           QStringLiteral("the cache of the account is gone"));
                }});
    return all;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: tst_app_main <scenario>\n");
        return 2;
    }
    const QString name = QString::fromLocal8Bit(argv[1]);
    const auto all = scenarios();
    if (!all.contains(name)) {
        std::fprintf(stderr, "unknown scenario %s\n", argv[1]);
        return 2;
    }
    // Started outside CTest, the scenario would take the owner's own instance lock
    // (~/.config/bitrix24-client/client-instance.lock) and the owner's settings.
    test_isolation::requireIsolatedHome("tst_app_main");
    const auto scenario = all.value(name);

    World world;
    g_world = &world;
    const auto home = QFile::encodeName(world.home.path());
    qputenv("XDG_CONFIG_HOME", home + "/config");
    qputenv("XDG_DATA_HOME", home + "/data");
    qputenv("XDG_CACHE_HOME", home + "/cache");
    qputenv("XDG_RUNTIME_DIR", home);
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/bx-test-bus");
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QDir(world.home.path()).mkpath(QStringLiteral("bin"));
    QDir(world.home.path()).mkpath(QStringLiteral("empty"));
    QFile::link(QStringLiteral(FAKE_CHROME_PATH), world.home.filePath(QStringLiteral("bin/google-chrome-stable")));
    qputenv("PATH", home + "/bin");
    world.chromeLog = world.home.filePath(QStringLiteral("chrome.log"));
    qputenv("FAKE_CHROME_LOG", QFile::encodeName(world.chromeLog));

    g_previousHandler = qInstallMessageHandler(countMessages);
    g_prepare = scenario.prepare;
    qAddPreRoutine(preRoutine);

    QList<QByteArray> arguments{QByteArray("bitrix24-client")};
    for (const auto &argument : scenario.args)
        arguments.append(argument.toLocal8Bit());
    std::vector<char *> raw;
    for (auto &argument : arguments)
        raw.push_back(argument.data());
    raw.push_back(nullptr);
    int count = int(arguments.size());

    const int code = bx_client_main(count, raw.data());
    expect(code == scenario.exitCode, QStringLiteral("exit code %1, expected %2").arg(code).arg(scenario.exitCode));
    if (world.driver && !world.driver->steps.isEmpty())
        expect(false, QStringLiteral("unfinished step: ") + world.driver->steps.first().name);
    if (scenario.verify)
        scenario.verify(world);
    delete world.driver;
    world.portal.reset();
    world.fixture.reset();

    for (const auto &failure : std::as_const(g_failures))
        std::fprintf(stderr, "FAIL %s: %s\n", argv[1], failure.toLocal8Bit().constData());
    std::fprintf(stderr, "%s %s\n", g_failures.isEmpty() ? "PASS" : "FAIL", argv[1]);
    return g_failures.isEmpty() ? 0 : 1;
}
