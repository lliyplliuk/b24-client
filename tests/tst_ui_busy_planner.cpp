#include "ui/calendar/busy_planner.h"
#include "ui/theme.h"

#include <QApplication>
#include <QImage>
#include <QTest>

using namespace bx;
using namespace bx::ui;

// The planner of the event form as painted: the hour scale, a line per person and room with the busy
// times coloured by kind (an unanswered one paler), and the meeting's own interval framed over all lines.
// The same lines are read out in the accessible description.

namespace {

const QTimeZone kZone(QByteArrayLiteral("Europe/Moscow"));

QDateTime at(int hour, int minute = 0)
{
    return QDateTime(QDate(2026, 12, 4), QTime(hour, minute), kZone);
}

BusyInterval interval(int from, int to, BusyKind kind)
{
    return {at(from), at(to), kind, QStringLiteral("Занято")};
}

bool hasColor(const QImage &image, const QRect &area, const QColor &color)
{
    for (int x = area.left(); x <= area.right(); ++x) {
        for (int y = area.top(); y <= area.bottom(); ++y) {
            const auto pixel = image.pixelColor(x, y);
            if (std::abs(pixel.red() - color.red()) < 3 && std::abs(pixel.green() - color.green()) < 3
                && std::abs(pixel.blue() - color.blue()) < 3)
                return true;
        }
    }
    return false;
}

} // namespace

class TestUiBusyPlanner : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { theme::installPalette(*qApp); }
    void paintsEveryKindAndTheMeeting();
    void describesTheLinesForScreenReaders();
    void paintsWithoutASpan();
};

void TestUiBusyPlanner::paintsEveryKindAndTheMeeting()
{
    BusyPlanner planner;
    planner.resize(600, 200);
    planner.setSpan(at(8, 30), at(18), kZone);
    planner.setRows({{BusyOwner::Person, QStringLiteral("11"), QStringLiteral("Анна Смит"),
                      {interval(9, 10, BusyKind::Busy), interval(11, 12, BusyKind::Tentative)}},
                     {BusyOwner::Person, QStringLiteral("22"), QString(),
                      {interval(13, 14, BusyKind::Away), interval(15, 17, BusyKind::Absence)}},
                     {BusyOwner::Room, QStringLiteral("calendar_77"), QStringLiteral("Переговорная"), {}}});
    planner.setMeeting(at(10), at(11));
    planner.show();
    QVERIFY(planner.meetingBand().has_value());
    const auto image = planner.grab().toImage();
    const auto &palette = theme::palette();
    QVERIFY(hasColor(image, image.rect(), palette.calendarBlue));
    QVERIFY(hasColor(image, image.rect(), palette.calendarPurple));
    QVERIFY(hasColor(image, image.rect(), palette.calendarGray));
    QVERIFY(hasColor(image, image.rect(), palette.accent)); // the meeting's frame
    QVERIFY(planner.sizeHint().height() >= planner.minimumSizeHint().height());
}

void TestUiBusyPlanner::describesTheLinesForScreenReaders()
{
    BusyPlanner planner;
    planner.setSpan(at(8), at(18), kZone);
    planner.setRows({{BusyOwner::Person, QStringLiteral("11"), QStringLiteral("Анна Смит"),
                      {interval(9, 10, BusyKind::Busy), interval(11, 12, BusyKind::Tentative),
                       interval(13, 14, BusyKind::Away), interval(15, 16, BusyKind::Absence)}}});
    const auto text = planner.accessibleDescription();
    QVERIFY(text.contains(QStringLiteral("Анна Смит")));
    QVERIFY(text.contains(QStringLiteral("под вопросом")));
    QVERIFY(text.contains(QStringLiteral("отсутствует")));
    QVERIFY(text.contains(QStringLiteral("в отпуске")));
    QVERIFY(planner.bandsOf(5).isEmpty());
}

void TestUiBusyPlanner::paintsWithoutASpan()
{
    BusyPlanner planner;
    planner.resize(300, 100);
    planner.setRows({{BusyOwner::Person, QStringLiteral("11"), {}, {}}});
    QVERIFY(!planner.meetingBand());
    QVERIFY(!planner.grab().isNull());
}

QTEST_MAIN(TestUiBusyPlanner)
#include "tst_ui_busy_planner.moc"
