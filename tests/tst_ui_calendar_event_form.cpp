#include "core/calendar/calendar_refusal.h"
#include "core/tunables.h"
#include "ui/calendar/busy_planner.h"
#include "ui/calendar/event_form.h"
#include "ui/calendar/event_text.h"
#include "ui/calendar/recurrence_editor.h"
#include "ui/calendar/recurrence_scope_choice.h"
#include "ui/entity_picker.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDateEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTest>
#include <QTimeEdit>

using namespace bx;
using namespace bx::ui;

namespace {

const QString kMoscow = QStringLiteral("Europe/Moscow");
const QString kYekaterinburg = QStringLiteral("Asia/Yekaterinburg");
const QDate kTuesday(2026, 11, 24);

// Records what the form sends; the test answers.
class StubCalendar final : public CalendarApi {
public:
    QString requestCalendars() override { return nextRequestId(); }
    QString requestEvents(const CalendarRange &) override { return nextRequestId(); }
    QString respondToInvitation(const CalendarEvent &, AttendeeStatus, RecurrenceScope) override { return nextRequestId(); }
    QString createEvent(const CalendarEvent &draft) override
    {
        created.append(draft);
        return lastId = nextRequestId();
    }
    QString updateEvent(const CalendarEvent &occurrence, const CalendarEvent &changed, RecurrenceScope scope) override
    {
        updates.append({occurrence, changed, scope});
        return lastId = nextRequestId();
    }
    QString deleteEvent(const CalendarEvent &, RecurrenceScope) override { return nextRequestId(); }
    QString moveEvent(const CalendarEvent &, const QDateTime &, const QDateTime &, RecurrenceScope) override
    {
        return nextRequestId();
    }
    QString setCalendarVisible(const QString &, bool) override { return nextRequestId(); }
    QString trackUserCalendars(const QString &) override { return nextRequestId(); }
    QString untrackCalendar(const QString &) override { return nextRequestId(); }
    QString requestBusy(const CalendarBusyQuery &query) override
    {
        busyQueries.append(query);
        return lastBusyId = nextRequestId();
    }

    struct Update {
        CalendarEvent occurrence;
        CalendarEvent changed;
        RecurrenceScope scope;
    };
    QVector<CalendarEvent> created;
    QVector<Update> updates;
    QString lastId;
    QVector<CalendarBusyQuery> busyQueries;
    QString lastBusyId;
};

QDateTime moscowAt(int hour, int minute = 0, const QDate &day = kTuesday)
{
    return QDateTime(day, QTime(hour, minute), QTimeZone(kMoscow.toUtf8()));
}

// Ирина ("2") is busy from 9:00 to 10:15 on Tuesday; the room is booked 12–13; the working day is 9–19.
CalendarBusy tuesdayBusy()
{
    CalendarBusy busy;
    busy.rows = {{BusyOwner::Person, QStringLiteral("1"), QStringLiteral("Вы"), {}},
                 {BusyOwner::Person, QStringLiteral("2"), QStringLiteral("Ирина"),
                  {{moscowAt(9), moscowAt(10, 15), BusyKind::Busy, QStringLiteral("Звонок")}}},
                 {BusyOwner::Room, roomLocationId(QStringLiteral("s-room")), QStringLiteral("Переговорная «Байкал»"),
                  {{moscowAt(12), moscowAt(13), BusyKind::Busy, {}}}}};
    busy.workDayStart = QTime(9, 0);
    busy.workDayEnd = QTime(19, 0);
    return busy;
}

QVector<bx::CalendarSection> calendars()
{
    return {
        {QStringLiteral("s-my"), QStringLiteral("Мой календарь"), QStringLiteral("#9dcf00"), QStringLiteral("user"),
         QStringLiteral("1"), CalendarOwnership::Own, true, true},
        {QStringLiteral("s-work"), QStringLiteral("Рабочие встречи"), QStringLiteral("#2fc6f6"), QStringLiteral("user"),
         QStringLiteral("1"), CalendarOwnership::Own, true, true},
        {QStringLiteral("s-colleague"), QStringLiteral("Ирина"), QStringLiteral("#f7a700"), QStringLiteral("user"),
         QStringLiteral("2"), CalendarOwnership::Foreign, true, false},
        {QStringLiteral("s-room"), QStringLiteral("Переговорная «Байкал»"), QStringLiteral("#ff5752"),
         QStringLiteral("location"), QStringLiteral("0"), CalendarOwnership::Room, true, false},
    };
}

template<typename Widget>
Widget *child(const QWidget &form, const char *name)
{
    return form.findChild<Widget *>(QString::fromLatin1(name));
}

QPushButton *button(const QWidget &form, const char *name)
{
    return child<QPushButton>(form, name);
}

void choose(QComboBox *box, const QVariant &data)
{
    const int index = box->findData(data);
    QVERIFY(index >= 0);
    box->setCurrentIndex(index);
}

void chooseText(QComboBox *box, const QString &text)
{
    const int index = box->findText(text);
    QVERIFY(index >= 0);
    box->setCurrentIndex(index);
}

CalendarEvent existing()
{
    CalendarEvent event;
    event.id = QStringLiteral("17");
    event.sectionId = QStringLiteral("s-work");
    event.name = QStringLiteral("Планёрка");
    event.start = QDateTime(kTuesday, QTime(10, 0), QTimeZone(kMoscow.toUtf8()));
    event.end = event.start.addSecs(30 * 60);
    event.timeZone = kMoscow;
    event.endTimeZone = kMoscow;
    event.isMeeting = true;
    event.organizerId = QStringLiteral("1");
    event.attendees = {{QStringLiteral("1"), QStringLiteral("Вы"), AttendeeStatus::Host},
                       {QStringLiteral("2"), QStringLiteral("Ирина"), AttendeeStatus::Accepted}};
    event.attendeeCodes = {QStringLiteral("U1"), QStringLiteral("U2"), QStringLiteral("DR12")};
    event.reminders = {{CalendarReminder::Kind::Minutes, 15, {}, {}}};
    event.canEdit = true;
    return event;
}

} // namespace

class TstEventForm : public QObject {
    Q_OBJECT
private slots:
    void newEventLastsFifteenMinutes()
    {
        QCOMPARE(bx::tunables::kNewEventSeconds, 15 * 60);
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        QCOMPARE(EventForm::newDraft(start, false, calendars(), kMoscow).end, start.addSecs(15 * 60));
    }

    void reminderBoundFollowsTheUnit()
    {
        StubCalendar api;
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        EventForm form(api, calendars(), EventForm::newDraft(start, false, calendars(), kMoscow), false);
        auto *count = child<QSpinBox>(form, "eventFormReminderCount");
        auto *unit = child<QComboBox>(form, "eventFormReminderUnit");
        QVERIFY(count && unit);
        choose(unit, int(CalendarReminder::Kind::Minutes));
        QCOMPARE(count->maximum(), 59);
        count->setValue(59);
        choose(unit, int(CalendarReminder::Kind::Hours));
        QCOMPARE(count->maximum(), 23);
        QCOMPARE(count->value(), 23); // clamped to the new bound
        choose(unit, int(CalendarReminder::Kind::Days));
        QCOMPARE(count->maximum(), 30);
    }

    void draftStartsInTheFirstOwnCalendarAndLasts15Minutes()
    {
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        const auto draft = EventForm::newDraft(start, false, calendars(), kMoscow);
        QCOMPARE(draft.start, start);
        QCOMPARE(draft.end, start.addSecs(bx::tunables::kNewEventSeconds));
        QCOMPARE(draft.timeZone, kMoscow);
        QCOMPARE(draft.endTimeZone, kMoscow);
        QCOMPARE(draft.sectionId, QStringLiteral("s-my"));
        QVERIFY(!draft.allDay);

        const auto day = EventForm::newDraft(kTuesday.startOfDay(), true, calendars(), kMoscow);
        QVERIFY(day.allDay);
        QCOMPARE(day.start.date(), kTuesday);
        QCOMPARE(day.end.date(), kTuesday); // one day: the last day is the first

        // Only writable calendars, never a meeting room.
        const auto writable = EventForm::writableCalendars(calendars());
        QCOMPARE(writable.size(), 2);
        QVERIFY(EventForm::newDraft(start, false, {calendars().at(2), calendars().at(3)}, kMoscow).sectionId.isEmpty());
    }

    void filledFormCreatesTheEventWithEveryField()
    {
        StubCalendar api;
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        EventForm form(api, calendars(), EventForm::newDraft(start, false, calendars(), kMoscow), false);
        form.show();
        QCOMPARE(form.windowTitle(), QStringLiteral("Новое событие"));
        QCOMPARE(form.objectName(), QStringLiteral("calendarEventForm")); // the shared dialog frame

        child<QLineEdit>(form, "eventFormName")->setText(QStringLiteral("  Разбор релиза "));
        child<QTimeEdit>(form, "eventFormEndTime")->setTime(QTime(16, 0));
        choose(child<QComboBox>(form, "eventFormCalendar"), QStringLiteral("s-work"));
        auto *color = child<QComboBox>(form, "eventFormColor");
        QCOMPARE(color->currentData().toString(), QString()); // the calendar's colour by default
        color->setCurrentIndex(2);
        const auto chosenColor = color->currentData().toString();
        QVERIFY(!chosenColor.isEmpty());
        form.attendees()->setPeople({{QStringLiteral("2"), QStringLiteral("Ирина"), {}}, {QStringLiteral("3"), QStringLiteral("Олег"), {}}});
        choose(child<QComboBox>(form, "eventFormRoom"), roomLocationId(QStringLiteral("s-room")));
        QVERIFY(!child<QLineEdit>(form, "eventFormLocation")->isEnabled()); // a room is the place

        // Reminders: the user's own "за N минут/часов/дней".
        QVERIFY(child<QLabel>(form, "eventFormNoReminders"));
        child<QSpinBox>(form, "eventFormReminderCount")->setValue(2);
        choose(child<QComboBox>(form, "eventFormReminderUnit"), int(CalendarReminder::Kind::Hours));
        button(form, "eventFormReminderAdd")->click();
        child<QSpinBox>(form, "eventFormReminderCount")->setValue(1);
        choose(child<QComboBox>(form, "eventFormReminderUnit"), int(CalendarReminder::Kind::Days));
        button(form, "eventFormReminderAdd")->click();
        button(form, "eventFormReminderAdd")->click(); // the same one twice is kept once
        QCOMPARE(form.findChildren<QWidget *>(QStringLiteral("eventFormReminder")).size(), 2);

        child<QCheckBox>(form, "eventFormImportant")->setChecked(true);
        child<QCheckBox>(form, "eventFormPrivate")->setChecked(true);
        child<QCheckBox>(form, "eventFormNotify")->setChecked(false);
        child<QCheckBox>(form, "eventFormHideGuests")->setChecked(true);
        child<QCheckBox>(form, "eventFormAllowInvite")->setChecked(true);
        QVERIFY(child<QCheckBox>(form, "eventFormReinvite")->isHidden()); // only for a change

        QCOMPARE(child<QLabel>(form, "eventFormRecurrence")->text(), QStringLiteral("Не повторяется"));
        QVERIFY(button(form, "eventFormRecurrenceEdit")->isEnabled()); // opens the rule editor
        QVERIFY(child<RecurrenceEditor>(form, "eventFormRuleEditor")->isHidden());

        QSignalSpy saved(&form, &EventForm::saved);
        button(form, "eventFormSave")->click();
        QCOMPARE(api.created.size(), 1);
        QVERIFY(api.updates.isEmpty());
        const auto sent = api.created.first();
        QCOMPARE(sent.name, QStringLiteral("Разбор релиза"));
        QCOMPARE(sent.start, start);
        QCOMPARE(sent.end, QDateTime(kTuesday, QTime(16, 0), QTimeZone(kMoscow.toUtf8())));
        QVERIFY(!sent.allDay);
        QCOMPARE(sent.timeZone, kMoscow);
        QCOMPARE(sent.endTimeZone, kMoscow);
        QCOMPARE(sent.sectionId, QStringLiteral("s-work"));
        QCOMPARE(sent.color, chosenColor);
        QCOMPARE(sent.attendees.size(), 2);
        QCOMPARE(sent.attendees.at(0).userId, QStringLiteral("2"));
        QCOMPARE(sent.attendees.at(0).status, AttendeeStatus::Pending);
        QCOMPARE(sent.attendeeCodes, (QStringList{QStringLiteral("U2"), QStringLiteral("U3")}));
        QVERIFY(sent.isMeeting);
        QCOMPARE(sent.locationId, roomLocationId(QStringLiteral("s-room")));
        QCOMPARE(sent.location, QStringLiteral("Переговорная «Байкал»"));
        const QVector<CalendarReminder> reminders{{CalendarReminder::Kind::Hours, 2, {}, {}},
                                                  {CalendarReminder::Kind::Days, 1, {}, {}}};
        QCOMPARE(sent.reminders, reminders);
        QCOMPARE(sent.importance, EventImportance::High);
        QVERIFY(sent.isPrivate);
        QVERIFY(!sent.meeting.notify);
        QVERIFY(sent.meeting.hideGuests);
        QVERIFY(sent.meeting.allowInvite);
        QVERIFY(!sent.meeting.reinvite);

        // Sending: the button waits; the answer closes the form.
        QVERIFY(form.isSaving());
        QVERIFY(!button(form, "eventFormSave")->isEnabled());
        emit api.actionFinished(QStringLiteral("other"), CalendarAction::Create);
        QVERIFY(form.isVisible());
        emit api.actionFinished(api.lastId, CalendarAction::Create);
        QCOMPARE(saved.size(), 1);
        QVERIFY(!form.isVisible());
        QCOMPARE(form.result(), int(QDialog::Accepted));
    }

    void freeTextPlaceAndRemovedReminder()
    {
        StubCalendar api;
        auto event = existing();
        EventForm form(api, calendars(), event, true);
        QCOMPARE(form.windowTitle(), QStringLiteral("Изменить событие"));
        QCOMPARE(child<QLineEdit>(form, "eventFormName")->text(), event.name);
        QCOMPARE(form.findChildren<QWidget *>(QStringLiteral("eventFormReminder")).size(), 1);
        button(form, "eventFormReminderRemove")->click();
        child<QLineEdit>(form, "eventFormLocation")->setText(QStringLiteral("Кафе на углу"));
        const auto collected = form.collect();
        QVERIFY(collected.reminders.isEmpty());
        QCOMPARE(collected.location, QStringLiteral("Кафе на углу"));
        QVERIFY(collected.locationId.isEmpty());
        // People stay with their answers; the department the event was sent to stays too.
        QCOMPARE(collected.attendees, event.attendees);
        QCOMPARE(collected.attendeeCodes,
                 (QStringList{QStringLiteral("DR12"), QStringLiteral("U1"), QStringLiteral("U2")}));
    }

    void changingASingleEventSendsItAtOnce()
    {
        StubCalendar api;
        const auto event = existing();
        EventForm form(api, calendars(), event, true);
        form.show();
        QVERIFY(!child<QCheckBox>(form, "eventFormReinvite")->isHidden());
        child<QLineEdit>(form, "eventFormName")->setText(QStringLiteral("Планёрка команды"));
        child<QCheckBox>(form, "eventFormReinvite")->setChecked(true);
        button(form, "eventFormSave")->click();
        QVERIFY(!form.isChoosingScope());
        QVERIFY(api.created.isEmpty());
        QCOMPARE(api.updates.size(), 1);
        QCOMPARE(api.updates.first().occurrence, event);
        QCOMPARE(api.updates.first().changed.name, QStringLiteral("Планёрка команды"));
        QCOMPARE(api.updates.first().changed.id, event.id);
        QCOMPARE(api.updates.first().changed.start, event.start);
        QVERIFY(api.updates.first().changed.meeting.reinvite);
        QCOMPARE(api.updates.first().scope, RecurrenceScope::This);
    }

    void changingARecurringEventAsksTheScope_data()
    {
        QTest::addColumn<QString>("choice");
        QTest::addColumn<int>("scope");
        QTest::newRow("this") << QStringLiteral("eventFormScopeThis") << int(RecurrenceScope::This);
        QTest::newRow("this and following") << QStringLiteral("eventFormScopeFollowing")
                                            << int(RecurrenceScope::ThisAndFollowing);
        QTest::newRow("all") << QStringLiteral("eventFormScopeAll") << int(RecurrenceScope::All);
    }

    void changingARecurringEventAsksTheScope()
    {
        QFETCH(QString, choice);
        QFETCH(int, scope);
        StubCalendar api;
        auto event = existing();
        event.recurrence.frequency = RecurrenceFrequency::Weekly;
        event.recurrence.byDay = {{Qt::Tuesday, 0}};
        EventForm form(api, calendars(), event, true);
        form.show();
        QVERIFY(child<QLabel>(form, "eventFormRecurrence")->text() != QStringLiteral("Не повторяется"));
        child<QTimeEdit>(form, "eventFormStartTime")->setTime(QTime(11, 0));
        button(form, "eventFormSave")->click();
        QVERIFY(form.isChoosingScope());
        QVERIFY(api.updates.isEmpty());

        // «Отмена» goes back to the fields; the next save asks again.
        button(form, "eventFormScopeCancel")->click();
        QVERIFY(!form.isChoosingScope());
        button(form, "eventFormSave")->click();
        QVERIFY(form.isChoosingScope());

        form.findChild<QPushButton *>(choice)->click();
        QVERIFY(!form.isChoosingScope());
        QCOMPARE(api.updates.size(), 1);
        QCOMPARE(int(api.updates.first().scope), scope);
        QCOMPARE(api.updates.first().occurrence, event);
        // The end moved with the start: still half an hour.
        QCOMPARE(api.updates.first().changed.start, QDateTime(kTuesday, QTime(11, 0), QTimeZone(kMoscow.toUtf8())));
        QCOMPARE(api.updates.first().changed.end, QDateTime(kTuesday, QTime(11, 30), QTimeZone(kMoscow.toUtf8())));
    }

    void ruleEditorSetsTheRuleAndThePreview()
    {
        StubCalendar api;
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        EventForm form(api, calendars(), EventForm::newDraft(start, false, calendars(), kMoscow), false);
        form.show();
        child<QLineEdit>(form, "eventFormName")->setText(QStringLiteral("Созвон"));
        button(form, "eventFormRecurrenceEdit")->click();
        auto *editor = child<RecurrenceEditor>(form, "eventFormRuleEditor");
        QVERIFY(editor->isVisible());
        choose(child<QComboBox>(form, "recurrenceFrequency"), int(RecurrenceFrequency::Weekly));
        // A weekly rule starts on the start's weekday; the preview is the card's text of the rule.
        QVERIFY(child<QPushButton>(form, "recurrenceDay2")->isChecked());
        child<QPushButton>(form, "recurrenceDay4")->click();
        child<QSpinBox>(form, "recurrenceInterval")->setValue(2);
        RecurrenceRule expected;
        expected.frequency = RecurrenceFrequency::Weekly;
        expected.interval = 2;
        expected.byDay = {{Qt::Tuesday, 0}, {Qt::Thursday, 0}};
        QCOMPARE(editor->rule(), expected);
        QCOMPARE(child<QLabel>(form, "eventFormRecurrence")->text(), event_text::recurrence(expected, kTuesday));

        // Hiding the editor keeps what it holds; a new event is created at once, no scope asked.
        button(form, "eventFormRecurrenceEdit")->click();
        QVERIFY(editor->isHidden());
        button(form, "eventFormSave")->click();
        QVERIFY(!form.isChoosingScope());
        QCOMPARE(api.created.size(), 1);
        QCOMPARE(api.created.first().recurrence, expected);

        // Back to «Не повторяется».
        choose(child<QComboBox>(form, "recurrenceFrequency"), int(RecurrenceFrequency::None));
        QCOMPARE(child<QLabel>(form, "eventFormRecurrence")->text(), QStringLiteral("Не повторяется"));
        QVERIFY(!form.collect().recurrence.isRecurring());
    }

    void anUntouchedRuleIsSentAsItCame()
    {
        StubCalendar api;
        auto event = existing();
        event.recurrence.frequency = RecurrenceFrequency::Monthly;
        event.recurrence.byMonthDay = {15}; // not shown by the editor: kept while untouched
        event.recurrence.count = 120;       // more than the count field holds: kept while untouched
        EventForm form(api, calendars(), event, true);
        QCOMPARE(form.collect().recurrence, event.recurrence);
        child<QLineEdit>(form, "eventFormName")->setText(QStringLiteral("Другое имя"));
        QCOMPARE(form.collect().recurrence, event.recurrence);
    }

    void aChangedRuleIsNotOfferedForOneDay()
    {
        StubCalendar api;
        auto event = existing();
        event.recurrence.frequency = RecurrenceFrequency::Weekly;
        event.recurrence.byDay = {{Qt::Tuesday, 0}};
        EventForm form(api, calendars(), event, true);
        form.show();
        button(form, "eventFormSave")->click();
        QVERIFY(form.isChoosingScope());
        QVERIFY(form.offeredScopes()
                == (QVector<RecurrenceScope>{RecurrenceScope::This, RecurrenceScope::ThisAndFollowing, RecurrenceScope::All}));
        button(form, "eventFormScopeCancel")->click();

        button(form, "eventFormRecurrenceEdit")->click();
        child<QSpinBox>(form, "recurrenceInterval")->setValue(2);
        button(form, "eventFormSave")->click();
        QVERIFY(form.isChoosingScope());
        QVERIFY(form.offeredScopes() == (QVector<RecurrenceScope>{RecurrenceScope::ThisAndFollowing, RecurrenceScope::All}));
        QVERIFY(button(form, "eventFormScopeThis") == nullptr);
        button(form, "eventFormScopeFollowing")->click();
        QCOMPARE(api.updates.size(), 1);
        QCOMPARE(api.updates.first().scope, RecurrenceScope::ThisAndFollowing);
        QCOMPARE(api.updates.first().changed.recurrence.interval, 2);
        QCOMPARE(api.updates.first().occurrence.recurrence.interval, 1);
    }

    void allWarnsWhenTheSeriesHasChangedDays()
    {
        auto event = existing();
        event.recurrence.frequency = RecurrenceFrequency::Daily;
        auto exception = existing();
        exception.id = QStringLiteral("18");
        exception.recurrence = {};
        exception.recurrenceId = event.id;
        exception.start = event.start.addDays(1).addSecs(3600);
        exception.end = exception.start.addSecs(1800);

        const auto warningOf = [&](const CalendarEvent &edited, const QVector<CalendarEvent> &loaded) {
            StubCalendar api;
            EventForm form(api, calendars(), edited, true);
            form.setLoadedEvents(loaded);
            form.show();
            button(form, "eventFormSave")->click();
            const bool choosing = form.isChoosingScope();
            const auto shown = form.scopeWarning();
            const auto *label = form.findChild<QLabel *>(QStringLiteral("eventFormScopeWarning"));
            return choosing && label && label->isVisible() == !shown.isEmpty() ? shown : QStringLiteral("?");
        };
        QCOMPARE(warningOf(event, {event}), QString());
        QCOMPARE(warningOf(event, {event, exception}), RecurrenceScopeChoice::exceptionsWarning());
        QVERIFY(RecurrenceScopeChoice::exceptionsWarning().contains(
            QStringLiteral("изменения отдельных дней серии будут сброшены"), Qt::CaseInsensitive));
        // EXDATE of the series is a changed day too (a removed occurrence).
        auto excluded = event;
        excluded.excludedDates = {kTuesday.addDays(2)};
        QCOMPARE(warningOf(excluded, {}), RecurrenceScopeChoice::exceptionsWarning());
    }

    void allDaySwitchesTheFields()
    {
        StubCalendar api;
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        EventForm form(api, calendars(), EventForm::newDraft(start, false, calendars(), kMoscow), false);
        form.show();
        auto *allDay = child<QCheckBox>(form, "eventFormAllDay");
        auto *startTime = child<QTimeEdit>(form, "eventFormStartTime");
        auto *endTime = child<QTimeEdit>(form, "eventFormEndTime");
        auto *zones = child<QWidget>(form, "eventFormZoneBlock");
        QVERIFY(!allDay->isChecked());
        QVERIFY(!startTime->isHidden() && !endTime->isHidden() && !zones->isHidden());

        allDay->setChecked(true);
        QVERIFY(startTime->isHidden() && endTime->isHidden() && zones->isHidden());
        child<QDateEdit>(form, "eventFormEndDate")->setDate(kTuesday.addDays(2));
        auto event = form.collect();
        QVERIFY(event.allDay);
        QCOMPARE(event.start.date(), kTuesday);
        QCOMPARE(event.end.date(), kTuesday.addDays(2)); // the last day, inclusive

        allDay->setChecked(false);
        QVERIFY(!startTime->isHidden() && !endTime->isHidden() && !zones->isHidden());
        QVERIFY(!form.collect().allDay);

        // An all-day draft (a grid's day) turned into a timed event gets a new event's length.
        EventForm day(api, calendars(), EventForm::newDraft(kTuesday.startOfDay(), true, calendars(), kMoscow), false);
        QVERIFY(child<QCheckBox>(day, "eventFormAllDay")->isChecked());
        QVERIFY(child<QTimeEdit>(day, "eventFormStartTime")->isHidden());
        child<QCheckBox>(day, "eventFormAllDay")->setChecked(false);
        event = day.collect();
        QCOMPARE(event.start.secsTo(event.end), qint64(bx::tunables::kNewEventSeconds));
    }

    void zoneIsFoundByAnyPartOfItsName()
    {
        StubCalendar api;
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        EventForm form(api, calendars(), EventForm::newDraft(start, false, calendars(), kMoscow), false);
        auto *zone = child<QComboBox>(form, "eventFormZone");
        QVERIFY(zone->isEditable());
        auto *completer = zone->completer();
        QVERIFY(completer);
        QCOMPARE(completer->filterMode(), Qt::MatchContains);
        QCOMPARE(completer->caseSensitivity(), Qt::CaseInsensitive);
        completer->setCompletionPrefix(QStringLiteral("EKATER"));
        QVERIFY(completer->completionCount() > 0);
        bool found = false;
        for (int i = 0; i < completer->completionCount(); ++i) {
            completer->setCurrentRow(i);
            found = found || completer->currentCompletion() == kYekaterinburg;
        }
        QVERIFY(found);
        // Typed in another case, accepted: the zone is the listed one.
        zone->lineEdit()->setText(kYekaterinburg.toLower());
        emit zone->lineEdit()->editingFinished();
        QCOMPARE(zone->currentText(), kYekaterinburg);
        QCOMPARE(form.collect().timeZone, kYekaterinburg);
    }

    // Saved by Ctrl+Enter or the button, the field never sent editingFinished: a typed known zone counts.
    void typedKnownZoneCountsWithoutLeavingTheField()
    {
        StubCalendar api;
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        EventForm form(api, calendars(), EventForm::newDraft(start, false, calendars(), kMoscow), false);
        auto *zone = child<QComboBox>(form, "eventFormZone");
        zone->lineEdit()->setText(kYekaterinburg.toLower());
        QCOMPARE(form.collect().timeZone, kYekaterinburg);
        zone->lineEdit()->setText(QStringLiteral("Нигде/Нет такого"));
        QCOMPARE(form.collect().timeZone, kMoscow); // unknown text: the last zone (the box's) stays
    }

    void unknownZoneTextGoesBackToTheLastZone()
    {
        StubCalendar api;
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        EventForm form(api, calendars(), EventForm::newDraft(start, false, calendars(), kMoscow), false);
        auto *zone = child<QComboBox>(form, "eventFormZone");
        zone->lineEdit()->setText(QStringLiteral("Нигде/Нет такого"));
        // Until it is accepted, what the form sends is still the last valid zone.
        QCOMPARE(form.collect().timeZone, kMoscow);
        emit zone->lineEdit()->editingFinished();
        QCOMPARE(zone->currentText(), kMoscow);
        QCOMPARE(form.collect().timeZone, kMoscow);
    }

    void zonesDefaultToTheUsersAndSplitOnDemand()
    {
        StubCalendar api;
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        EventForm form(api, calendars(), EventForm::newDraft(start, false, calendars(), kMoscow), false);
        form.show();
        auto *zone = child<QComboBox>(form, "eventFormZone");
        auto *split = button(form, "eventFormSplitZones");
        auto *endZoneBlock = child<QWidget>(form, "eventFormEndZoneBlock");
        QCOMPARE(zone->currentText(), kMoscow);
        QVERIFY(endZoneBlock->isHidden());

        // One zone for both ends: the wall times are read in it.
        chooseText(zone, kYekaterinburg);
        auto event = form.collect();
        QCOMPARE(event.timeZone, kYekaterinburg);
        QCOMPARE(event.endTimeZone, kYekaterinburg);
        QCOMPARE(event.start, QDateTime(kTuesday, QTime(14, 0), QTimeZone(kYekaterinburg.toUtf8())));

        // Separate zones: the end's own one.
        split->click();
        QVERIFY(!endZoneBlock->isHidden());
        auto *endZone = child<QComboBox>(form, "eventFormEndZone");
        QCOMPARE(endZone->currentText(), kYekaterinburg);
        chooseText(endZone, kMoscow);
        child<QLineEdit>(form, "eventFormName")->setText(QStringLiteral("Перелёт"));
        button(form, "eventFormSave")->click();
        QCOMPARE(api.created.size(), 1);
        event = api.created.first();
        QCOMPARE(event.timeZone, kYekaterinburg);
        QCOMPARE(event.endTimeZone, kMoscow);
        QCOMPARE(event.end, QDateTime(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8())).addSecs(bx::tunables::kNewEventSeconds));

        // An event with two zones opens split, each end shown in its own zone.
        auto flight = existing();
        flight.timeZone = kYekaterinburg;
        flight.endTimeZone = kMoscow;
        flight.start = QDateTime(kTuesday, QTime(8, 0), QTimeZone(kYekaterinburg.toUtf8()));
        flight.end = QDateTime(kTuesday, QTime(9, 0), QTimeZone(kMoscow.toUtf8()));
        EventForm edit(api, calendars(), flight, true);
        QVERIFY(!child<QWidget>(edit, "eventFormEndZoneBlock")->isHidden());
        QCOMPARE(child<QComboBox>(edit, "eventFormZone")->currentText(), kYekaterinburg);
        QCOMPARE(child<QComboBox>(edit, "eventFormEndZone")->currentText(), kMoscow);
        QCOMPARE(child<QTimeEdit>(edit, "eventFormStartTime")->time(), QTime(8, 0));
        QCOMPARE(child<QTimeEdit>(edit, "eventFormEndTime")->time(), QTime(9, 0));
        QCOMPARE(edit.collect().start, flight.start);
        QCOMPARE(edit.collect().end, flight.end);
    }

    void fieldErrorsStopTheSave()
    {
        StubCalendar api;
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        EventForm form(api, calendars(), EventForm::newDraft(start, false, calendars(), kMoscow), false);
        form.show();
        button(form, "eventFormSave")->click();
        QCOMPARE(form.errorText(), QStringLiteral("Укажите название события"));
        QVERIFY(api.created.isEmpty());

        child<QLineEdit>(form, "eventFormName")->setText(QStringLiteral("Созвон"));
        child<QTimeEdit>(form, "eventFormEndTime")->setTime(QTime(13, 0));
        button(form, "eventFormSave")->click();
        QCOMPARE(form.errorText(), QStringLiteral("Окончание раньше начала"));
        QVERIFY(api.created.isEmpty());

        EventForm nowhere(api, {calendars().at(3)}, EventForm::newDraft(start, false, {calendars().at(3)}, kMoscow),
                          false);
        child<QLineEdit>(nowhere, "eventFormName")->setText(QStringLiteral("Созвон"));
        nowhere.save();
        QCOMPARE(nowhere.errorText(), QStringLiteral("Выберите календарь"));
        QVERIFY(api.created.isEmpty());
    }

    void refusalIsShownAndTheFormStaysOpen_data()
    {
        QTest::addColumn<QString>("code");
        QTest::addColumn<QString>("message");
        QTest::addColumn<QString>("text");
        QTest::newRow("attendee busy") << QStringLiteral("edit_entry_user_busy") << QStringLiteral("Ирина")
                                       << QStringLiteral("Участник занят в это время: Ирина");
        QTest::newRow("room busy") << QStringLiteral("edit_entry_location_busy") << QString()
                                   << QStringLiteral("Переговорная занята в это время");
        QTest::newRow("unknown") << QString() << QString() << QStringLiteral("Не удалось сохранить событие");
    }

    void refusalIsShownAndTheFormStaysOpen()
    {
        QFETCH(QString, code);
        QFETCH(QString, message);
        QFETCH(QString, text);
        StubCalendar api;
        const QDateTime start(kTuesday, QTime(14, 0), QTimeZone(kMoscow.toUtf8()));
        EventForm form(api, calendars(), EventForm::newDraft(start, false, calendars(), kMoscow), false);
        form.show();
        child<QLineEdit>(form, "eventFormName")->setText(QStringLiteral("Созвон"));
        button(form, "eventFormSave")->click();
        QCOMPARE(api.created.size(), 1);
        emit api.actionFailed(QStringLiteral("other"), CalendarAction::Create, QStringLiteral("чужая ошибка"));
        QVERIFY(form.errorText().isEmpty());
        // The domain turns the portal's code into the text (calendarRefusalText); an empty detail
        // gets the general one.
        emit api.actionFailed(api.lastId, CalendarAction::Create,
                              code.isEmpty() ? QString() : calendarRefusalText(code, message));
        QCOMPARE(form.errorText(), text);
        QVERIFY(form.isVisible());
        QVERIFY(!form.isSaving());
        QVERIFY(button(form, "eventFormSave")->isEnabled());

        // Another try clears the error.
        button(form, "eventFormSave")->click();
        QCOMPARE(api.created.size(), 2);
        QVERIFY(form.errorText().isEmpty());
    }

    void plannerAsksTheDayOfThePeopleAndTheRoom()
    {
        StubCalendar api;
        EventForm form(api, calendars(), existing(), true);
        form.show();
        QCOMPARE(api.busyQueries.size(), 1);
        auto query = api.busyQueries.last();
        QCOMPARE(query.userIds, (QStringList{QStringLiteral("1"), QStringLiteral("2")}));
        QVERIFY(query.roomId.isEmpty());
        QCOMPARE(query.from, moscowAt(0));
        QCOMPARE(query.to, moscowAt(0, 0, kTuesday.addDays(1)));
        QCOMPARE(query.zone, kMoscow);
        QCOMPARE(query.eventId, QStringLiteral("17")); // its own time is not "busy"
        QCOMPARE(form.busyQuery(), query);
        QVERIFY(!child<QWidget>(form, "eventFormPlannerBlock")->isHidden());
        QCOMPARE(form.busyNoteText(), QStringLiteral("Загружается занятость…"));

        // Another time of the same day asks nothing; the room and another day do.
        child<QTimeEdit>(form, "eventFormStartTime")->setTime(QTime(15, 0));
        QCOMPARE(api.busyQueries.size(), 1);
        choose(child<QComboBox>(form, "eventFormRoom"), roomLocationId(QStringLiteral("s-room")));
        QCOMPARE(api.busyQueries.size(), 2);
        QCOMPARE(api.busyQueries.last().roomId, roomLocationId(QStringLiteral("s-room")));
        child<QDateEdit>(form, "eventFormStartDate")->setDate(kTuesday.addDays(1));
        QCOMPARE(api.busyQueries.last().from, moscowAt(0, 0, kTuesday.addDays(1)));

        // An all-day event has no planner.
        const auto asked = api.busyQueries.size();
        child<QCheckBox>(form, "eventFormAllDay")->setChecked(true);
        QVERIFY(child<QWidget>(form, "eventFormPlannerBlock")->isHidden());
        QCOMPARE(api.busyQueries.size(), asked);

        // Nobody and no room: nothing to show either.
        StubCalendar empty;
        EventForm alone(empty, calendars(), EventForm::newDraft(moscowAt(14), false, calendars(), kMoscow), false);
        alone.show();
        QVERIFY(empty.busyQueries.isEmpty());
        QVERIFY(child<QWidget>(alone, "eventFormPlannerBlock")->isHidden());
    }

    void plannerDrawsTheBandsAndTheMeeting()
    {
        StubCalendar api;
        EventForm form(api, calendars(), existing(), true); // Tuesday 10:00–10:30
        form.show();
        emit api.busyLoaded(api.lastBusyId, tuesdayBusy());
        QVERIFY(form.isBusyLoaded());
        auto *planner = form.planner();
        QCOMPARE(planner->rows().size(), 3);
        // The working day 9–19 is the span: ten hours.
        QCOMPARE(planner->spanStart(), moscowAt(9));
        QCOMPARE(planner->spanEnd(), moscowAt(19));
        const auto irina = planner->bandsOf(1);
        QCOMPARE(irina.size(), 1);
        QCOMPARE(irina.first().from, 0.0);
        QCOMPARE(irina.first().to, 0.125);
        QCOMPARE(planner->bandsOf(2).first().from, 0.3);
        QVERIFY(planner->bandsOf(0).isEmpty());
        QVERIFY(planner->bandsOf(7).isEmpty());
        const auto meeting = planner->meetingBand();
        QVERIFY(meeting);
        QCOMPARE(meeting->from, 0.1);
        QCOMPARE(meeting->to, 0.15);
        QVERIFY(planner->accessibleDescription().contains(QStringLiteral("Ирина: занят 09:00–10:15")));

        // A meeting before the working day widens the span to it.
        child<QTimeEdit>(form, "eventFormStartTime")->setTime(QTime(8, 0));
        QCOMPARE(planner->spanStart(), moscowAt(8));
        QCOMPARE(planner->meetingBand()->from, 0.0);
    }

    void busyAttendeeOrRoomWarnsBeforeTheSave()
    {
        StubCalendar api;
        EventForm form(api, calendars(), existing(), true); // Tuesday 10:00–10:30
        form.show();
        // An old answer is not this form's.
        emit api.busyLoaded(QStringLiteral("other"), tuesdayBusy());
        QVERIFY(!form.isBusyLoaded());
        QVERIFY(form.busyWarningText().isEmpty());

        emit api.busyLoaded(api.lastBusyId, tuesdayBusy());
        QCOMPARE(form.busyWarningText(), QStringLiteral("Участник занят в это время: Ирина"));
        auto *warning = child<QLabel>(form, "eventFormBusyWarning");
        QVERIFY(!warning->isHidden());
        QCOMPARE(warning->text(), form.busyWarningText());

        // At 12:00 with the room: the room is taken, Ирина is free.
        child<QTimeEdit>(form, "eventFormStartTime")->setTime(QTime(12, 0));
        choose(child<QComboBox>(form, "eventFormRoom"), roomLocationId(QStringLiteral("s-room")));
        emit api.busyLoaded(api.lastBusyId, tuesdayBusy());
        QCOMPARE(form.busyWarningText(), QStringLiteral("Переговорная занята в это время"));

        // A free time clears it; the save is not held back by a warning (the portal decides).
        child<QTimeEdit>(form, "eventFormStartTime")->setTime(QTime(14, 0));
        QVERIFY(form.busyWarningText().isEmpty());
        QVERIFY(warning->isHidden());
        child<QTimeEdit>(form, "eventFormStartTime")->setTime(QTime(12, 15));
        QVERIFY(!form.busyWarningText().isEmpty());
        button(form, "eventFormSave")->click();
        QCOMPARE(api.updates.size(), 1);

        // A failed read is a note, not a warning.
        child<QDateEdit>(form, "eventFormStartDate")->setDate(kTuesday.addDays(1));
        emit api.loadFailed(api.lastBusyId, QStringLiteral("нет сети"));
        QVERIFY(form.busyWarningText().isEmpty());
        QCOMPARE(form.busyNoteText(), QStringLiteral("Занятость не загрузилась: нет сети"));
    }

    void firstFreeTimeMovesTheMeeting()
    {
        StubCalendar api;
        EventForm form(api, calendars(), existing(), true); // Tuesday 10:00–10:30, Ирина busy 9:00–10:15
        form.setClock([] { return moscowAt(7); });
        form.show();
        QVERIFY(!button(form, "eventFormFirstFree")->isEnabled()); // nothing loaded yet
        emit api.busyLoaded(api.lastBusyId, tuesdayBusy());
        QVERIFY(button(form, "eventFormFirstFree")->isEnabled());
        button(form, "eventFormFirstFree")->click();
        QCOMPARE(child<QTimeEdit>(form, "eventFormStartTime")->time(), QTime(10, 15));
        QCOMPARE(child<QTimeEdit>(form, "eventFormEndTime")->time(), QTime(10, 45)); // the length is kept
        QCOMPARE(form.collect().start, moscowAt(10, 15));
        QVERIFY(form.busyWarningText().isEmpty());
        QCOMPARE(api.busyQueries.size(), 1); // the same day: nothing asked again

        // Today it starts from now, rounded up to the minute.
        form.setClock([] { return moscowAt(13, 20).addSecs(30); });
        button(form, "eventFormFirstFree")->click();
        QCOMPARE(form.collect().start, moscowAt(13, 21));

        // A day taken through the working hours: a note, the time stays.
        auto full = tuesdayBusy();
        full.rows[1].intervals = {{moscowAt(9), moscowAt(19), BusyKind::Absence, {}}};
        api.busyQueries.clear();
        child<QDateEdit>(form, "eventFormStartDate")->setDate(kTuesday.addDays(1));
        child<QDateEdit>(form, "eventFormStartDate")->setDate(kTuesday);
        QCOMPARE(api.busyQueries.size(), 2);
        emit api.busyLoaded(api.lastBusyId, full);
        button(form, "eventFormFirstFree")->click();
        QCOMPARE(form.collect().start, moscowAt(13, 21));
        QVERIFY(form.busyNoteText().contains(QStringLiteral("нет свободного интервала")));

        // Without the portal's working day the whole day is searched, and the form says so.
        full.workDayStart = QTime();
        full.workDayEnd = QTime();
        child<QDateEdit>(form, "eventFormStartDate")->setDate(kTuesday.addDays(1));
        child<QDateEdit>(form, "eventFormStartDate")->setDate(kTuesday);
        emit api.busyLoaded(api.lastBusyId, full);
        QVERIFY(form.busyNoteText().contains(QStringLiteral("Рабочие часы портала неизвестны")));
        form.setClock([] { return moscowAt(7); });
        button(form, "eventFormFirstFree")->click();
        QCOMPARE(form.collect().start, moscowAt(7));
    }

    void portalPlannerLimitIsNamed()
    {
        StubCalendar api;
        EventForm form(api, calendars(), existing(), true);
        form.show();
        auto busy = tuesdayBusy();
        busy.limitExceeded = true;
        busy.maxPlannerUsers = 2; // the portal's own number
        emit api.busyLoaded(api.lastBusyId, busy);
        QCOMPARE(form.busyNoteText(),
                 QStringLiteral("Занятость показана не для всех участников: портал показывает не больше 2"));
        QVERIFY(!child<QLabel>(form, "eventFormBusyNote")->isHidden());
    }

    void meetingFromAChatHasItsPeopleAndChat()
    {
        ChatMeetingDraft meeting;
        meeting.chatId = QStringLiteral("91");
        meeting.description = QStringLiteral("Из чата");
        meeting.attendees = {{QStringLiteral("1"), {}, AttendeeStatus::Pending},
                             {QStringLiteral("2"), {}, AttendeeStatus::Pending}};
        const auto draft = EventForm::chatMeetingDraft(meeting, moscowAt(14), calendars(), kMoscow);
        QCOMPARE(draft.chatId, QStringLiteral("91"));
        QCOMPARE(draft.description, QStringLiteral("Из чата"));
        QCOMPARE(draft.attendeeCodes, (QStringList{QStringLiteral("U1"), QStringLiteral("U2")}));
        QVERIFY(draft.isMeeting);
        QCOMPARE(draft.start, moscowAt(14));
        QCOMPARE(draft.end, moscowAt(14).addSecs(bx::tunables::kNewEventSeconds));
        QCOMPARE(draft.sectionId, QStringLiteral("s-my"));

        StubCalendar api;
        EventForm form(api, calendars(), draft, false);
        form.show();
        QCOMPARE(api.busyQueries.size(), 1);
        QCOMPARE(api.busyQueries.first().userIds, (QStringList{QStringLiteral("1"), QStringLiteral("2")}));
        QVERIFY(api.busyQueries.first().eventId.isEmpty());
        // The portal names the people by id only; the planner gives their names to the picker.
        emit api.busyLoaded(api.lastBusyId, tuesdayBusy());
        const auto people = form.attendees()->people();
        QCOMPARE(people.size(), 2);
        QCOMPARE(people.at(1).name, QStringLiteral("Ирина"));
        QCOMPARE(api.busyQueries.size(), 1); // names change nothing to ask

        child<QLineEdit>(form, "eventFormName")->setText(QStringLiteral("Встреча по проекту"));
        button(form, "eventFormSave")->click();
        QCOMPARE(api.created.size(), 1);
        QCOMPARE(api.created.first().chatId, QStringLiteral("91"));
        QCOMPARE(api.created.first().attendeeCodes, (QStringList{QStringLiteral("U1"), QStringLiteral("U2")}));
    }
};

QTEST_MAIN(TstEventForm)
#include "tst_ui_calendar_event_form.moc"
