#include "cloud_fixture.h"
#include "tls_portal.h"

#include "chromesignin/chrome_signin.h"

#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace bx;

// Sign-in through Chrome end to end: ChromeSignin starts a fake Chrome (tests/fake_chrome.cpp, found on
// PATH as google-chrome-stable) that answers the DevTools protocol, takes the portal's token and cookies
// from it and checks them against a local HTTPS portal (TlsPortal in front of CloudFixture). The user sees
// either a ready session or one readable reason; the browser is always closed afterwards.

namespace {

QStringList loggedMethods(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

} // namespace

class TestChromeCdp : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void signsInAndClosesTheBrowser();
    void backgroundRestoreSignsInWithoutAWindow();
    void waitsUntilThePageHasAToken();
    void browserRefusalsBecomeOneReadableReason_data();
    void browserRefusalsBecomeOneReadableReason();
    void rejectedSessionKeepsWaitingUntilCancelled();
    void backgroundRestoreGivesUpAtItsDeadline();
    void startingAgainRestartsTheBrowser();
    void oneProfileServesOneSignInAtATime();
    void refusesWithoutChromeOrAnHttpsPortal();

private:
    QTemporaryDir m_home;
    QString m_log;
    cloud_test::CloudFixture m_fixture;
    tls_test::TlsPortal m_portal;
};

void TestChromeCdp::initTestCase()
{
    QVERIFY(m_home.isValid());
    // Settings of the fixture's backend never reach the developer's own file.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_home.filePath(QStringLiteral("config")));
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_home.filePath(QStringLiteral("config")));
    const QString bin = m_home.filePath(QStringLiteral("bin"));
    QVERIFY(QDir().mkpath(bin));
    QVERIFY(QFile::link(QStringLiteral(FAKE_CHROME_PATH), bin + QStringLiteral("/google-chrome-stable")));
    qputenv("PATH", QFile::encodeName(bin));
    qputenv("XDG_DATA_HOME", QFile::encodeName(m_home.filePath(QStringLiteral("data"))));
    m_log = m_home.filePath(QStringLiteral("chrome.log"));
    qputenv("FAKE_CHROME_LOG", QFile::encodeName(m_log));
    tls_test::trustTestCertificate();
    QVERIFY(m_fixture.start());
    QVERIFY(m_portal.start(m_fixture.session().origin.port()));
}

void TestChromeCdp::init()
{
    QFile::remove(m_log);
    qputenv("FAKE_CHROME_MODE", "signin");
    m_fixture.denyCanonicalSession = false;
}

void TestChromeCdp::signsInAndClosesTheBrowser()
{
    ChromeSignin signin;
    QSignalSpy ready(&signin, &ChromeSignin::sessionReady);
    QSignalSpy failed(&signin, &ChromeSignin::failed);
    QVERIFY(signin.start(m_portal.origin()));
    QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 15000);
    const auto session = ready.first().first().value<Session>();
    QCOMPARE(session.origin, m_portal.origin());
    QCOMPARE(session.csrf, QByteArray("0123456789abcdef0123456789abcdef"));
    QVERIFY(session.cookie.contains("BITRIX_SM_UIDH=synthetic"));
    QVERIFY(session.cookie.contains("PHPSESSID=fake-session"));
    QVERIFY(failed.isEmpty());
    QTRY_VERIFY(loggedMethods(m_log).contains(QStringLiteral("Browser.close")));
    const auto methods = loggedMethods(m_log);
    QCOMPARE(methods.mid(0, 5), (QStringList{QStringLiteral("Target.getTargets"), QStringLiteral("Target.attachToTarget"),
                                             QStringLiteral("Page.navigate"), QStringLiteral("Runtime.evaluate"),
                                             QStringLiteral("Network.getCookies")}));
    // The portal saw the check with the page's token.
    const auto probes = m_fixture.requestsFor(QStringLiteral("im.v2.Recent.load"));
    QVERIFY(!probes.isEmpty());
    QCOMPARE(probes.last().headers.value("x-bitrix-csrf-token"), QByteArray("0123456789abcdef0123456789abcdef"));
}

void TestChromeCdp::backgroundRestoreSignsInWithoutAWindow()
{
    ChromeSignin signin;
    QSignalSpy ready(&signin, &ChromeSignin::sessionReady);
    QVERIFY(signin.restoreInBackground(m_portal.origin()));
    QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 15000);
}

void TestChromeCdp::waitsUntilThePageHasAToken()
{
    qputenv("FAKE_CHROME_MODE", "late-csrf");
    ChromeSignin signin;
    QSignalSpy ready(&signin, &ChromeSignin::sessionReady);
    QVERIFY(signin.start(m_portal.origin()));
    QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 15000);
    QCOMPARE(loggedMethods(m_log).count(QStringLiteral("Runtime.evaluate")), 3);
}

void TestChromeCdp::browserRefusalsBecomeOneReadableReason_data()
{
    QTest::addColumn<QByteArray>("mode");
    QTest::addColumn<QString>("reason");
    QTest::newRow("exits") << QByteArray("exit")
                           << QStringLiteral("Chrome не открыл окно входа. Если оно уже открыто, закройте его и повторите.");
    QTest::newRow("attach") << QByteArray("attach-error") << QStringLiteral("Chrome не смог открыть портал.");
    QTest::newRow("no session") << QByteArray("no-session") << QStringLiteral("Chrome не смог открыть портал.");
    QTest::newRow("navigate") << QByteArray("navigate-error") << QStringLiteral("Chrome не смог открыть портал.");
    QTest::newRow("load") << QByteArray("navigate-failed") << QStringLiteral("Chrome не смог загрузить портал.");
    QTest::newRow("tab closed") << QByteArray("tab-closed")
                                << QStringLiteral("Вкладка портала была закрыта до завершения входа.");
    QTest::newRow("oversized") << QByteArray("oversized") << QStringLiteral("Chrome вернул слишком большой ответ.");
    QTest::newRow("pipe closed") << QByteArray("eof")
                                 << QStringLiteral("Chrome закрыл канал входа. Если окно уже открыто, закройте его и повторите.");
}

void TestChromeCdp::browserRefusalsBecomeOneReadableReason()
{
    QFETCH(QByteArray, mode);
    QFETCH(QString, reason);
    qputenv("FAKE_CHROME_MODE", mode);
    ChromeSignin signin;
    QSignalSpy ready(&signin, &ChromeSignin::sessionReady);
    QSignalSpy failed(&signin, &ChromeSignin::failed);
    QVERIFY(signin.start(m_portal.origin()));
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 15000);
    QCOMPARE(failed.first().first().toString(), reason);
    if (mode == "eof")
        QCOMPARE(loggedMethods(m_log), (QStringList{QStringLiteral("Target.getTargets"), QStringLiteral("Browser.close")}));
    QTest::qWait(100);
    QCOMPARE(failed.size(), 1);
    QVERIFY(ready.isEmpty());
}

void TestChromeCdp::rejectedSessionKeepsWaitingUntilCancelled()
{
    m_fixture.denyCanonicalSession = true;
    ChromeSignin signin;
    QSignalSpy ready(&signin, &ChromeSignin::sessionReady);
    QSignalSpy failed(&signin, &ChromeSignin::failed);
    const auto before = m_fixture.requestsFor(QStringLiteral("im.v2.Recent.load")).size();
    QVERIFY(signin.start(m_portal.origin()));
    // The portal refuses the session: the window stays open for the user to finish signing in.
    QTRY_VERIFY_WITH_TIMEOUT(loggedMethods(m_log).count(QStringLiteral("Network.getCookies")) >= 2, 15000);
    QVERIFY(m_fixture.requestsFor(QStringLiteral("im.v2.Recent.load")).size() > before);
    signin.cancel();
    QTRY_VERIFY(loggedMethods(m_log).contains(QStringLiteral("Browser.close")));
    QTest::qWait(200);
    QVERIFY(ready.isEmpty());
    QVERIFY(failed.isEmpty()); // cancelling is the user's choice, not an error
}

void TestChromeCdp::backgroundRestoreGivesUpAtItsDeadline()
{
    m_fixture.denyCanonicalSession = true;
    ChromeSignin signin;
    QSignalSpy failed(&signin, &ChromeSignin::failed);
    QVERIFY(signin.restoreInBackground(m_portal.origin()));
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, ChromeSignin::backgroundDeadlineMs + 5000);
    QCOMPARE(failed.first().first().toString(), QStringLiteral("Время фонового восстановления входа истекло."));
}

void TestChromeCdp::startingAgainRestartsTheBrowser()
{
    m_fixture.denyCanonicalSession = true;
    ChromeSignin signin;
    QSignalSpy ready(&signin, &ChromeSignin::sessionReady);
    QSignalSpy failed(&signin, &ChromeSignin::failed);
    QVERIFY(signin.start(m_portal.origin()));
    QTRY_VERIFY_WITH_TIMEOUT(loggedMethods(m_log).contains(QStringLiteral("Network.getCookies")), 15000);
    m_fixture.denyCanonicalSession = false;
    QVERIFY(signin.start(m_portal.origin()));
    QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 15000);
    QCOMPARE(loggedMethods(m_log).count(QStringLiteral("Target.getTargets")), 2);
    QVERIFY(failed.isEmpty());
}

void TestChromeCdp::oneProfileServesOneSignInAtATime()
{
    m_fixture.denyCanonicalSession = true;
    ChromeSignin first;
    ChromeSignin second;
    QSignalSpy refused(&second, &ChromeSignin::failed);
    QVERIFY(first.start(m_portal.origin()));
    QVERIFY(!second.start(m_portal.origin()));
    QCOMPARE(refused.size(), 1);
    QCOMPARE(refused.first().first().toString(), QStringLiteral("Профиль Chrome уже используется другим окном входа."));
    first.cancel();
}

void TestChromeCdp::refusesWithoutChromeOrAnHttpsPortal()
{
    ChromeSignin signin;
    QSignalSpy failed(&signin, &ChromeSignin::failed);
    QVERIFY(!signin.start(QUrl(QStringLiteral("http://portal.example"))));
    QCOMPARE(failed.last().first().toString(), QStringLiteral("Укажите HTTPS-адрес портала."));

    const auto path = qgetenv("PATH");
    qputenv("PATH", QFile::encodeName(m_home.filePath(QStringLiteral("data"))));
    QVERIFY(!signin.start(m_portal.origin()));
    qputenv("PATH", path);
    QCOMPARE(failed.last().first().toString(), QStringLiteral("Установите Google Chrome или Chromium для входа."));
}

QTEST_MAIN(TestChromeCdp)
#include "tst_chrome_cdp.moc"
