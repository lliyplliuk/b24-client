#include "signin/session_store.h"

#include <QElapsedTimer>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace bx;
using namespace bx::signin;

// SessionStore keeps the portal session in the desktop keyring (libsecret). These tests never reach a real
// keyring: the session bus address points to a missing socket, or to a silent local socket of the test, so
// every keyring call fails or hangs the way an unavailable keyring does. What the user then gets: no stored
// session, a refused save and a refused forget, each answered once, never a hang of the sign-in window.

namespace {

const QUrl kPortal(QStringLiteral("https://store-fixture.invalid"));

Session session()
{
    return {kPortal, QByteArray("PHPSESSID=synthetic"), QByteArray(32, 'a')};
}

} // namespace

class TestSessionStore final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void withoutAPortalAnswersAtOnce();
    void unreachableKeyringAnswersEveryOperation();
    void aNewOperationReplacesTheOneInFlight();
    void cancelledOperationIsNotAnswered();
    void restoreMarkersNeedReadableSettings();
    void theAccountIdIsKeptPerPortal();
    void keyringDeadlineCancelsASilentBus();
};

void TestSessionStore::initTestCase()
{
    // Never the developer's keyring: the separate silent-bus run sets its own address before any call.
    if (!qEnvironmentVariableIsSet("BX_TEST_SILENT_BUS"))
        qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/bx-test-bus");
}

void TestSessionStore::withoutAPortalAnswersAtOnce()
{
    if (qEnvironmentVariableIsSet("BX_TEST_SILENT_BUS"))
        QSKIP("Only the deadline runs on the silent bus.");
    SessionStore store;
    QSignalSpy loaded(&store, &SessionStore::loaded);
    QSignalSpy saved(&store, &SessionStore::saved);
    QSignalSpy forgotten(&store, &SessionStore::forgotten);

    store.load(QUrl());
    QTRY_COMPARE(loaded.size(), 1);
    QVERIFY(loaded.first().first().toByteArray().isEmpty());

    // A session that cannot be stored (unsafe cookie) is refused without the keyring.
    store.save({kPortal, QByteArray("bad\ncookie"), QByteArray(32, 'a')});
    QTRY_COMPARE(saved.size(), 1);
    QVERIFY(!saved.first().first().toBool());

    store.forget(QUrl(QStringLiteral("not a portal")));
    QTRY_COMPARE(forgotten.size(), 1);
    QVERIFY(!forgotten.first().first().toBool());
}

void TestSessionStore::unreachableKeyringAnswersEveryOperation()
{
    if (qEnvironmentVariableIsSet("BX_TEST_SILENT_BUS"))
        QSKIP("Only the deadline runs on the silent bus.");
    SessionStore store;
    QSignalSpy loaded(&store, &SessionStore::loaded);
    QSignalSpy saved(&store, &SessionStore::saved);
    QSignalSpy forgotten(&store, &SessionStore::forgotten);

    store.load(kPortal);
    QTRY_COMPARE(loaded.size(), 1);
    QVERIFY(loaded.first().first().toByteArray().isEmpty());

    store.save(session());
    QTRY_COMPARE(saved.size(), 1);
    QVERIFY(!saved.first().first().toBool());

    store.forget(kPortal);
    QTRY_COMPARE(forgotten.size(), 1);
    // With a keyring that cannot answer, the forget is refused. Where the platform keeps no
    // session at all, there is nothing to forget and the answer is a success.
    QCOMPARE(!forgotten.first().first().toBool(), keyringAvailable());

    QTest::qWait(50);
    QCOMPARE(loaded.size() + saved.size() + forgotten.size(), 3);
}

void TestSessionStore::aNewOperationReplacesTheOneInFlight()
{
    if (qEnvironmentVariableIsSet("BX_TEST_SILENT_BUS"))
        QSKIP("Only the deadline runs on the silent bus.");
    SessionStore store;
    QSignalSpy loaded(&store, &SessionStore::loaded);
    QSignalSpy saved(&store, &SessionStore::saved);

    store.load(kPortal);
    store.save(session());
    QTRY_COMPARE(saved.size(), 1);
    QTest::qWait(100);
    QVERIFY(loaded.isEmpty());
}

void TestSessionStore::cancelledOperationIsNotAnswered()
{
    if (qEnvironmentVariableIsSet("BX_TEST_SILENT_BUS"))
        QSKIP("Only the deadline runs on the silent bus.");
    QSignalSpy *loaded = nullptr;
    {
        SessionStore store;
        loaded = new QSignalSpy(&store, &SessionStore::loaded);
        store.load(kPortal);
        store.cancel();
        QTest::qWait(100);
        QVERIFY(loaded->isEmpty());
        // Destroyed with an operation in flight: nothing is answered afterwards either.
        store.load(kPortal);
    }
    QTest::qWait(100);
    delete loaded;
}

void TestSessionStore::restoreMarkersNeedReadableSettings()
{
    if (qEnvironmentVariableIsSet("BX_TEST_SILENT_BUS"))
        QSKIP("Only the deadline runs on the silent bus.");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings settings(directory.filePath(QStringLiteral("config.ini")), QSettings::IniFormat);
    // Without a portal nothing is blocked and nothing can be: restore stays refused.
    QVERIFY(!blockSessionRestore(settings, QUrl()));
    QVERIFY(isSessionRestoreBlocked(settings, QUrl()));
    clearSessionRestoreBlock(settings, QUrl());

    // Unreadable settings: restore is treated as blocked, the marker is not written.
    const auto broken = directory.filePath(QStringLiteral("broken.ini"));
    {
        QFile file(broken);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[connection\n\x01\x02 = \"\n");
    }
    QSettings unreadable(broken, QSettings::IniFormat);
    if (unreadable.status() == QSettings::NoError)
        QSKIP("This Qt reads the malformed file without an error.");
    QVERIFY(isSessionRestoreBlocked(unreadable, kPortal));
    QVERIFY(!blockSessionRestore(unreadable, kPortal));
}

void TestSessionStore::theAccountIdIsKeptPerPortal()
{
    if (qEnvironmentVariableIsSet("BX_TEST_SILENT_BUS"))
        QSKIP("Only the deadline runs on the silent bus.");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings settings(directory.filePath(QStringLiteral("config.ini")), QSettings::IniFormat);
    const QUrl other(QStringLiteral("https://other-fixture.invalid"));

    // Without a portal there is no account to remember.
    QVERIFY(savedAccountId(settings, QUrl()).isEmpty());
    saveAccountId(settings, QUrl(), QStringLiteral("11"));
    QVERIFY(savedAccountId(settings, QUrl()).isEmpty());

    // The id of the account of the portal is remembered and belongs to that portal only.
    saveAccountId(settings, kPortal, QStringLiteral("11"));
    QCOMPARE(savedAccountId(settings, kPortal), QStringLiteral("11"));
    QVERIFY(savedAccountId(settings, other).isEmpty());

    // Only a number is the id of an account.
    saveAccountId(settings, kPortal, QStringLiteral("not-a-number"));
    QVERIFY(savedAccountId(settings, kPortal).isEmpty());
    saveAccountId(settings, kPortal, QStringLiteral("0"));
    QVERIFY(savedAccountId(settings, kPortal).isEmpty());

    // The id goes away with the session of the portal.
    saveAccountId(settings, kPortal, QStringLiteral("11"));
    forgetAccountId(settings, kPortal);
    QVERIFY(savedAccountId(settings, kPortal).isEmpty());
}

void TestSessionStore::keyringDeadlineCancelsASilentBus()
{
    if (!qEnvironmentVariableIsSet("BX_TEST_SILENT_BUS"))
        QSKIP("Runs as its own ctest entry: the bus address must be set before the first keyring call.");
    // The deadline belongs to the keyring of the session bus. Where the platform keeps no
    // session in a keyring, the store answers at once and there is no deadline to wait for.
    if (!keyringAvailable())
        QSKIP("The platform has no system keyring: the store answers at once.");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QLocalServer bus;
    const auto path = directory.filePath(QStringLiteral("bus"));
    QVERIFY(bus.listen(path));
    QList<QLocalSocket *> clients;
    connect(&bus, &QLocalServer::newConnection, &bus, [&] {
        while (auto *client = bus.nextPendingConnection())
            clients.append(client); // accepted and never answered
    });
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=" + QFile::encodeName(path));

    SessionStore store;
    QSignalSpy loaded(&store, &SessionStore::loaded);
    QElapsedTimer clock;
    clock.start();
    store.load(kPortal);
    QVERIFY(loaded.wait(10000));
    // The answer came from the deadline of the store and not from the bus, which never
    // answers: the tolerance covers the coarse resolution of the timer and the thread.
    constexpr int toleranceMs = 500;
    QVERIFY(clock.elapsed() >= keyringDeadlineMs - toleranceMs);
    QVERIFY(loaded.first().first().toByteArray().isEmpty());

    // The cancelled call ends afterwards and is not answered a second time.
    bus.close();
    for (auto *client : clients)
        client->abort();
    QTest::qWait(500);
    QCOMPARE(loaded.size(), 1);
}

QTEST_MAIN(TestSessionStore)
#include "tst_session_store.moc"
