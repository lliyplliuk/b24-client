#include "core/portal_culture.h"

#include <QJsonDocument>
#include <QLocale>
#include <QTest>

using namespace bx;

namespace {

QJsonObject settings(const char *json)
{
    return QJsonDocument::fromJson(json).object();
}

} // namespace

class TestPortalCulture : public QObject {
    Q_OBJECT
private slots:
    void defaultsAreTheHardcodedValuesOfTheClient()
    {
        const PortalCulture culture;
        QCOMPARE(culture.dateFormat, QStringLiteral("dd.MM.yyyy"));
        QCOMPARE(culture.dateTimeFormat, QStringLiteral("dd.MM.yyyy HH:mm"));
        QCOMPARE(culture.firstDayOfWeek(), QLocale::system().firstDayOfWeek());
        QVERIFY(!culture.zone.isValid());
        QVERIFY(!culture.workdayStart.isValid());
        QCOMPARE(culture.date(QDate(2026, 11, 29)), QStringLiteral("29.11.2026"));
        QCOMPARE(culture.dateTime(QDateTime(QDate(2026, 11, 29), QTime(10, 5))), QStringLiteral("29.11.2026 10:05"));
        QCOMPARE(culture.parseDate(QStringLiteral("29.11.2026 10:00:00")), QDate(2026, 11, 29));
        QCOMPARE(culture.parseTime(QStringLiteral("29.11.2026 10:00:00")), QTime(10, 0));
        QCOMPARE(culture.parseTime(QStringLiteral("29.11.2026 10:30")), QTime(10, 30));
        QVERIFY(!culture.parseTime(QStringLiteral("29.11.2026")).isValid());
        QVERIFY(!culture.parseDate(QStringLiteral("not a date")).isValid());
        // An empty answer changes nothing.
        QCOMPARE(PortalCulture::fromSettings({}), PortalCulture());
    }

    void readsTheSettingsOfThePortal()
    {
        const auto culture = PortalCulture::fromSettings(settings(R"({
            "FORMAT_DATE":"MM/DD/YYYY","FORMAT_DATETIME":"MM/DD/YYYY HH:MI:SS","week_start":"SU",
            "timezone":"Europe/Moscow","work_time_start":"8","work_time_end":"17.30"})"));
        QCOMPARE(culture.dateFormat, QStringLiteral("MM/dd/yyyy"));
        QCOMPARE(culture.dateTimeFormat, QStringLiteral("MM/dd/yyyy HH:mm:ss"));
        QCOMPARE(culture.firstDayOfWeek(), Qt::Sunday);
        QCOMPARE(culture.zone, QTimeZone(QByteArrayLiteral("Europe/Moscow")));
        QCOMPARE(culture.workdayStart, QTime(8, 0));
        QCOMPARE(culture.workdayEnd, QTime(17, 30));
        QCOMPARE(culture.date(QDate(2026, 11, 29)), QStringLiteral("11/29/2026"));
        QCOMPARE(culture.parseDate(QStringLiteral("11/29/2026 10:00:00")), QDate(2026, 11, 29));
        QCOMPARE(culture.parseTime(QStringLiteral("11/29/2026 10:00:00")), QTime(10, 0));
    }

    void offsetIsUsedWhenThereIsNoZoneName()
    {
        const auto culture = PortalCulture::fromSettings(settings(R"({"utc_offset":10800})"));
        QCOMPARE(culture.zone, QTimeZone(10800));
        QVERIFY(!PortalCulture::fromSettings(settings(R"({"utc_offset":999999})")).zone.isValid());
    }

    void whatIsNotUnderstoodKeepsTheBase()
    {
        PortalCulture base;
        base.firstDay = Qt::Saturday;
        const auto culture = PortalCulture::fromSettings(settings(R"({
            "FORMAT_DATE":"D MMMM YYYY","FORMAT_DATETIME":"nonsense","week_start":"XX",
            "timezone":"Nowhere/Land","work_time_start":"late"})"), base);
        QCOMPARE(culture, base);
    }

    void dateTimeFormatAlwaysStartsWithTheDateFormat()
    {
        // The time is read after the date: a date-time format that does not begin with it is not used.
        const auto culture = PortalCulture::fromSettings(settings(R"({
            "FORMAT_DATE":"DD.MM.YYYY","FORMAT_DATETIME":"HH:MI DD.MM.YYYY"})"));
        QCOMPARE(culture.dateTimeFormat, QStringLiteral("dd.MM.yyyy HH:mm"));
    }

    void portalFormatsBecomeQtFormats()
    {
        const QString fallback = QStringLiteral("dd.MM.yyyy");
        QCOMPARE(PortalCulture::qtFormat(QStringLiteral("DD.MM.YYYY"), fallback, false), QStringLiteral("dd.MM.yyyy"));
        QCOMPARE(PortalCulture::qtFormat(QStringLiteral("YYYY-MM-DD"), fallback, false), QStringLiteral("yyyy-MM-dd"));
        QCOMPARE(PortalCulture::qtFormat(QStringLiteral("DD/MM/YYYY HH:MI:SS"), fallback, true),
                 QStringLiteral("dd/MM/yyyy HH:mm:ss"));
        QCOMPARE(PortalCulture::qtFormat(QString(), fallback, false), fallback);
        QCOMPARE(PortalCulture::qtFormat(QStringLiteral("DD MMM YYYY"), fallback, false), fallback);
        // A format without the year does not survive a probe date.
        QCOMPARE(PortalCulture::qtFormat(QStringLiteral("DD.MM"), fallback, false), fallback);
    }

    void workTimeIsHoursOrHoursAndMinutes()
    {
        QCOMPARE(PortalCulture::workTime(QJsonValue(9)), QTime(9, 0));
        QCOMPARE(PortalCulture::workTime(QJsonValue(QStringLiteral("9"))), QTime(9, 0));
        QCOMPARE(PortalCulture::workTime(QJsonValue(QStringLiteral("18.30"))), QTime(18, 30));
        QVERIFY(!PortalCulture::workTime(QJsonValue(QStringLiteral("25"))).isValid());
        QVERIFY(!PortalCulture::workTime(QJsonValue()).isValid());
    }
};

QTEST_GUILESS_MAIN(TestPortalCulture)
#include "tst_portal_culture.moc"
