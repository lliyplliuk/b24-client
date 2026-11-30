#include "core/demo_backend.h"
#include "ui/calendar/event_card.h"
#include "ui/calendar/event_text.h"
#include "ui/navigator.h"

#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

using namespace bx;
using namespace bx::ui;

Q_DECLARE_METATYPE(bx::RecurrenceRule)

namespace {

// Records the answers and lets the test finish or fail them.
class StubCalendar final : public CalendarApi {
public:
    QString requestCalendars() override { return nextRequestId(); }
    QString requestEvents(const CalendarRange &range) override
    {
        lastRange = range;
        return lastRead = nextRequestId();
    }
    QString respondToInvitation(const CalendarEvent &event, AttendeeStatus reply, RecurrenceScope scope) override
    {
        answers.append({event.id, reply, scope});
        return lastId = nextRequestId();
    }
    QString createEvent(const CalendarEvent &) override { return nextRequestId(); }
    QString updateEvent(const CalendarEvent &, const CalendarEvent &, RecurrenceScope) override { return nextRequestId(); }
    QString deleteEvent(const CalendarEvent &event, RecurrenceScope scope) override
    {
        deletes.append({event.id, scope});
        return lastDelete = nextRequestId();
    }
    QString moveEvent(const CalendarEvent &, const QDateTime &, const QDateTime &, RecurrenceScope) override
    {
        return nextRequestId();
    }
    QString setCalendarVisible(const QString &, bool) override { return nextRequestId(); }
    QString trackUserCalendars(const QString &) override { return nextRequestId(); }
    QString untrackCalendar(const QString &) override { return nextRequestId(); }

    struct Delete {
        QString eventId;
        RecurrenceScope scope;
    };
    QVector<Delete> deletes;
    QString lastDelete;

    struct Answer {
        QString eventId;
        AttendeeStatus reply;
        RecurrenceScope scope;
    };
    QVector<Answer> answers;
    QString lastId;
    QString lastRead;
    CalendarRange lastRange;
};

CalendarEvent invitation()
{
    CalendarEvent event;
    event.id = QStringLiteral("7");
    event.name = QStringLiteral("Планёрка");
    event.start = QDateTime(QDate(2026, 11, 30), QTime(10, 0), QTimeZone("Europe/Moscow"));
    event.end = event.start.addSecs(3600);
    event.timeZone = QStringLiteral("Europe/Moscow");
    event.isMeeting = true;
    event.myStatus = AttendeeStatus::Pending;
    event.organizerId = QStringLiteral("2");
    event.attendees = {{QStringLiteral("2"), QStringLiteral("Ирина"), AttendeeStatus::Host},
                       {QStringLiteral("1"), QStringLiteral("Вы"), AttendeeStatus::Pending},
                       {QStringLiteral("3"), QStringLiteral("Олег"), AttendeeStatus::Declined},
                       {QStringLiteral("4"), QStringLiteral("Пётр"), AttendeeStatus::Unknown}};
    return event;
}

QPushButton *find(QWidget &card, const char *name)
{
    return card.findChild<QPushButton *>(QString::fromLatin1(name));
}

RecurrenceRule weekly(int interval, QVector<WeekdayOccurrence> days)
{
    RecurrenceRule rule;
    rule.frequency = RecurrenceFrequency::Weekly;
    rule.interval = interval;
    rule.byDay = std::move(days);
    return rule;
}

} // namespace

class TstEventCard : public QObject {
    Q_OBJECT
private slots:
    void recurrenceText_data()
    {
        QTest::addColumn<RecurrenceRule>("rule");
        QTest::addColumn<QString>("text");
        const QVector<WeekdayOccurrence> workdays{{Qt::Monday}, {Qt::Tuesday}, {Qt::Wednesday}, {Qt::Thursday}, {Qt::Friday}};
        auto untilDec = weekly(1, workdays);
        untilDec.until = QDateTime(QDate(2026, 12, 31), QTime(0, 0));
        RecurrenceRule daily;
        daily.frequency = RecurrenceFrequency::Daily;
        auto every3 = daily;
        every3.interval = 3;
        RecurrenceRule monthly;
        monthly.frequency = RecurrenceFrequency::Monthly;
        monthly.byDay = {{Qt::Friday, -1}};
        auto counted = daily;
        counted.count = 5;
        QTest::newRow("second monday") << weekly(2, {{Qt::Monday}}) << QStringLiteral("каждый второй понедельник");
        QTest::newRow("second wednesday") << weekly(2, {{Qt::Wednesday}}) << QStringLiteral("каждую вторую среду");
        QTest::newRow("weekdays until") << untilDec << QStringLiteral("по будням до 31.12");
        QTest::newRow("weekend") << weekly(1, {{Qt::Saturday}, {Qt::Sunday}}) << QStringLiteral("по выходным");
        QTest::newRow("some days") << weekly(1, {{Qt::Monday}, {Qt::Wednesday}, {Qt::Friday}})
                                   << QStringLiteral("по понедельникам, средам и пятницам");
        QTest::newRow("daily") << daily << QStringLiteral("каждый день");
        QTest::newRow("every 3 days") << every3 << QStringLiteral("каждые 3 дня");
        auto monthlyAt = [&](Qt::DayOfWeek day, int ordinal) {
            RecurrenceRule rule;
            rule.frequency = RecurrenceFrequency::Monthly;
            rule.byDay = {{day, ordinal}};
            return rule;
        };
        QTest::newRow("first monday") << monthlyAt(Qt::Monday, 1) << QStringLiteral("в первый понедельник месяца");
        QTest::newRow("second wednesday of month") << monthlyAt(Qt::Wednesday, 2) << QStringLiteral("во вторую среду месяца");
        QTest::newRow("penultimate tuesday") << monthlyAt(Qt::Tuesday, -2) << QStringLiteral("в предпоследний вторник месяца");
        QTest::newRow("third from end") << monthlyAt(Qt::Monday, -3) << QStringLiteral("в третий с конца понедельник месяца");
        QTest::newRow("last friday") << monthly << QStringLiteral("в последнюю пятницу месяца");
        QTest::newRow("count") << counted << QStringLiteral("каждый день, 5 раз");
    }
    void recurrenceText()
    {
        QFETCH(RecurrenceRule, rule);
        QFETCH(QString, text);
        QCOMPARE(event_text::recurrence(rule, QDate(2026, 11, 30)), text);
    }

    void recurrenceUntilOtherYearKeepsYear()
    {
        auto rule = weekly(1, {{Qt::Monday}});
        rule.until = QDateTime(QDate(2027, 3, 1), QTime(0, 0));
        QCOMPARE(event_text::recurrence(rule, QDate(2026, 11, 30)), QStringLiteral("каждый понедельник до 01.03.2027"));
    }

    void recurrenceUntilIsShownInLocalZone()
    {
        auto rule = weekly(1, {{Qt::Monday}});
        rule.until = QDateTime(QDate(2026, 12, 31), QTime(21, 30), QTimeZone::utc());
        QCOMPARE(event_text::recurrence(rule, QDate(2026, 11, 30), QTimeZone("Europe/Moscow")),
                 QStringLiteral("каждый понедельник до 01.01.2027"));
        QCOMPARE(event_text::recurrence(rule, QDate(2026, 11, 30), QTimeZone::utc()),
                 QStringLiteral("каждый понедельник до 31.12"));
    }

    void whenText()
    {
        const QTimeZone moscow("Europe/Moscow");
        const QTimeZone utc = QTimeZone::utc();
        auto event = invitation();
        QCOMPARE(event_text::when(event, moscow), QStringLiteral("30 ноября 2026, 10:00–11:00")); // same zone, no suffix
        QCOMPARE(event_text::when(event, utc), QStringLiteral("30 ноября 2026, 07:00–08:00 (Europe/Moscow)"));
        event.timeZone.clear(); // unknown zone: the QDateTime as it is
        QCOMPARE(event_text::when(event, utc), QStringLiteral("30 ноября 2026, 10:00–11:00"));
        event = invitation();
        event.allDay = true;
        event.start = QDateTime(QDate(2026, 11, 30), QTime(0, 0));
        event.end = QDateTime(QDate(2026, 12, 2), QTime(0, 0));
        QCOMPARE(event_text::when(event, utc), QStringLiteral("30 ноября 2026 – 2 декабря 2026, весь день"));
        event.end = event.start;
        QCOMPARE(event_text::when(event, utc), QStringLiteral("30 ноября 2026, весь день"));
    }

    void reminderText()
    {
        CalendarReminder minutes;
        minutes.count = 15;
        QCOMPARE(event_text::reminder(minutes), QStringLiteral("за 15 минут"));
        CalendarReminder before;
        before.kind = CalendarReminder::Kind::DayBefore;
        before.time = QTime(18, 0);
        QCOMPARE(event_text::reminder(before), QStringLiteral("накануне в 18:00"));
    }

    void attendeesAreGroupedByStatus()
    {
        const auto groups = event_text::groupAttendees(invitation().attendees);
        QCOMPARE(groups.size(), 3);
        QCOMPARE(groups[0].title, QStringLiteral("Идут"));
        QCOMPARE(groups[0].people.size(), 1); // the organizer
        QCOMPARE(groups[1].title, QStringLiteral("Не идут"));
        QCOMPARE(groups[2].title, QStringLiteral("Не ответили"));
        QCOMPARE(groups[2].people.size(), 2); // Q and an unknown code
        QVector<CalendarAttendee> onlyAnswered{{QStringLiteral("1"), QStringLiteral("А"), AttendeeStatus::Accepted}};
        QCOMPARE(event_text::groupAttendees(onlyAnswered).size(), 1); // empty groups are skipped
    }

    void cardShowsAttendeeGroups()
    {
        StubCalendar api;
        EventCard card(invitation(), api, nullptr);
        QCOMPARE(card.findChildren<QLabel *>(QStringLiteral("eventAttendeeGroup")).size(), 3);
        QCOMPARE(card.findChildren<QWidget *>(QStringLiteral("eventAttendee")).size(), 4);
    }

    void replyGoesToApiAndButtonsRefresh()
    {
        StubCalendar api;
        EventCard card(invitation(), api, nullptr);
        QVERIFY(find(card, "eventAccept")->isEnabled());
        QVERIFY(find(card, "eventMaybe")->isEnabled()); // Q is also "no answer": always available
        QTest::mouseClick(find(card, "eventAccept"), Qt::LeftButton);
        QCOMPARE(api.answers.size(), 1);
        QCOMPARE(api.answers[0].reply, AttendeeStatus::Accepted);
        QCOMPARE(api.answers[0].scope, RecurrenceScope::This);
        QCOMPARE(api.answers[0].eventId, QStringLiteral("7"));
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventStatus")) != nullptr); // sending
        QCOMPARE(card.findChildren<QPushButton *>(QStringLiteral("eventAccept")).size(), 0);
        emit api.actionFinished(api.lastId, CalendarAction::RespondToInvitation);
        QTRY_VERIFY(find(card, "eventMaybe") && find(card, "eventMaybe")->isEnabled());
        QTRY_VERIFY(!find(card, "eventAccept")->isEnabled());
        QVERIFY(find(card, "eventMaybe")->isEnabled());
        QCOMPARE(card.event().myStatus, AttendeeStatus::Accepted);
    }

    void recurringReplyAsksScope()
    {
        for (const auto scope : {RecurrenceScope::This, RecurrenceScope::All}) {
            StubCalendar api;
            auto event = invitation();
            event.recurrence = weekly(1, {{Qt::Monday}});
            EventCard card(event, api, nullptr);
            QTest::mouseClick(find(card, "eventDecline"), Qt::LeftButton);
            QCOMPARE(api.answers.size(), 0); // the choice comes first
            auto *choice = find(card, scope == RecurrenceScope::This ? "eventScopeThis" : "eventScopeAll");
            QVERIFY(choice);
            QTest::mouseClick(choice, Qt::LeftButton);
            QCOMPARE(api.answers.size(), 1);
            QCOMPARE(api.answers[0].reply, AttendeeStatus::Declined);
            QCOMPARE(api.answers[0].scope, scope);
        }
    }

    void errorBringsButtonsBackWithRetry()
    {
        StubCalendar api;
        EventCard card(invitation(), api, nullptr);
        QTest::mouseClick(find(card, "eventAccept"), Qt::LeftButton);
        emit api.actionFailed(api.lastId, CalendarAction::RespondToInvitation, QStringLiteral("Нет связи"));
        QTRY_VERIFY(find(card, "eventRetry") != nullptr);
        QVERIFY(find(card, "eventDecline")->isEnabled());
        QCOMPARE(card.findChild<QLabel *>(QStringLiteral("eventStatus"))->text(), QStringLiteral("Нет связи"));
        QTest::mouseClick(find(card, "eventRetry"), Qt::LeftButton);
        QCOMPARE(api.answers.size(), 2);
        QCOMPARE(api.answers[1].reply, AttendeeStatus::Accepted);
    }

    void answersOfOtherRequestsAreIgnored()
    {
        StubCalendar api;
        EventCard card(invitation(), api, nullptr);
        QTest::mouseClick(find(card, "eventAccept"), Qt::LeftButton);
        emit api.actionFailed(QStringLiteral("other"), CalendarAction::RespondToInvitation, QStringLiteral("x"));
        QVERIFY(find(card, "eventRetry") == nullptr);
    }

    void notInvitedSeesNoReplyButtons()
    {
        StubCalendar api;
        for (const auto status : {AttendeeStatus::Host, AttendeeStatus::Unknown}) {
            auto event = invitation();
            event.myStatus = status;
            EventCard card(event, api, nullptr);
            QVERIFY(find(card, "eventAccept") == nullptr);
            QVERIFY(find(card, "eventDecline") == nullptr);
            QVERIFY(find(card, "eventMaybe") == nullptr);
        }
        auto plain = invitation();
        plain.isMeeting = false;
        EventCard card(plain, api, nullptr);
        QVERIFY(find(card, "eventAccept") == nullptr);
    }

    void editIsOfferedOnlyToWhoMayChangeTheEvent()
    {
        StubCalendar api;
        {
            EventCard guest(invitation(), api, nullptr); // an invitation: the attendee's copy, not editable
            QVERIFY(!find(guest, "eventEdit"));
        }
        auto mine = invitation();
        mine.canEdit = true;
        mine.myStatus = AttendeeStatus::Host;
        EventCard card(mine, api, nullptr);
        QSignalSpy edit(&card, &EventCard::editRequested);
        auto *button = find(card, "eventEdit");
        QVERIFY(button);
        button->click();
        QCOMPARE(edit.size(), 1);
        QCOMPARE(edit.first().first().value<CalendarEvent>().id, mine.id);

        // A deleted event offers nothing to change.
        emit api.eventsRemoved({mine.identityKey()});
        QVERIFY(!find(card, "eventEdit"));
    }

    void openChatCallsNavigator()
    {
        StubCalendar api;
        NavTarget opened;
        Navigator navigator([](const QString &) -> Section * { return nullptr; }, {});
        navigator.addHandler(QStringLiteral("chats"), QStringLiteral("chat"), [&](const NavTarget &target, const Navigator::Context &) {
            opened = target;
            return true;
        });
        auto event = invitation();
        EventCard without(event, api, &navigator);
        QVERIFY(find(without, "eventOpenChat") == nullptr); // no chat id
        event.chatId = QStringLiteral("chat42");
        EventCard card(event, api, &navigator);
        QTest::mouseClick(find(card, "eventOpenChat"), Qt::LeftButton);
        QCOMPARE(opened.sectionId, QStringLiteral("chats"));
        QCOMPARE(opened.entityId, QStringLiteral("chat42"));
    }

    void refreshesWhenEventChanges()
    {
        StubCalendar api;
        auto event = invitation();
        EventCard card(event, api, nullptr);
        card.show();
        emit api.eventsChanged(); // the card reads its own days again
        const CalendarRange day{event.start.date(), event.start.date().addDays(1)};
        auto changed = event;
        changed.name = QStringLiteral("Планёрка (перенос в 205)");
        changed.myStatus = AttendeeStatus::Accepted;
        emit api.eventsLoaded(QStringLiteral("x"), day, {changed});
        QCOMPARE(card.findChild<QLabel *>(QStringLiteral("eventTitle"))->text(), changed.name);
        QVERIFY(!find(card, "eventAccept")->isEnabled());
        QVERIFY(find(card, "eventDecline")->isEnabled());
        // A range that does not cover the event changes nothing.
        emit api.eventsLoaded(QStringLiteral("y"), {QDate(2026, 12, 20), QDate(2026, 12, 27)}, {});
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventDeleted")) == nullptr);
    }

    void deletedEventDisablesActions()
    {
        StubCalendar api;
        auto event = invitation();
        event.chatId = QStringLiteral("c1");
        event.videoCallUrl = QUrl(QStringLiteral("https://portal.example/v"));
        Navigator navigator([](const QString &) -> Section * { return nullptr; }, {});
        EventCard card(event, api, &navigator);
        emit api.eventsRemoved({QStringLiteral("other")});
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventDeleted")) == nullptr);
        emit api.eventsRemoved({event.identityKey()});
        auto *gone = card.findChild<QLabel *>(QStringLiteral("eventDeleted"));
        QVERIFY(gone);
        QCOMPARE(gone->text(), QStringLiteral("Событие удалено"));
        QVERIFY(find(card, "eventAccept") == nullptr);
        QVERIFY(!find(card, "eventJoin")->isEnabled());
        QVERIFY(!find(card, "eventOpenChat")->isEnabled());
    }

    void movedFarAwayKeepsDataAndShowsNote()
    {
        StubCalendar api;
        auto event = invitation();
        EventCard card(event, api, nullptr);
        card.show();
        emit api.eventsChanged();
        QCOMPARE(api.lastRange.from, event.start.date()); // only the days the card shows
        emit api.eventsLoaded(api.lastRead, api.lastRange, {}); // gone from those days
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventDeleted")) == nullptr);
        auto *note = card.findChild<QLabel *>(QStringLiteral("eventStale"));
        QVERIFY(note);
        QCOMPARE(note->text(), QStringLiteral("Событие изменено — откройте его заново из календаря"));
        QCOMPARE(card.findChild<QLabel *>(QStringLiteral("eventTitle"))->text(), event.name); // last known data
        // A view's range without it says nothing.
        EventCard other(event, api, nullptr);
        emit api.eventsLoaded(QStringLiteral("view"), {event.start.date(), event.start.date().addDays(1)}, {});
        QVERIFY(other.findChild<QLabel *>(QStringLiteral("eventStale")) == nullptr);
    }

    void movedNonRecurringEventShowsNewTime()
    {
        StubCalendar api;
        auto event = invitation();
        EventCard card(event, api, nullptr);
        card.show();
        emit api.eventsChanged();
        auto moved = event;
        moved.start = moved.start.addDays(20); // far outside the days it had
        moved.end = moved.end.addDays(20);
        emit api.eventsLoaded(api.lastRead, api.lastRange, {moved});
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventDeleted")) == nullptr);
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventWhen"))->text().startsWith(QStringLiteral("20 декабря")));
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventStale")) == nullptr);
        QVERIFY(find(card, "eventAccept") != nullptr);
    }

    void movedInstanceOfSeriesIsFollowed()
    {
        StubCalendar api;
        auto event = invitation();
        event.recurrence = weekly(1, {{Qt::Monday}});
        EventCard card(event, api, nullptr);
        card.show();
        emit api.eventsChanged();
        auto moved = event;
        moved.originalStart = event.start;
        moved.start = event.start.addDays(2);
        moved.end = event.end.addDays(2);
        auto next = event; // the next Monday is another instance and must not be taken for the card's
        next.start = event.start.addDays(7);
        next.end = event.end.addDays(7);
        emit api.eventsLoaded(api.lastRead, api.lastRange, {next, moved});
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventDeleted")) == nullptr);
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventWhen"))->text().startsWith(QStringLiteral("2 декабря")));
        // Moved a second time: the identity still holds.
        auto again = moved;
        again.start = moved.start.addDays(1);
        again.end = moved.end.addDays(1);
        emit api.eventsLoaded(QStringLiteral("view"), api.lastRange, {again});
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventWhen"))->text().startsWith(QStringLiteral("3 декабря")));
        // A view's range without it does not delete the card.
        emit api.eventsLoaded(QStringLiteral("view"), api.lastRange, {});
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventDeleted")) == nullptr);
    }

    void organizerIsResolvedThroughPeopleDirectory()
    {
        StubCalendar api;
        DemoBackend backend;
        auto event = invitation();
        event.organizerId = QStringLiteral("99"); // not among the attendees
        QSignalSpy asked(&backend, &Backend::failed); // DemoBackend has no profiles: each request fails
        EventCard card(event, api, nullptr, &backend);
        card.show();
        emit api.eventsLoaded(QStringLiteral("v"), {event.start.date(), event.start.date().addDays(1)}, {event});
        QCOMPARE(asked.count(), 1); // asked once, not on every rebuild
        auto *label = card.findChild<QLabel *>(QStringLiteral("eventOrganizer"));
        QVERIFY(label);
        emit backend.personLoaded(Person{QStringLiteral("5"), QStringLiteral("Не тот"), {}, {}});
        QVERIFY(label->text() != QStringLiteral("Не тот"));
        emit backend.personLoaded(Person{QStringLiteral("99"), QStringLiteral("Мария Петрова"), {}, {}});
        QCOMPARE(label->text(), QStringLiteral("Мария Петрова"));
    }

    void copyOfAnotherCalendarDoesNotReplaceMine()
    {
        StubCalendar api;
        auto mine = invitation();
        EventCard card(mine, api, nullptr);
        auto organizersCopy = mine; // same series, the organizer's own row
        organizersCopy.id = QStringLiteral("70");
        organizersCopy.parentId = mine.id;
        organizersCopy.sectionId = QStringLiteral("tracked");
        organizersCopy.name = QStringLiteral("Копия организатора");
        organizersCopy.myStatus = AttendeeStatus::Host;
        QCOMPARE(organizersCopy.identityKey(), mine.identityKey());
        emit api.eventsLoaded(QStringLiteral("view"), {mine.start.date(), mine.start.date().addDays(1)}, {organizersCopy});
        QCOMPARE(card.findChild<QLabel *>(QStringLiteral("eventTitle"))->text(), mine.name);
        QVERIFY(find(card, "eventAccept") != nullptr);
    }

    void staleCardCannotReply()
    {
        StubCalendar api;
        auto event = invitation();
        EventCard card(event, api, nullptr);
        card.show();
        emit api.eventsChanged();
        emit api.eventsLoaded(api.lastRead, api.lastRange, {});
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventStale")) != nullptr);
        QVERIFY(find(card, "eventAccept") != nullptr);
        QVERIFY(!find(card, "eventAccept")->isEnabled());
        QVERIFY(!find(card, "eventDecline")->isEnabled());
        QVERIFY(!find(card, "eventMaybe")->isEnabled());
        // It does not read again on every change, and a hidden card does not read at all.
        const auto last = api.lastRead;
        emit api.eventsChanged();
        QCOMPARE(api.lastRead, last);
        StubCalendar quiet;
        EventCard hidden(event, quiet, nullptr);
        emit quiet.eventsChanged();
        QVERIFY(quiet.lastRead.isEmpty());
    }

    void retryThatFailsAgainKeepsRetry()
    {
        StubCalendar api;
        EventCard card(invitation(), api, nullptr);
        QTest::mouseClick(find(card, "eventAccept"), Qt::LeftButton);
        emit api.actionFailed(api.lastId, CalendarAction::RespondToInvitation, QStringLiteral("Нет связи"));
        QTRY_VERIFY(find(card, "eventRetry") != nullptr);
        QTest::mouseClick(find(card, "eventRetry"), Qt::LeftButton);
        QCOMPARE(api.answers.size(), 2);
        emit api.actionFailed(api.lastId, CalendarAction::RespondToInvitation, QStringLiteral("Снова нет связи"));
        QTRY_VERIFY(find(card, "eventRetry") != nullptr);
        QCOMPARE(card.findChild<QLabel *>(QStringLiteral("eventStatus"))->text(), QStringLiteral("Снова нет связи"));
        QVERIFY(find(card, "eventDecline")->isEnabled());
        QTest::mouseClick(find(card, "eventRetry"), Qt::LeftButton);
        QCOMPARE(api.answers.size(), 3);
        QCOMPARE(api.answers[2].reply, AttendeeStatus::Accepted);
    }

    void eventsChangedWhileSendingKeepsTheAnswerPending()
    {
        StubCalendar api;
        auto event = invitation();
        EventCard card(event, api, nullptr);
        card.show();
        QTest::mouseClick(find(card, "eventAccept"), Qt::LeftButton);
        emit api.eventsChanged();
        emit api.eventsLoaded(api.lastRead, api.lastRange, {event});
        QCOMPARE(api.answers.size(), 1);
        QCOMPARE(card.findChild<QLabel *>(QStringLiteral("eventStatus"))->text(), QStringLiteral("Отправляется…"));
        QVERIFY(find(card, "eventAccept") == nullptr);
        emit api.actionFinished(api.lastId, CalendarAction::RespondToInvitation);
        QTRY_VERIFY(find(card, "eventAccept") && !find(card, "eventAccept")->isEnabled());
    }

    void deletingASingleEventAsksToConfirm()
    {
        StubCalendar api;
        auto event = invitation();
        event.canEdit = true;
        EventCard card(event, api, nullptr);
        card.show();
        QVERIFY(find(card, "eventDeleteScopeConfirm") == nullptr);
        QTest::mouseClick(find(card, "eventDelete"), Qt::LeftButton);
        QVERIFY(find(card, "eventDeleteScopeConfirm") != nullptr);
        QVERIFY(find(card, "eventDeleteScopeThis") == nullptr); // nothing to choose for a single event
        QVERIFY(api.deletes.isEmpty());

        // «Отмена» puts the card back; the next «Удалить» asks again.
        QTest::mouseClick(find(card, "eventDeleteScopeCancel"), Qt::LeftButton);
        QVERIFY(find(card, "eventDeleteScopeConfirm") == nullptr);
        QVERIFY(api.deletes.isEmpty());
        QTest::mouseClick(find(card, "eventDelete"), Qt::LeftButton);
        QTest::mouseClick(find(card, "eventDeleteScopeConfirm"), Qt::LeftButton);
        QCOMPARE(api.deletes.size(), 1);
        QCOMPARE(api.deletes.first().eventId, event.id);
        QCOMPARE(api.deletes.first().scope, RecurrenceScope::This);
        QCOMPARE(card.findChild<QLabel *>(QStringLiteral("eventDeleteStatus"))->text(), QStringLiteral("Удаляется…"));
        QVERIFY(find(card, "eventDeleteScopeConfirm") == nullptr);

        // Another request's answer is not ours; ours closes the card.
        emit api.actionFinished(QStringLiteral("other"), CalendarAction::Delete);
        QVERIFY(card.isVisible());
        emit api.actionFinished(api.lastDelete, CalendarAction::Delete);
        QVERIFY(!card.isVisible());
    }

    void deletingARecurringEventAsksTheScope_data()
    {
        QTest::addColumn<QString>("choice");
        QTest::addColumn<int>("scope");
        QTest::newRow("this") << QStringLiteral("eventDeleteScopeThis") << int(RecurrenceScope::This);
        QTest::newRow("this and following") << QStringLiteral("eventDeleteScopeFollowing")
                                            << int(RecurrenceScope::ThisAndFollowing);
        QTest::newRow("all") << QStringLiteral("eventDeleteScopeAll") << int(RecurrenceScope::All);
    }

    void deletingARecurringEventAsksTheScope()
    {
        QFETCH(QString, choice);
        QFETCH(int, scope);
        StubCalendar api;
        auto event = invitation();
        event.canEdit = true;
        event.recurrence = weekly(1, {{Qt::Monday}});
        EventCard card(event, api, nullptr);
        card.show();
        QTest::mouseClick(find(card, "eventDelete"), Qt::LeftButton);
        QVERIFY(find(card, "eventDeleteScopeConfirm") == nullptr);
        auto *button = card.findChild<QPushButton *>(choice);
        QVERIFY(button);
        QTest::mouseClick(button, Qt::LeftButton);
        QCOMPARE(api.deletes.size(), 1);
        QCOMPARE(int(api.deletes.first().scope), scope);
    }

    void aFailedDeletionShowsTheReasonAndAsksAgain()
    {
        StubCalendar api;
        auto event = invitation();
        event.canEdit = true;
        EventCard card(event, api, nullptr);
        card.show();
        QTest::mouseClick(find(card, "eventDelete"), Qt::LeftButton);
        QTest::mouseClick(find(card, "eventDeleteScopeConfirm"), Qt::LeftButton);
        emit api.actionFailed(api.lastDelete, CalendarAction::Delete, QStringLiteral("Нет прав"));
        QVERIFY(card.isVisible());
        QCOMPARE(card.findChild<QLabel *>(QStringLiteral("eventDeleteStatus"))->text(), QStringLiteral("Нет прав"));
        QVERIFY(find(card, "eventDeleteScopeConfirm") != nullptr);
        QTest::mouseClick(find(card, "eventDeleteScopeConfirm"), Qt::LeftButton);
        QCOMPARE(api.deletes.size(), 2);
        // The answer to an invitation is not mixed up with the deletion.
        QVERIFY(api.answers.isEmpty());
    }

    void noDeletionForWhoCannotChangeTheEvent()
    {
        StubCalendar api;
        EventCard card(invitation(), api, nullptr); // canEdit false
        QVERIFY(find(card, "eventDelete") == nullptr);
    }

    void joinOpensVideoCallLink()
    {
        StubCalendar api;
        auto event = invitation();
        event.videoCallUrl = QUrl(QStringLiteral("https://portal.example/video/1"));
        EventCard card(event, api, nullptr);
        QUrl opened;
        card.setLinkOpener([&](const QUrl &url) { opened = url; });
        QTest::mouseClick(find(card, "eventJoin"), Qt::LeftButton);
        QCOMPARE(opened, event.videoCallUrl);
        event.videoCallUrl = QUrl(QStringLiteral("javascript:alert(1)"));
        EventCard unsafe(event, api, nullptr);
        QVERIFY(find(unsafe, "eventJoin") == nullptr);
    }

    // Every part of a full event shows: the private mark, the room, the description, reminders, files
    // (a web link opens, a local one is plain text); an organizer not among the attendees is asked for
    // and shown by name, or by id when the profile is closed.
    void showsEveryPartOfAFullEvent()
    {
        StubCalendar api;
        auto event = invitation();
        event.isPrivate = true;
        event.location = QStringLiteral("Переговорная у окна");
        event.locationId = QStringLiteral("calendar_77");
        event.description = QStringLiteral("[b]Повестка[/b]");
        event.reminders = {{CalendarReminder::Kind::Minutes, 15, {}, {}}};
        event.attachments = {{QStringLiteral("1"), QStringLiteral("план.pdf"), QUrl(QStringLiteral("https://portal.example/план.pdf"))},
                             {QStringLiteral("2"), QStringLiteral("local.txt"), QUrl(QStringLiteral("file:///tmp/local.txt"))}};
        event.organizerId = QStringLiteral("9");
        DemoBackend backend;
        EventCard card(event, api, nullptr, &backend);
        QList<QUrl> opened;
        card.setLinkOpener([&](const QUrl &url) { opened.append(url); }); // never the real browser
        card.show();
        QVERIFY(card.findChild<QLabel *>(QStringLiteral("eventMarks"))->text().contains(QStringLiteral("Личное")));
        QCOMPARE(card.findChild<QLabel *>(QStringLiteral("eventLocation"))->text(), event.location);
        QVERIFY(card.findChild<QWidget *>(QStringLiteral("eventDescription")));
        QVERIFY(!card.findChild<QLabel *>(QStringLiteral("eventReminders"))->text().isEmpty());
        auto *files = card.findChild<QLabel *>(QStringLiteral("eventAttachments"));
        QVERIFY(files->text().contains(QStringLiteral("<a href=")));
        QVERIFY(files->text().contains(QStringLiteral("local.txt")));
        emit files->linkActivated(QStringLiteral("https://portal.example/план.pdf"));
        QCOMPARE(opened.size(), 1);

        Person organizer;
        organizer.id = QStringLiteral("9");
        organizer.name = QStringLiteral("Анна Смит");
        emit backend.personLoaded(organizer);
        QTRY_VERIFY(!card.findChildren<QLabel *>().isEmpty());
        bool named = false;
        for (auto *label : card.findChildren<QLabel *>())
            named |= label->text() == QStringLiteral("Анна Смит");
        QVERIFY(named);

        // The profile is closed: the id stands for the organizer.
        auto other = event;
        other.organizerId = QStringLiteral("10");
        EventCard closed(other, api, nullptr, &backend);
        emit backend.failed(operationKey(OperationKind::Person, QStringLiteral("10")), QStringLiteral("Профиль недоступен"));
        bool byId = false;
        for (auto *label : closed.findChildren<QLabel *>())
            byId |= label->text() == QStringLiteral("10");
        QVERIFY(byId);
        // Without a backend the id is all there is.
        EventCard bare(other, api, nullptr);
        bool bareId = false;
        for (auto *label : bare.findChildren<QLabel *>())
            bareId |= label->text() == QStringLiteral("10");
        QVERIFY(bareId);
    }
};

QTEST_MAIN(TstEventCard)
#include "tst_ui_calendar_event_card.moc"
