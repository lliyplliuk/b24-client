#include "cloud_fixture.h"

#include "cloud/calendar/cloud_calendar.h"

#include <QJsonDocument>
#include <QSignalSpy>
#include <QTest>

using namespace bx;
using namespace cloud_test;

// The pull channel's wire: the forms a pull server sends events in (a plain array, {messages: […]}, one
// object, nginx-framed batches), duplicates by mid, the resume point (mid, or tag and time) on reconnect,
// the commands that make the client reconnect at once, and the socket addresses it refuses. Events are
// calendar edits, observed as CloudCalendar::eventsChanged. Nothing leaves the machine: a socket address
// the client would accept elsewhere is never offered.

namespace {

QJsonObject calendarEvent(const QString &mid, const QString &tag = {}, const QString &time = {})
{
    QJsonObject event{{QStringLiteral("text"),
                       QJsonObject{{QStringLiteral("module_id"), QStringLiteral("calendar")},
                                   {QStringLiteral("command"), QStringLiteral("edit_event")},
                                   {QStringLiteral("params"), QJsonObject{{QStringLiteral("fields"), QJsonObject{}}}}}}};
    if (!mid.isEmpty())
        event.insert(QStringLiteral("mid"), mid);
    if (!tag.isEmpty()) {
        event.insert(QStringLiteral("tag"), tag);
        event.insert(QStringLiteral("time"), time);
    }
    return event;
}

QString json(const QJsonValue &value)
{
    return QString::fromUtf8(value.isArray() ? QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact)
                                             : QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
}

QJsonObject commandEvent(const QString &mid, const QString &command)
{
    return {{QStringLiteral("mid"), mid},
            {QStringLiteral("text"), QJsonObject{{QStringLiteral("module_id"), QStringLiteral("pull")},
                                                 {QStringLiteral("command"), command},
                                                 {QStringLiteral("params"), QJsonObject{}}}}};
}

bool startBackend(CloudBackend &backend)
{
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    backend.start();
    while (connected.isEmpty() || !connected.last().first().toBool()) {
        if (!connected.wait())
            return false;
    }
    return true;
}

QByteArray config(CloudFixture &fixture, const QByteArray &extra, const QByteArray &socket = {})
{
    const auto url = socket.isEmpty() ? "ws://127.0.0.1:" + QByteArray::number(fixture.pullPort()) + "/subws/" : socket;
    return "{\"result\":{\"server\":{\"websocket_secure\":\"" + url + "\",\"hostname\":\"pull-1\"}," + extra + "}}";
}

} // namespace

class TestCloudPullFrames : public CloudTestCase {
    Q_OBJECT

private slots:
    void deliversEveryFrameFormOnce();
    void resumesFromTheLastMidOrTagAndTime();
    void reconnectsAtOnceOnServerCommands();
    void signedConfigAndRefusedSockets();
};

void TestCloudPullFrames::deliversEveryFrameFormOnce()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    auto *calendar = qobject_cast<CloudCalendar *>(backend.domains().get<CalendarApi>());
    QSignalSpy changed(calendar, &CalendarApi::eventsChanged);

    fixture.pushRaw(json(QJsonArray{calendarEvent(QStringLiteral("m1")), calendarEvent(QStringLiteral("m2"))}));
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(changed.size(), 2);

    fixture.pushRaw(json(QJsonObject{{QStringLiteral("messages"), QJsonArray{calendarEvent(QStringLiteral("m3"))}}}));
    fixture.pushRaw(json(calendarEvent(QStringLiteral("m4"))));
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(changed.size(), 4);

    // nginx frames: two batches in one frame, the second one cut off; an event seen before is skipped.
    fixture.pushRaw(QStringLiteral("#!NGINXNMS!#") + json(QJsonArray{calendarEvent(QStringLiteral("m5"))})
                    + QStringLiteral("#!NGINXNME!##!NGINXNMS!#") + json(QJsonArray{calendarEvent(QStringLiteral("m4"))})
                    + QStringLiteral("#!NGINXNME!##!NGINXNMS!#{\"broken"));
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(changed.size(), 5);

    // Not JSON at all: ignored.
    fixture.pushRaw(QStringLiteral("garbage"));
    QVERIFY(fixture.waitForPullDelivery());
    QCOMPARE(changed.size(), 5);
}

void TestCloudPullFrames::resumesFromTheLastMidOrTagAndTime()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));

    // Without a mid the tag and time are the resume point.
    fixture.pushRaw(json(QJsonArray{calendarEvent(QString(), QStringLiteral("tag-7"), QStringLiteral("1796040000"))}));
    QVERIFY(fixture.waitForPullDelivery());
    const int before = fixture.socketRequests.size();
    fixture.pushRaw(json(QJsonArray{commandEvent(QString(), QStringLiteral("server_restart"))}));
    QTRY_VERIFY_WITH_TIMEOUT(fixture.socketRequests.size() > before, 10000);
    const QUrlQuery resumed(fixture.socketRequests.last().url());
    QCOMPARE(resumed.queryItemValue(QStringLiteral("tag")), QStringLiteral("tag-7"));
    QCOMPARE(resumed.queryItemValue(QStringLiteral("time")), QStringLiteral("1796040000"));
    QVERIFY(!resumed.hasQueryItem(QStringLiteral("mid")));
}

void TestCloudPullFrames::reconnectsAtOnceOnServerCommands()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    for (const auto &command : {QStringLiteral("channel_expire"), QStringLiteral("config_expire")}) {
        const int before = fixture.socketRequests.size();
        fixture.pushRaw(json(QJsonArray{commandEvent(command + QStringLiteral("-mid"), command)}));
        QTRY_VERIFY_WITH_TIMEOUT(fixture.socketRequests.size() > before, 10000);
        QCOMPARE(QUrlQuery(fixture.socketRequests.last().url()).queryItemValue(QStringLiteral("mid")),
                 command + QStringLiteral("-mid"));
        QTRY_VERIFY(fixture.pullConnections() > 0);
    }
}

void TestCloudPullFrames::signedConfigAndRefusedSockets()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    const auto soon = QByteArray::number(QDateTime::currentSecsSinceEpoch() + 3600);
    fixture.route(pushPath, config(fixture, "\"jwt\":\"signed-token\",\"clientId\":\"client-1\",\"exp\":" + soon
                                                + ",\"channels\":{\"private\":{\"end\":" + soon + "}}"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    const QUrlQuery signedQuery(fixture.socketRequests.last().url());
    QCOMPARE(signedQuery.queryItemValue(QStringLiteral("token")), QStringLiteral("signed-token"));
    QCOMPARE(signedQuery.queryItemValue(QStringLiteral("clientId")), QStringLiteral("client-1"));
    QCOMPARE(signedQuery.queryItemValue(QStringLiteral("hostname")), QStringLiteral("pull-1"));
    QVERIFY(!signedQuery.hasQueryItem(QStringLiteral("CHANNEL_ID")));
    backend.stop();

    // Addresses the client refuses: another host over plain ws, wss on another port, credentials in the
    // address, and a config without any channel.
    for (const auto &[socket, extra] :
         {std::pair{QByteArray("ws://elsewhere.invalid/subws/"), QByteArray("\"jwt\":\"t\"")},
          std::pair{QByteArray("wss://elsewhere.invalid:8443/subws/"), QByteArray("\"jwt\":\"t\"")},
          std::pair{QByteArray("wss://user@elsewhere.invalid/subws/"), QByteArray("\"jwt\":\"t\"")},
          std::pair{QByteArray(), QByteArray("\"channels\":{}")}}) {
        CloudFixture refusing;
        QVERIFY(refusing.start());
        refusing.route(pushPath, config(refusing, extra, socket));
        CloudBackend refused(refusing.session(), true);
        QSignalSpy failed(&refused, &Backend::failed);
        refused.start();
        QTRY_VERIFY(std::any_of(failed.cbegin(), failed.cend(), [](const QList<QVariant> &args) {
            return args.at(1).toString() == QStringLiteral("Портал не предоставил допустимый защищённый канал уведомлений");
        }));
        QCOMPARE(refusing.socketRequests.size(), 0);
        refused.stop();
    }
}

QTEST_MAIN(TestCloudPullFrames)
#include "tst_cloud_pull_frames.moc"
