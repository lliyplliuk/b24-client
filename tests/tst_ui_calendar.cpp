#include "core/tunables.h"
#include "pilot_fixture.h"
#include "workspace_sections.h"

#include "core/calendar/demo_calendar.h"
#include "ui/calendar/calendar_panel.h"
#include "ui/calendar/calendar_section.h"
#include "ui/calendar/event_card.h"
#include "ui/calendar/event_form.h"
#include "ui/entity_picker.h"
#include "ui/navigator.h"
#include "ui/section_host.h"
#include "ui/universal/agenda_list.h"
#include "ui/universal/agenda_row_painter.h"
#include "ui/universal/month_grid.h"
#include "ui/universal/time_grid.h"
#include "ui/theme.h"
#include "ui/workspace_theme.h"

#include <QAbstractButton>
#include <QAccessible>
#include <QAccessibleActionInterface>
#include <QDateEdit>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QStandardItemModel>
#include <QSignalSpy>
#include <QTest>
#include <QTimeEdit>
#include <QVBoxLayout>

using namespace bx;
using namespace bx::test;

namespace {

const QDate kThursday(2026, 11, 26);

ui::CalendarCulture testCulture()
{
    ui::CalendarCulture culture;
    culture.firstDayOfWeek = Qt::Monday;
    culture.timeFormat = QStringLiteral("HH:mm");
    return culture;
}

ui::CalendarPanel::Clock fixedClock(const QTime &time = QTime(11, 20))
{
    return [time] { return QDateTime(kThursday, time); };
}

// Hand-written calendar domain: remembers every read and answers only when the test says so.
class StubCalendar final : public CalendarApi {
    Q_OBJECT
public:
    QString requestCalendars() override
    {
        calendarRequests.append(nextRequestId());
        return calendarRequests.last();
    }
    QString requestEvents(const CalendarRange &range) override
    {
        eventRequests.append(nextRequestId());
        ranges.append(range);
        return eventRequests.last();
    }
    QString respondToInvitation(const CalendarEvent &, AttendeeStatus, RecurrenceScope) override { return nextRequestId(); }
    QString createEvent(const CalendarEvent &draft) override
    {
        created.append(draft);
        return lastCreate = nextRequestId();
    }
    QString updateEvent(const CalendarEvent &, const CalendarEvent &, RecurrenceScope) override { return nextRequestId(); }
    QString deleteEvent(const CalendarEvent &, RecurrenceScope) override { return nextRequestId(); }
    QString moveEvent(const CalendarEvent &, const QDateTime &, const QDateTime &, RecurrenceScope) override
    {
        return nextRequestId();
    }
    QString setCalendarVisible(const QString &, bool) override { return nextRequestId(); }
    QString trackUserCalendars(const QString &) override { return nextRequestId(); }
    QString untrackCalendar(const QString &) override { return nextRequestId(); }
    void requestInvitationCount() override { ++invitationRequests; }
    QString prepareChatMeeting(const QString &dialogId) override
    {
        meetingDialogs.append(dialogId);
        return lastMeeting = nextRequestId();
    }

    QVector<CalendarEvent> created;
    QString lastCreate;
    QStringList meetingDialogs;
    QString lastMeeting;
    int invitationRequests = 0;
    QStringList calendarRequests;
    QStringList eventRequests;
    QVector<CalendarRange> ranges;
};

CalendarEvent occurrence(const QString &id, const QString &name, const QDate &day, QTime from, int minutes)
{
    CalendarEvent result;
    result.id = id;
    result.sectionId = QStringLiteral("s-my");
    result.name = name;
    result.start = QDateTime(day, from);
    result.end = result.start.addSecs(60 * minutes);
    return result;
}

CalendarEvent allDayEvent(const QString &id, const QString &name, const QDate &first, const QDate &last)
{
    auto result = occurrence(id, name, first, QTime(0, 0), 0);
    result.allDay = true;
    result.end = QDateTime(last, QTime(0, 0));
    return result;
}

// The shell side a section sees: online, with a Navigator that records chat targets.
class StubHost final : public ui::SectionHost {
public:
    StubHost()
        : m_navigator([](const QString &) -> ui::Section * { return nullptr; }, {})
    {
        m_navigator.addHandler(QStringLiteral("chats"), QStringLiteral("chat"),
                               [this](const NavTarget &target, const ui::Navigator::Context &) {
                                   opened.append(target.entityId);
                                   return true;
                               });
    }
    bool portalOnline() const override { return true; }
    bool sessionValid() const override { return true; }
    const ui::Navigator *navigator() const override { return &m_navigator; }

    QStringList opened;

private:
    ui::Navigator m_navigator;
};

QList<ui::EventCard *> openCards()
{
    QList<ui::EventCard *> cards;
    for (auto *widget : QApplication::topLevelWidgets())
        if (auto *card = qobject_cast<ui::EventCard *>(widget); card && card->isVisible())
            cards.append(card);
    return cards;
}

template<typename Widget>
Widget *named(const QWidget *root, const QString &name)
{
    return findAccessible<Widget>(root, name);
}

} // namespace

class UiCalendarTest final : public PilotFixture {
    Q_OBJECT
private slots:
    void railShowsCalendarWithTheDemoDomain()
    {
        DemoBackend backend;
        QVERIFY(backend.domains().get<CalendarApi>());
        MainWindow window(&backend, workspaceSections());
        window.show();
        auto *rail = window.findChild<QListWidget *>(QStringLiteral("sections"));
        QVERIFY(rail);
        int row = -1;
        for (int i = 0; i < rail->count(); ++i)
            if (rail->item(i)->text() == QStringLiteral("Календарь"))
                row = i;
        QVERIFY(row >= 0);
        QCOMPARE(rail->item(row)->toolTip(), QStringLiteral("Календарь (Alt+%1)").arg(row + 1));
        QCOMPARE(rail->item(row)->data(ui::SectionGlyph).toInt(), int(ui::Glyph::Calendar));
        rail->setCurrentRow(row);
        auto *panel = window.findChild<ui::CalendarPanel *>();
        QVERIFY(panel);
        QTRY_VERIFY(!panel->events().isEmpty()); // the demo week is read on entering the section
        QVERIFY(!panel->hasError());
    }

    void noCalendarSectionWithoutTheDomain()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        QVERIFY(!backend->domains().get<CalendarApi>());
        const auto offered = workspaceSections().availableFor(*backend);
        QCOMPARE(offered.indexOf(QStringLiteral("calendar")), -1);
        QVERIFY(workspaceSections().indexOf(QStringLiteral("calendar")) >= 0);
        MainWindow window(backend.get(), workspaceSections());
        window.show();
        QVERIFY(!window.findChild<ui::CalendarPanel *>());
    }

    void readsTheVisibleWeekAndNavigates()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        panel.reload();
        QCOMPARE(api.calendarRequests.size(), 1);
        QCOMPARE(api.eventRequests.size(), 1);
        QCOMPARE(api.ranges.last().from, QDate(2026, 11, 23));
        QCOMPARE(api.ranges.last().to, QDate(2026, 11, 30));
        auto *title = named<QLabel>(&panel, QStringLiteral("Период"));
        QVERIFY(title);
        QCOMPARE(title->text(), QStringLiteral("23 – 29 ноября 2026"));

        named<QAbstractButton>(&panel, QStringLiteral("Вперёд"))->click();
        QCOMPARE(api.ranges.last().from, QDate(2026, 11, 30));
        QCOMPARE(api.calendarRequests.size(), 1); // calendars are not read again on navigation
        named<QAbstractButton>(&panel, QStringLiteral("Назад"))->click();
        named<QAbstractButton>(&panel, QStringLiteral("Назад"))->click();
        QCOMPARE(api.ranges.last().from, QDate(2026, 11, 16));
        named<QAbstractButton>(&panel, QStringLiteral("Сегодня"))->click();
        QCOMPARE(api.ranges.last().from, QDate(2026, 11, 23));

        named<QAbstractButton>(&panel, QStringLiteral("День"))->click();
        QCOMPARE(panel.period().mode(), ui::CalendarViewMode::Day);
        QCOMPARE(api.ranges.last().from, kThursday);
        QCOMPARE(api.ranges.last().to, kThursday.addDays(1));
        QCOMPARE(panel.grid()->state().days.size(), 1);
        QCOMPARE(title->text(), QStringLiteral("четверг, 26 ноября 2026"));
        named<QAbstractButton>(&panel, QStringLiteral("Неделя"))->click();
        QCOMPARE(panel.grid()->state().days.size(), 7);
    }

    void showsLoadedEventsAndAnEmptyState()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        panel.reload();
        auto *empty = panel.findChild<QLabel *>(QStringLiteral("calendarEmpty"));
        QVERIFY(empty);
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {});
        QVERIFY(empty->isVisible());
        QCOMPARE(empty->text(), QStringLiteral("На этой неделе событий нет"));
        QVERIFY(panel.grid()->isVisible()); // a double click on the grid still creates an event

        named<QAbstractButton>(&panel, QStringLiteral("Вперёд"))->click();
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(),
                              {occurrence("1", "Планёрка", QDate(2026, 12, 1), QTime(10, 0), 30)});
        QVERIFY(!empty->isVisible());
        QCOMPARE(panel.events().size(), 1);
        QCOMPARE(panel.grid()->state().items.size(), 1);
    }

    void staleAnswerIsIgnored()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.show();
        panel.reload();
        const auto oldRequest = api.eventRequests.last();
        const auto oldRange = api.ranges.last();
        named<QAbstractButton>(&panel, QStringLiteral("Вперёд"))->click();
        const auto newRequest = api.eventRequests.last();
        QVERIFY(oldRequest != newRequest);

        emit api.eventsLoaded(newRequest, api.ranges.last(),
                              {occurrence("2", "Новая", QDate(2026, 12, 2), QTime(9, 0), 60)});
        emit api.eventsLoaded(oldRequest, oldRange, {occurrence("1", "Старая", kThursday, QTime(9, 0), 60)});
        emit api.loadFailed(oldRequest, QStringLiteral("Сеть недоступна"));
        QCOMPARE(panel.events().size(), 1);
        QCOMPARE(panel.events().first().name, QStringLiteral("Новая"));
        QVERIFY(!panel.hasError());
    }

    void failedReadShowsTheReasonAndRetries()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.show();
        panel.reload();
        emit api.loadFailed(api.eventRequests.last(), QStringLiteral("Портал недоступен"));
        QVERIFY(panel.hasError());
        QVERIFY(panel.errorText().contains(QStringLiteral("Портал недоступен")));
        QVERIFY(!panel.grid()->isVisible());
        auto *retry = named<QPushButton>(&panel, QStringLiteral("Повторить"));
        QVERIFY(retry && retry->isVisible());

        const int reads = api.eventRequests.size();
        retry->click();
        QCOMPARE(api.eventRequests.size(), reads + 1);
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(),
                              {occurrence("1", "Планёрка", kThursday, QTime(10, 0), 30)});
        QVERIFY(!panel.hasError());
        QVERIFY(panel.grid()->isVisible());
    }

    void failedCalendarsReadIsAnErrorToo()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.show();
        panel.reload();
        emit api.loadFailed(api.calendarRequests.last(), QStringLiteral("Нет доступа"));
        QVERIFY(panel.hasError());
        named<QPushButton>(&panel, QStringLiteral("Повторить"))->click();
        QCOMPARE(api.calendarRequests.size(), 2);
    }

    void laterSuccessReplacesTheError()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.show();
        panel.reload();
        emit api.loadFailed(api.eventRequests.last(), QStringLiteral("Портал недоступен"));
        QVERIFY(panel.hasError());
        // Another week: read afresh, the grid is back while it loads and after it answers.
        named<QAbstractButton>(&panel, QStringLiteral("Вперёд"))->click();
        QVERIFY(!panel.hasError());
        emit api.loadFailed(api.eventRequests.last(), QStringLiteral("Портал недоступен"));
        QVERIFY(panel.hasError());
        // Someone changed events: the new read succeeds, the error goes.
        emit api.eventsChanged();
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {});
        QVERIFY(!panel.hasError());
        QVERIFY(panel.grid()->isVisible());
    }

    void keyboardMovesBetweenEventsAndOpensThem()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        QApplication::setActiveWindow(&panel);
        QVERIFY(QTest::qWaitForWindowActive(&panel));
        panel.reload();
        const auto mon = occurrence("1", "Пн утро", QDate(2026, 11, 23), QTime(9, 0), 60);
        const auto thuMorning = occurrence("2", "Чт утро", kThursday, QTime(9, 0), 60);
        const auto thuNoon = occurrence("3", "Чт полдень", kThursday, QTime(12, 0), 60);
        const auto fri = occurrence("4", "Пт", QDate(2026, 11, 27), QTime(12, 30), 30);
        auto trip = occurrence("5", "Командировка", kThursday, QTime(0, 0), 0);
        trip.allDay = true;
        trip.end = QDateTime(QDate(2026, 11, 27), QTime(0, 0));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {mon, thuMorning, thuNoon, fri, trip});
        auto *grid = panel.grid();
        QVERIFY(grid->focusPolicy() & Qt::TabFocus);

        // Tab from the last toolbar button enters the grid, on today's first item (the trip on top).
        named<QAbstractButton>(&panel, QStringLiteral("Неделя"))->setFocus();
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QVERIFY(grid->hasFocus());
        QCOMPARE(grid->currentKey(), trip.instanceKey());
        QTest::keyClick(grid, Qt::Key_Down);
        QCOMPARE(grid->currentKey(), thuMorning.instanceKey());
        QTest::keyClick(grid, Qt::Key_Down);
        QCOMPARE(grid->currentKey(), thuNoon.instanceKey());
        QTest::keyClick(grid, Qt::Key_Down); // the last of the day: stays
        QCOMPARE(grid->currentKey(), thuNoon.instanceKey());
        QTest::keyClick(grid, Qt::Key_Right); // Friday, the closest in time
        QCOMPARE(grid->currentKey(), fri.instanceKey());
        QTest::keyClick(grid, Qt::Key_Up); // the trip goes on on Friday
        QCOMPARE(grid->currentKey(), trip.instanceKey());
        QTest::keyClick(grid, Qt::Key_Left);
        QTest::keyClick(grid, Qt::Key_Left); // Wednesday is empty: on to Monday
        QCOMPARE(grid->currentKey(), mon.instanceKey());

        QSignalSpy opened(&panel, &ui::CalendarPanel::eventOpenRequested);
        QTest::keyClick(grid, Qt::Key_Return);
        QTest::keyClick(grid, Qt::Key_Space);
        QCOMPARE(opened.size(), 2);
        QCOMPARE(opened.first().first().value<CalendarEvent>().id, QStringLiteral("1"));
        QVERIFY(grid->state().focused);
        QCOMPARE(grid->state().currentItem(), 0);
    }

    void eventsAreAccessibleChildren()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        panel.reload();
        bx::CalendarSection calendar{QStringLiteral("s-my"), QStringLiteral("Рабочие встречи"), QStringLiteral("#2fc6f6"),
                                     QStringLiteral("user"), QStringLiteral("1"), CalendarOwnership::Own, true, true};
        emit api.calendarsLoaded(api.calendarRequests.last(), {calendar});
        auto interview = occurrence("3", "Интервью", kThursday, QTime(16, 0), 60);
        interview.isMeeting = true;
        interview.myStatus = AttendeeStatus::Pending;
        auto trip = occurrence("5", "Командировка", kThursday, QTime(0, 0), 0);
        trip.allDay = true;
        trip.end = QDateTime(kThursday, QTime(0, 0));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {interview, trip});

        auto *grid = panel.grid();
        auto *iface = QAccessible::queryAccessibleInterface(grid);
        QVERIFY(iface);
        QCOMPARE(iface->role(), QAccessible::List);
        QCOMPARE(iface->childCount(), 2);
        auto *first = iface->child(0); // keyboard order: the all-day strip first
        QCOMPARE(first->text(QAccessible::Name), QStringLiteral("Командировка"));
        QCOMPARE(first->text(QAccessible::Description),
                 QStringLiteral("четверг, 26 ноября, весь день, календарь «Рабочие встречи»"));
        auto *second = iface->child(1);
        QCOMPARE(second->text(QAccessible::Name), QStringLiteral("Интервью"));
        QCOMPARE(second->text(QAccessible::Description),
                 QStringLiteral("четверг, 26 ноября, 16:00 – 17:00, календарь «Рабочие встречи», приглашение без ответа"));
        QCOMPARE(second->role(), QAccessible::ListItem);
        QCOMPARE(iface->indexOfChild(second), 1);
        QCOMPARE(second->parent(), iface);
        QSignalSpy opened(&panel, &ui::CalendarPanel::eventOpenRequested);
        second->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first().first().value<CalendarEvent>().id, QStringLiteral("3"));
    }

    void railBadgeFollowsTheInvitationCountAndClearsWithTheAccount()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        QCOMPARE(section.railState().unreadCount, qint64(0));
        QVERIFY(section.railState().detail.isEmpty());
        QSignalSpy railChanged(&section, &ui::Section::railStateChanged);

        // The count is asked for at start, and every answer moves the badge.
        section.started();
        QCOMPARE(api.invitationRequests, 1);
        emit api.invitationCountChanged(3);
        QCOMPARE(section.railState().unreadCount, qint64(3));
        QVERIFY(section.railState().detail.contains(QStringLiteral("3")));
        QCOMPARE(railChanged.size(), 1);
        emit api.invitationCountChanged(3); // the same count: nothing to repaint
        QCOMPARE(railChanged.size(), 1);
        emit api.invitationCountChanged(2); // an answer to an invitation
        QCOMPARE(section.railState().unreadCount, qint64(2));
        QCOMPARE(railChanged.size(), 2);

        // Another account: the old badge goes at once.
        section.resetAccount(true);
        QCOMPARE(section.railState().unreadCount, qint64(0));
        QVERIFY(section.railState().detail.isEmpty());
        QCOMPARE(railChanged.size(), 3);
    }

    void railBadgeOfTheDemoCalendarFollowsAnswersAndIncomingInvitations()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        const QVector<Person> people{{QStringLiteral("1"), QStringLiteral("Вы"), {}, {}},
                                     {QStringLiteral("2"), QStringLiteral("Ирина"), {}, {}}};
        DemoCalendar api(kThursday, people);
        backend->domains().add(&api);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        section.started();
        QTRY_VERIFY(section.railState().unreadCount > 0);
        const auto before = section.railState().unreadCount;
        const auto start = QDateTime(kThursday.addDays(2), QTime(15, 0));
        api.simulateIncomingInvitation(QStringLiteral("Новая встреча"), start, start.addSecs(1800));
        QCOMPARE(section.railState().unreadCount, before + 1);
    }

    void listKeepsItsPlaceWhenAPullChangeRereadsIt()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 300);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.setViewMode(ui::CalendarViewMode::List);
        panel.reload();
        const auto build = [](const QString &suffix) {
            QVector<CalendarEvent> events;
            for (int day = 0; day < 30; ++day)
                events.append(occurrence(QString::number(day), QStringLiteral("Событие %1%2").arg(day).arg(suffix),
                                         QDate(2026, 11, 1).addDays(day), QTime(10, 0), 30));
            return events;
        };
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), build({}));
        auto *agenda = panel.agenda();
        agenda->scrollToDay(QDate(2026, 11, 2));
        QCOMPARE(agenda->topDay(), QDate(2026, 11, 2));

        // Someone else changed an event: the same days are read again, with no action of the user.
        const int reads = api.eventRequests.size();
        const auto range = api.ranges.last();
        emit api.eventsChanged();
        QCOMPARE(api.eventRequests.size(), reads + 1);
        QCOMPARE(api.ranges.last().from, range.from);
        QCOMPARE(api.ranges.last().to, range.to);
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), build(QStringLiteral(" (изм.)")));
        QCOMPARE(agenda->topDay(), QDate(2026, 11, 2)); // the place is kept
        QCOMPARE(panel.events().size(), 30);
        QCOMPARE(panel.events().at(2).name, QStringLiteral("Событие 2 (изм.)"));
    }

    void weekGridRereadsOnPullChangeAndKeepsTheKeyboardOnItsEvent()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        panel.reload();
        const auto planning = occurrence("1", "Планёрка", kThursday, QTime(10, 0), 60);
        const auto review = occurrence("2", "Ревью", kThursday, QTime(14, 0), 60);
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {planning, review});
        auto *grid = panel.grid();
        grid->setFocus();
        QTest::keyClick(grid, Qt::Key_Down);
        const auto current = grid->currentKey();
        QVERIFY(!current.isEmpty());

        const int reads = api.eventRequests.size();
        emit api.eventsChanged();
        QCOMPARE(api.eventRequests.size(), reads + 1);
        auto moved = planning;
        moved.name = QStringLiteral("Планёрка (перенос)");
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {moved, review});
        QCOMPARE(panel.events().first().name, QStringLiteral("Планёрка (перенос)"));
        QCOMPARE(grid->currentKey(), current); // the keyboard stays on the same event
    }

    // The panel tells the sidebar's mini-calendar the date its clock shows, so «сегодня» moves at midnight.
    void todayFollowsTheClock()
    {
        StubCalendar api;
        QDateTime now(kThursday, QTime(23, 59));
        ui::CalendarPanel panel(&api, testCulture(), nullptr, [&now] { return now; });
        QCOMPARE(panel.today(), kThursday);
        QSignalSpy spy(&panel, &ui::CalendarPanel::todayChanged);
        panel.refreshClock();
        QCOMPARE(spy.size(), 0); // the same day: nothing to tell
        now = QDateTime(kThursday.addDays(1), QTime(0, 0));
        panel.refreshClock();
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.first().first().toDate(), kThursday.addDays(1));
        QCOMPARE(panel.today(), kThursday.addDays(1));
    }

    // A title that fits the free width of a list row is drawn whole, not cut with «…».
    void agendaTitleFitsAWideRow()
    {
        const auto ink = theme::palette().ink;
        const auto paintTitle = [&](const QString &name, bool reference) {
            QImage image(1000, 30, QImage::Format_ARGB32);
            image.fill(theme::palette().surface); // the row's own background
            QPainter painter(&image);
            QFont font = qApp->font();
            font.setPixelSize(14);
            font.setWeight(QFont::DemiBold);
            painter.setRenderHint(QPainter::Antialiasing); // as the row's painter draws
            if (reference) {
                painter.setFont(font);
                painter.setPen(ink);
                painter.drawText(QRect(100, 0, 800, 30), Qt::AlignLeft | Qt::AlignVCenter, name);
            } else {
                QStandardItemModel model;
                auto *item = new QStandardItem;
                item->setData(name, Qt::AccessibleTextRole);
                item->setData(QStringLiteral("x"), ui::AgendaRowPainter::KeyRole);
                item->setData(QString(), ui::AgendaRowPainter::TimeRole);
                model.appendRow(item);
                QStyleOptionViewItem option;
                option.rect = QRect(0, 0, 1000, 30);
                option.font = qApp->font();
                ui::AgendaRowPainter().paint(&painter, option, model.index(0, 0));
            }
            return image;
        };
        const auto bounds = [](const QImage &image, int from) {
            int first = -1, last = -1;
            for (int x = from; x < image.width(); ++x)
                for (int y = 0; y < image.height(); ++y)
                    if (qGray(image.pixel(x, y)) < 140) {
                        if (first < 0)
                            first = x;
                        last = x;
                        break;
                    }
            return std::pair{first, last};
        };
        for (const auto &name : {QStringLiteral("Синхронизация с поддержкой"), QStringLiteral("Обед с командой"),
                                 QStringLiteral("День рождения компании")}) {
            const auto row = paintTitle(name, false);
            const auto expected = paintTitle(name, true);
            const auto [rowFirst, rowLast] = bounds(row, 150);
            const auto [refFirst, refLast] = bounds(expected, 0);
            QVERIFY2(rowFirst > 0 && refFirst > 0, qPrintable(name));
            QCOMPARE(rowLast - rowFirst, refLast - refFirst);
            for (int dx = 0; dx <= refLast - refFirst; ++dx)
                for (int y = 0; y < 30; ++y)
                    QVERIFY2(row.pixel(rowFirst + dx, y) == expected.pixel(refFirst + dx, y),
                             qPrintable(QStringLiteral("%1 at %2 of %3, y %4").arg(name).arg(dx).arg(refLast - refFirst).arg(y)));
        }
    }

    void minuteTimerRunsOnlyInAVisibleWindow()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        QWidget window;
        auto *layout = new QVBoxLayout(&window);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, &window, nullptr});
        layout->addWidget(section.widget());
        auto *panel = section.panel();
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        section.windowStateChanged();
        QVERIFY(!panel->clockRunning()); // not the active section
        section.activate();
        QVERIFY(panel->clockRunning());
        window.hide();
        section.windowStateChanged();
        QVERIFY(!panel->clockRunning());
        window.show();
        section.windowStateChanged();
        QVERIFY(panel->clockRunning());
        window.showMinimized();
        QTRY_VERIFY(window.isMinimized());
        section.windowStateChanged();
        QVERIFY(!panel->clockRunning());
        window.showNormal();
        section.windowStateChanged();
        QVERIFY(panel->clockRunning());
        section.deactivate();
        QVERIFY(!panel->clockRunning());
    }

    void calendarColourAndHiddenCalendars()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.show();
        panel.reload();
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(),
                              {occurrence("1", "Планёрка", kThursday, QTime(10, 0), 30)});
        bx::CalendarSection calendar{QStringLiteral("s-my"), QStringLiteral("Мой"), QStringLiteral("#9dcf00"),
                                     QStringLiteral("user"), QStringLiteral("1"), CalendarOwnership::Own, true, true};
        emit api.calendarsLoaded(api.calendarRequests.last(), {calendar});
        QCOMPARE(panel.grid()->state().items.first().color, QColor(QStringLiteral("#9dcf00")));
        emit api.calendarsChanged();
        QCOMPARE(api.calendarRequests.size(), 2);
        calendar.visible = false;
        emit api.calendarsLoaded(api.calendarRequests.last(), {calendar});
        QVERIFY(panel.grid()->state().items.isEmpty());
        emit api.eventsChanged();
        QCOMPARE(api.eventRequests.size(), 2);
    }

    void clickOpensAndDoubleClickCreates()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.reload();
        const auto planning = occurrence("1", "Планёрка", kThursday, QTime(10, 0), 60);
        auto trip = occurrence("2", "Командировка", kThursday, QTime(0, 0), 0);
        trip.allDay = true;
        trip.end = QDateTime(kThursday.addDays(1), QTime(0, 0));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {planning, trip});

        QSignalSpy opened(&panel, &ui::CalendarPanel::eventOpenRequested);
        QSignalSpy created(&panel, &ui::CalendarPanel::eventCreateRequested);
        auto *grid = panel.grid();
        grid->scrollToTime(QTime(9, 0));
        const auto rect = grid->itemRect(planning.instanceKey());
        QVERIFY(!rect.isEmpty());
        auto *target = grid->childAt(rect.center());
        QVERIFY(target);
        QTest::mouseClick(target, Qt::LeftButton, {}, target->mapFrom(grid, rect.center()));
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first().first().value<CalendarEvent>().id, QStringLiteral("1"));

        const auto tripRect = grid->itemRect(trip.instanceKey());
        QVERIFY(!tripRect.isEmpty());
        target = grid->childAt(tripRect.center());
        QTest::mouseClick(target, Qt::LeftButton, {}, target->mapFrom(grid, tripRect.center()));
        QCOMPARE(opened.size(), 2);
        QCOMPARE(opened.last().first().value<CalendarEvent>().id, QStringLiteral("2"));

        // Tuesday 14:00 is empty.
        const auto empty = grid->pointAt(1, QTime(14, 10));
        target = grid->childAt(empty);
        QTest::mouseDClick(target, Qt::LeftButton, {}, target->mapFrom(grid, empty));
        QCOMPARE(created.size(), 1);
        QCOMPARE(created.first().at(0).toDateTime(), QDateTime(QDate(2026, 11, 24), QTime(14, 0)));
        QCOMPARE(created.first().at(1).toBool(), false);

        const auto allDay = grid->allDayPointAt(2);
        target = grid->childAt(allDay);
        QTest::mouseDClick(target, Qt::LeftButton, {}, target->mapFrom(grid, allDay));
        QCOMPARE(created.size(), 2);
        QCOMPARE(created.last().at(0).toDateTime().date(), QDate(2026, 11, 25));
        QCOMPARE(created.last().at(1).toBool(), true);
        QCOMPARE(opened.size(), 2);
    }

    void gridMarksNowAndUnansweredInvitations()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock(QTime(11, 20)));
        panel.show();
        panel.reload();
        auto invitation = occurrence("3", "Интервью", kThursday, QTime(16, 0), 60);
        invitation.isMeeting = true;
        invitation.myStatus = AttendeeStatus::Pending;
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {invitation});
        QCOMPARE(panel.grid()->state().now, QDateTime(kThursday, QTime(11, 20)));
        QVERIFY(panel.grid()->state().items.first().tentative);
    }

    void sectionReadsOnEntryAndResetsWithTheAccount()
    {
        // DemoBackend already has a calendar; the fixture backend has none, so the stub is the domain.
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        QWidget parent;
        auto section = std::make_unique<ui::CalendarSection>(ui::SectionContext{backend.get(), false, &parent, nullptr});
        QCOMPARE(section->widget()->parentWidget(), &parent);
        QCOMPARE(section->panel()->parentWidget(), section->widget());
        QVERIFY(api.eventRequests.isEmpty()); // nothing is read until the section is shown
        section->refresh(ui::SectionRefresh::Shown);
        QCOMPARE(api.eventRequests.size(), 1);
        QCOMPARE(api.calendarRequests.size(), 1);
        section->refresh(ui::SectionRefresh::Full);
        QCOMPARE(api.calendarRequests.size(), 2);
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(),
                              {occurrence("1", "Планёрка", QDate::currentDate(), QTime(10, 0), 30)});
        QCOMPARE(section->panel()->events().size(), 1);
        section->resetAccount(true);
        QVERIFY(section->panel()->events().isEmpty());
        ui::SectionFailure failure;
        QVERIFY(!section->handleFailure(failure));
    }

    void switchesBetweenTheFourViews()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        panel.reload();
        auto *title = named<QLabel>(&panel, QStringLiteral("Период"));
        QSignalSpy changed(&panel, &ui::CalendarPanel::viewModeChanged);

        named<QAbstractButton>(&panel, QStringLiteral("Месяц"))->click();
        QCOMPARE(panel.period().mode(), ui::CalendarViewMode::Month);
        QCOMPARE(api.ranges.last().from, QDate(2026, 10, 26));
        QCOMPARE(api.ranges.last().to, QDate(2026, 12, 7));
        QCOMPARE(title->text(), QStringLiteral("ноябрь 2026"));
        QVERIFY(panel.monthGrid()->isVisible());
        QVERIFY(!panel.grid()->isVisible());
        QCOMPARE(panel.monthGrid()->state().days.size(), 42);
        named<QAbstractButton>(&panel, QStringLiteral("Вперёд"))->click();
        QCOMPARE(api.ranges.last().from, QDate(2026, 11, 30));
        QCOMPARE(title->text(), QStringLiteral("декабрь 2026"));
        named<QAbstractButton>(&panel, QStringLiteral("Назад"))->click();

        named<QAbstractButton>(&panel, QStringLiteral("Список"))->click();
        QCOMPARE(panel.period().mode(), ui::CalendarViewMode::List);
        QCOMPARE(api.ranges.last().from, QDate(2026, 10, 26));
        QCOMPARE(api.ranges.last().to, QDate(2026, 12, 7));
        QVERIFY(panel.agenda()->isVisible());
        QVERIFY(!panel.monthGrid()->isVisible());

        named<QAbstractButton>(&panel, QStringLiteral("Неделя"))->click();
        QVERIFY(panel.grid()->isVisible());
        QCOMPARE(api.ranges.last().from, QDate(2026, 11, 23));
        QCOMPARE(changed.size(), 3);
        QCOMPARE(changed.last().first().value<ui::CalendarViewMode>(), ui::CalendarViewMode::Week);
    }

    void monthShowsEventsTodayAndMore()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 640);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.setViewMode(ui::CalendarViewMode::Month);
        panel.reload();
        QVector<CalendarEvent> busy;
        for (int i = 0; i < 8; ++i)
            busy.append(occurrence(QString::number(i), QStringLiteral("Встреча %1").arg(i), kThursday, QTime(8 + i, 0), 30));
        busy.append(allDayEvent("trip", "Командировка", QDate(2026, 11, 28), QDate(2026, 12, 1)));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), busy);

        auto *month = panel.monthGrid();
        QCOMPARE(month->state().today, kThursday);
        QCOMPARE(month->state().monthStart, QDate(2026, 11, 1));
        QVERIFY(month->isMuted(QDate(2026, 10, 31)));
        QVERIFY(!month->isMuted(QDate(2026, 11, 30)));
        QVERIFY(month->isMuted(QDate(2026, 12, 1)));
        const int more = month->moreCount(kThursday);
        QVERIFY2(more > 0, "eight events do not fit a cell of a six-week month");
        QVERIFY(!month->itemRect(busy.first().instanceKey()).isEmpty());
        QVERIFY(month->itemRect(busy.last().instanceKey()).isValid()); // the bar is drawn
        QVERIFY(month->itemRect(busy.at(7).instanceKey()).isEmpty()); // the last meeting hides in «ещё»

        QSignalSpy opened(&panel, &ui::CalendarPanel::eventOpenRequested);
        auto rect = month->itemRect(busy.first().instanceKey());
        QTest::mouseClick(month, Qt::LeftButton, {}, rect.center());
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first().first().value<CalendarEvent>().id, QStringLiteral("0"));

        // «ещё N» opens the day.
        rect = month->moreRect(kThursday);
        QVERIFY(!rect.isEmpty());
        QTest::mouseClick(month, Qt::LeftButton, {}, rect.center());
        QCOMPARE(panel.period().mode(), ui::CalendarViewMode::Day);
        QCOMPARE(panel.period().first(), kThursday);
        QCOMPARE(api.ranges.last().from, kThursday);
    }

    void monthIsReachableByKeyboardAndScreenReaders()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        QApplication::setActiveWindow(&panel);
        QVERIFY(QTest::qWaitForWindowActive(&panel));
        panel.setViewMode(ui::CalendarViewMode::Month);
        panel.reload();
        const auto wed = occurrence("1", "Ср", QDate(2026, 11, 25), QTime(9, 0), 60);
        const auto thuMorning = occurrence("2", "Чт утро", kThursday, QTime(9, 0), 60);
        const auto thuNoon = occurrence("3", "Чт полдень", kThursday, QTime(12, 0), 60);
        const auto nextThu = occurrence("4", "Через неделю", kThursday.addDays(7), QTime(10, 0), 60);
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {wed, thuMorning, thuNoon, nextThu});
        auto *month = panel.monthGrid();
        QVERIFY(month->focusPolicy() & Qt::TabFocus);
        month->setFocus();
        QVERIFY(month->hasFocus());
        QCOMPARE(month->currentKey(), thuMorning.instanceKey()); // today's first event
        QTest::keyClick(month, Qt::Key_Down);
        QCOMPARE(month->currentKey(), thuNoon.instanceKey());
        QTest::keyClick(month, Qt::Key_Down); // the last of the day: on to the week below
        QCOMPARE(month->currentKey(), nextThu.instanceKey());
        QTest::keyClick(month, Qt::Key_Up);
        QCOMPARE(month->currentKey(), thuNoon.instanceKey());
        QTest::keyClick(month, Qt::Key_Left);
        QCOMPARE(month->currentKey(), wed.instanceKey());
        QSignalSpy opened(&panel, &ui::CalendarPanel::eventOpenRequested);
        QTest::keyClick(month, Qt::Key_Return);
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first().first().value<CalendarEvent>().id, QStringLiteral("1"));

        auto *iface = QAccessible::queryAccessibleInterface(month);
        QVERIFY(iface);
        QCOMPARE(iface->role(), QAccessible::List);
        QCOMPARE(iface->childCount(), 4);
        auto *first = iface->child(0);
        QCOMPARE(first->text(QAccessible::Name), QStringLiteral("Ср"));
        QCOMPARE(first->text(QAccessible::Description), QStringLiteral("среда, 25 ноября, 09:00 – 10:00"));
        first->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
        QCOMPARE(opened.size(), 2);
    }

    void listLoadsThePastAndTheFutureWithoutDuplicates()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 700);
        panel.show();
        QApplication::setActiveWindow(&panel);
        QVERIFY(QTest::qWaitForWindowActive(&panel));
        panel.setViewMode(ui::CalendarViewMode::List);
        panel.reload();
        QCOMPARE(api.ranges.last().from, QDate(2026, 10, 26));
        QCOMPARE(api.ranges.last().to, QDate(2026, 12, 7));
        // A trip across the edge of the first portion comes back in the next one too.
        const auto trip = allDayEvent("trip", "Командировка", QDate(2026, 12, 5), QDate(2026, 12, 8));
        const auto planning = occurrence("1", "Планёрка", kThursday, QTime(10, 0), 30);
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {planning, trip});
        auto *agenda = panel.agenda();
        QCOMPARE(agenda->days().first(), kThursday);

        agenda->setFocus();
        QTest::keyClick(agenda, Qt::Key_End);
        QTest::keyClick(agenda, Qt::Key_Down); // past the last row: the next portion
        QCOMPARE(api.eventRequests.size(), 2);
        QCOMPARE(api.ranges.last().from, QDate(2026, 12, 7));
        QCOMPARE(api.ranges.last().to, QDate(2027, 1, 4));
        QTest::keyClick(agenda, Qt::Key_Down); // already on its way: not asked again
        QCOMPARE(api.eventRequests.size(), 2);
        const auto future = api.eventRequests.last();

        QTest::keyClick(agenda, Qt::Key_Home);
        QTest::keyClick(agenda, Qt::Key_Up); // before the first row: the previous portion
        QCOMPARE(api.eventRequests.size(), 3);
        QCOMPARE(api.ranges.last().from, QDate(2026, 9, 28));
        QCOMPARE(api.ranges.last().to, QDate(2026, 10, 26));
        const auto past = api.eventRequests.last();

        const auto newYear = occurrence("2", "Ёлка", QDate(2026, 12, 30), QTime(18, 0), 120);
        emit api.eventsLoaded(future, CalendarRange{QDate(2026, 12, 7), QDate(2027, 1, 4), {}}, {trip, newYear});
        const auto october = occurrence("3", "Отчёт", QDate(2026, 10, 1), QTime(12, 0), 60);
        emit api.eventsLoaded(past, CalendarRange{QDate(2026, 9, 28), QDate(2026, 10, 26), {}}, {october});

        const auto rows = agenda->entries();
        QSet<QPair<QDate, QString>> unique;
        for (const auto &row : rows)
            unique.insert(row);
        QCOMPARE(unique.size(), rows.size());
        QCOMPARE(panel.events().size(), 4);
        QCOMPARE(agenda->days().first(), QDate(2026, 10, 1));
        QCOMPARE(agenda->days().last(), QDate(2026, 12, 30));
        QVERIFY(agenda->days().contains(QDate(2026, 12, 8))); // every day of the trip
        // Both edges asked again: each reads the portion beyond what is loaded now.
        QTest::keyClick(agenda, Qt::Key_Home);
        QTest::keyClick(agenda, Qt::Key_Up);
        QCOMPARE(api.ranges.last().from, QDate(2026, 8, 31));
        QCOMPARE(api.ranges.last().to, QDate(2026, 9, 28));
    }

    void listTodayScrollsToTheCurrentDay()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.resize(1000, 300);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.setViewMode(ui::CalendarViewMode::List);
        panel.reload();
        QVector<CalendarEvent> events;
        for (int day = 0; day < 30; ++day)
            events.append(occurrence(QString::number(day), QStringLiteral("Событие %1").arg(day),
                                     QDate(2026, 11, 1).addDays(day), QTime(10, 0), 30));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), events);
        auto *agenda = panel.agenda();
        QCOMPARE(agenda->topDay(), kThursday); // opens on today
        agenda->scrollToDay(QDate(2026, 11, 2));
        QCOMPARE(agenda->topDay(), QDate(2026, 11, 2));
        const int reads = api.eventRequests.size();
        named<QAbstractButton>(&panel, QStringLiteral("Сегодня"))->click();
        QCOMPARE(agenda->topDay(), kThursday);
        QCOMPARE(api.eventRequests.size(), reads); // today is loaded: nothing to read

        // Another month: «Сегодня» reads today's month again and opens on today.
        named<QAbstractButton>(&panel, QStringLiteral("Вперёд"))->click();
        QCOMPARE(api.ranges.last().from, QDate(2026, 11, 30));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), {});
        QVERIFY(panel.findChild<QLabel *>(QStringLiteral("calendarEmpty"))->isVisible());
        named<QAbstractButton>(&panel, QStringLiteral("Сегодня"))->click();
        QCOMPARE(api.ranges.last().from, QDate(2026, 10, 26));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(), events);
        QCOMPARE(agenda->topDay(), kThursday);
    }

    void listShowsErrorsAndRetries()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock());
        panel.show();
        panel.setViewMode(ui::CalendarViewMode::List);
        panel.reload();
        emit api.loadFailed(api.eventRequests.last(), QStringLiteral("Портал недоступен"));
        QVERIFY(panel.hasError());
        named<QPushButton>(&panel, QStringLiteral("Повторить"))->click();
        QCOMPARE(api.ranges.last().from, QDate(2026, 10, 26));
        emit api.eventsLoaded(api.eventRequests.last(), api.ranges.last(),
                              {occurrence("1", "Планёрка", kThursday, QTime(10, 0), 30)});
        QVERIFY(!panel.hasError());
        QVERIFY(panel.agenda()->isVisible());
        QSignalSpy opened(&panel, &ui::CalendarPanel::eventOpenRequested);
        auto *agenda = panel.agenda();
        agenda->setFocus();
        agenda->setCurrentRow(agenda->rowOf(kThursday, occurrence("1", "Планёрка", kThursday, QTime(10, 0), 30).instanceKey()));
        QVERIFY(agenda->currentRow() > 0); // under the day's heading
        QTest::keyClick(agenda, Qt::Key_Return);
        QCOMPARE(opened.size(), 1);
    }

    void viewIsRestoredPerPortal()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->accountScope = QStringLiteral("https://first.bitrix24.ru");
        StubCalendar api;
        backend->domains().add(&api);
        QWidget parent;
        {
            ui::CalendarSection section(ui::SectionContext{backend.get(), false, &parent, nullptr});
            QCOMPARE(section.panel()->period().mode(), ui::CalendarViewMode::Week);
            named<QAbstractButton>(section.panel(), QStringLiteral("Месяц"))->click();
        }
        ui::CalendarSection again(ui::SectionContext{backend.get(), false, &parent, nullptr});
        QCOMPARE(again.panel()->period().mode(), ui::CalendarViewMode::Month);
        // Another portal keeps its own view.
        backend->accountScope = QStringLiteral("https://second.bitrix24.ru");
        again.resetAccount(true);
        QCOMPARE(again.panel()->period().mode(), ui::CalendarViewMode::Week);
        named<QAbstractButton>(again.panel(), QStringLiteral("Список"))->click();
        backend->accountScope = QStringLiteral("https://first.bitrix24.ru");
        again.resetAccount(true);
        QCOMPARE(again.panel()->period().mode(), ui::CalendarViewMode::Month);
    }

    void sectionOpensOneCardPerEvent()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        StubHost host;
        QWidget window;
        auto *layout = new QVBoxLayout(&window);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, &window, &host});
        layout->addWidget(section.widget());
        window.show();
        auto planning = occurrence("1", "Планёрка", kThursday, QTime(10, 0), 30);
        planning.chatId = QStringLiteral("chat7");
        emit section.panel()->eventOpenRequested(planning);
        QCOMPARE(openCards().size(), 1);
        auto *card = openCards().first();
        QCOMPARE(card->event().id, QStringLiteral("1"));
        QCOMPARE(card->window()->parentWidget(), &window);
        emit section.panel()->eventOpenRequested(planning);
        QCOMPARE(openCards().size(), 1);
        QCOMPARE(openCards().first(), card);

        // «Открыть чат» goes through the shell's Navigator.
        auto *chat = card->findChild<QPushButton *>(QStringLiteral("eventOpenChat"));
        QVERIFY(chat);
        chat->click();
        QCOMPARE(host.opened, QStringList{QStringLiteral("chat7")});

        emit section.panel()->eventOpenRequested(occurrence("2", "Обед", kThursday, QTime(13, 0), 60));
        QCOMPARE(openCards().size(), 2);
        card->close();
        QTRY_COMPARE(openCards().size(), 1);
        emit section.panel()->eventOpenRequested(planning); // closed: a new card
        QCOMPARE(openCards().size(), 2);
        section.resetAccount(true); // another account: its cards go
        QTRY_COMPARE(openCards().size(), 0);
    }

    void createButtonOffersTheNextWholeHour()
    {
        StubCalendar api;
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock(QTime(11, 20)));
        panel.show();
        QSignalSpy created(&panel, &ui::CalendarPanel::eventCreateRequested);
        auto *create = named<QAbstractButton>(&panel, QStringLiteral("Создать событие"));
        QVERIFY(create);
        create->click();
        QCOMPARE(created.size(), 1);
        QCOMPARE(created.first().at(0).toDateTime(), QDateTime(kThursday, QTime(12, 0)));
        QCOMPARE(created.first().at(1).toBool(), false);
    }

    void gridAndToolbarOpenTheFormWithTheTime()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        StubHost host;
        QWidget window;
        auto *layout = new QVBoxLayout(&window);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, &window, &host});
        layout->addWidget(section.widget());
        window.show();
        section.panel()->reload(true);
        const QVector<bx::CalendarSection> calendars{
            {QStringLiteral("s-my"), QStringLiteral("Мой календарь"), QStringLiteral("#9dcf00"), QStringLiteral("user"),
             QStringLiteral("1"), CalendarOwnership::Own, true, true}};
        emit api.calendarsLoaded(api.calendarRequests.last(), calendars);

        // A double click on Tuesday 14:00 in the grid (CalendarPanel::eventCreateRequested).
        emit section.panel()->eventCreateRequested(QDateTime(QDate(2026, 11, 24), QTime(14, 0)), false);
        QCOMPARE(section.forms().size(), 1);
        auto *form = section.forms().first();
        QVERIFY(!form->isEditing());
        QCOMPARE(form->window()->parentWidget(), &window);
        QCOMPARE(form->findChild<QDateEdit *>(QStringLiteral("eventFormStartDate"))->date(), QDate(2026, 11, 24));
        QCOMPARE(form->findChild<QTimeEdit *>(QStringLiteral("eventFormStartTime"))->time(), QTime(14, 0));
        QCOMPARE(form->findChild<QTimeEdit *>(QStringLiteral("eventFormEndTime"))->time(),
                 QTime(14, 0).addSecs(bx::tunables::kNewEventSeconds));
        const auto draft = form->collect();
        QCOMPARE(draft.start, QDateTime(QDate(2026, 11, 24), QTime(14, 0)));
        QCOMPARE(draft.sectionId, QStringLiteral("s-my"));
        form->close();
        QTRY_COMPARE(section.forms().size(), 0);

        // A day's double click: an all-day event on that day.
        emit section.panel()->eventCreateRequested(QDate(2026, 11, 25).startOfDay(), true);
        QCOMPARE(section.forms().size(), 1);
        QVERIFY(section.forms().first()->collect().allDay);
        QCOMPARE(section.forms().first()->collect().start.date(), QDate(2026, 11, 25));

        // «Создать» in the toolbar opens one more.
        named<QAbstractButton>(section.widget(), QStringLiteral("Создать событие"))->click();
        QCOMPARE(section.forms().size(), 2);
        section.resetAccount(true); // another account: its forms go
        QTRY_COMPARE(section.forms().size(), 0);
    }

    void cardEditOpensTheFormForTheEvent()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        StubHost host;
        QWidget window;
        auto *layout = new QVBoxLayout(&window);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, &window, &host});
        layout->addWidget(section.widget());
        window.show();
        auto planning = occurrence("1", "Планёрка", kThursday, QTime(10, 0), 30);
        planning.canEdit = true;
        emit section.panel()->eventOpenRequested(planning);
        QCOMPARE(openCards().size(), 1);
        auto *edit = openCards().first()->findChild<QPushButton *>(QStringLiteral("eventEdit"));
        QVERIFY(edit);
        edit->click();
        QCOMPARE(section.forms().size(), 1);
        QVERIFY(section.forms().first()->isEditing());
        QCOMPARE(section.forms().first()->original(), planning);
        section.resetAccount(true);
        QTRY_COMPARE(section.forms().size(), 0);
        QTRY_COMPARE(openCards().size(), 0);
    }

    void meetingFromAChatOpensTheFormWithItsPeopleAndChat()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        StubHost host;
        QWidget window;
        auto *layout = new QVBoxLayout(&window);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, &window, &host});
        layout->addWidget(section.widget());
        window.show();
        section.panel()->reload(true);
        const QVector<bx::CalendarSection> calendars{
            {QStringLiteral("s-my"), QStringLiteral("Мой календарь"), QStringLiteral("#9dcf00"), QStringLiteral("user"),
             QStringLiteral("11"), CalendarOwnership::Own, true, true}};
        emit api.calendarsLoaded(api.calendarRequests.last(), calendars);

        // The chat's «Создать встречу» comes as a Navigator target the section claims.
        QVERIFY(!section.open(NavTarget{QStringLiteral("calendar"), QStringLiteral("event"), QStringLiteral("5"), {}}));
        QVERIFY(section.open(NavTarget{QStringLiteral("calendar"), QStringLiteral("meeting"), QStringLiteral("chat91"), {}}));
        QCOMPARE(api.meetingDialogs, QStringList{QStringLiteral("chat91")});
        QVERIFY(section.forms().isEmpty()); // until the domain answers

        ChatMeetingDraft meeting;
        meeting.chatId = QStringLiteral("91");
        meeting.attendees = {{QStringLiteral("11"), QStringLiteral("Анна"), AttendeeStatus::Pending},
                             {QStringLiteral("22"), QStringLiteral("Ирина"), AttendeeStatus::Pending}};
        emit api.chatMeetingPrepared(QStringLiteral("other"), meeting);
        QVERIFY(section.forms().isEmpty());
        emit api.chatMeetingPrepared(api.lastMeeting, meeting);
        QCOMPARE(section.forms().size(), 1);
        auto *form = section.forms().first();
        QVERIFY(!form->isEditing());
        QCOMPARE(form->window()->parentWidget(), &window);
        QCOMPARE(form->attendees()->people().size(), 2);
        QCOMPARE(form->attendees()->people().at(1).id, QStringLiteral("22"));
        const auto draft = form->collect();
        QCOMPARE(draft.chatId, QStringLiteral("91"));
        QCOMPARE(draft.attendeeCodes, (QStringList{QStringLiteral("U11"), QStringLiteral("U22")}));
        QCOMPARE(draft.sectionId, QStringLiteral("s-my"));
        QCOMPARE(draft.start, section.panel()->nextHour());

        // After the save the calendar shows the meeting's day.
        section.panel()->showDate(QDate(2020, 1, 15));
        form->findChild<QLineEdit *>(QStringLiteral("eventFormName"))->setText(QStringLiteral("Встреча по проекту"));
        form->findChild<QPushButton *>(QStringLiteral("eventFormSave"))->click();
        QCOMPARE(api.created.size(), 1);
        QCOMPARE(api.created.first().chatId, QStringLiteral("91"));
        emit api.actionFinished(api.lastCreate, CalendarAction::Create);
        QVERIFY(section.panel()->period().contains(draft.start.date()));
        QTRY_COMPARE(section.forms().size(), 0);

        // A failed preparation is a status, no form.
        QSignalSpy status(&section, &ui::Section::statusChanged);
        QVERIFY(section.open(NavTarget{QStringLiteral("calendar"), QStringLiteral("meeting"), QStringLiteral("chat92"), {}}));
        emit api.loadFailed(api.lastMeeting, QStringLiteral("нет доступа к чату"));
        QVERIFY(section.forms().isEmpty());
        QCOMPARE(status.last().first().toString(), QStringLiteral("Не удалось подготовить встречу: нет доступа к чату"));
    }

    // With BX_SHOT_DIR set, saves the demo views (DemoCalendar, a fixed Thursday): calendar-week.png,
    // calendar-day.png, calendar-month.png and calendar-list.png.
    void grabsTheDemoWeek()
    {
        const auto dir = qEnvironmentVariable("BX_SHOT_DIR");
        if (dir.isEmpty())
            QSKIP("BX_SHOT_DIR is not set");
        QDir().mkpath(dir);
        const QVector<Person> demoPeople{{QStringLiteral("1"), QStringLiteral("Алексей Морозов"), {}, {}},
                                         {QStringLiteral("2"), QStringLiteral("Мария Соколова"), {}, {}},
                                         {QStringLiteral("3"), QStringLiteral("Илья Петров"), {}, {}}};
        DemoCalendar api(kThursday, demoPeople);
        ui::CalendarPanel panel(&api, testCulture(), nullptr, fixedClock(QTime(11, 20)));
        panel.setStyleSheet(workspace::styleSheet());
        panel.resize(1180, 760);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.reload();
        QTRY_VERIFY(!panel.events().isEmpty());
        QTest::qWait(100);
        QVERIFY(panel.grab().save(QStringLiteral("%1/calendar-week.png").arg(dir)));
        named<QAbstractButton>(&panel, QStringLiteral("День"))->click();
        QTRY_VERIFY(!panel.events().isEmpty());
        QTest::qWait(100);
        QVERIFY(panel.grab().save(QStringLiteral("%1/calendar-day.png").arg(dir)));
        named<QAbstractButton>(&panel, QStringLiteral("Месяц"))->click();
        QTRY_VERIFY(!panel.events().isEmpty());
        QTest::qWait(100);
        QVERIFY(panel.grab().save(QStringLiteral("%1/calendar-month.png").arg(dir)));
        named<QAbstractButton>(&panel, QStringLiteral("Список"))->click();
        QTRY_VERIFY(!panel.events().isEmpty());
        QTest::qWait(100);
        QVERIFY(panel.grab().save(QStringLiteral("%1/calendar-list.png").arg(dir)));
    }
};

QTEST_MAIN(UiCalendarTest)
#include "tst_ui_calendar.moc"
