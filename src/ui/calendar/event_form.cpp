#include "ui/calendar/event_form.h"

#include "core/calendar/calendar_refusal.h"
#include "core/tunables.h"
#include "ui/calendar/busy_planner.h"
#include "ui/calendar/calendar_sidebar.h"
#include "ui/calendar/event_text.h"
#include "ui/calendar/recurrence_editor.h"
#include "ui/calendar/recurrence_scope_choice.h"
#include "ui/entity_picker.h"
#include "ui/task_description_editor.h"
#include "ui/theme.h"
#include "ui/widget_role.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDateEdit>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSpinBox>
#include <QTimeEdit>
#include <QTimeZone>
#include <QVBoxLayout>

#include <algorithm>
#include <iterator>

namespace bx::ui {

using namespace Qt::StringLiterals;

namespace {

QTimeZone zoneOf(const QString &id)
{
    return id.isEmpty() ? QTimeZone() : QTimeZone(id.toUtf8());
}

QString systemZone()
{
    return QString::fromUtf8(QTimeZone::systemTimeZoneId());
}

// A moment shown in the event's zone; an unknown zone shows it as it is.
QDateTime inZone(const QDateTime &moment, const QString &zone)
{
    const auto tz = zoneOf(zone);
    return tz.isValid() ? moment.toTimeZone(tz) : moment;
}

QDateTime atZone(const QDate &date, const QTime &time, const QString &zone)
{
    const auto tz = zoneOf(zone);
    return tz.isValid() ? QDateTime(date, time, tz) : QDateTime(date, time);
}

// Wall time without a zone: the end moves along with the start by the same wall-clock amount.
QDateTime wall(const QDate &date, const QTime &time)
{
    return QDateTime(date, time, Qt::UTC);
}

QPushButton *textButton(const QString &name, const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setObjectName(name);
    button->setAccessibleName(text);
    return button;
}

QCheckBox *checkBox(const QString &name, const QString &text, QWidget *parent)
{
    auto *box = new QCheckBox(text, parent);
    box->setObjectName(name);
    box->setAccessibleName(text);
    return box;
}

void selectZone(QComboBox *box, const QString &zone)
{
    int index = box->findText(zone);
    if (index < 0) {
        box->addItem(zone);
        index = box->count() - 1;
    }
    box->setCurrentIndex(index);
}

// The zone the box stands on: the typed text when it is a listed zone (a save by Ctrl+Enter or the
// button comes before the field is left), otherwise the last listed choice.
QString chosenZone(const QComboBox *box)
{
    if (box->isEditable()) {
        const int listed = box->findText(box->lineEdit()->text().trimmed(), Qt::MatchFixedString);
        if (listed >= 0)
            return box->itemText(listed);
    }
    return box->itemText(box->currentIndex());
}

// A list of hundreds of zones is searched by any part of a name, in any case; a text that is not
// a listed zone goes back to the last one when the field is left.
void fillZones(QComboBox *box)
{
    for (const auto &id : QTimeZone::availableTimeZoneIds())
        box->addItem(QString::fromUtf8(id));
    box->setEditable(true);
    box->setInsertPolicy(QComboBox::NoInsert);
    auto *completer = new QCompleter(box->model(), box);
    completer->setFilterMode(Qt::MatchContains);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    box->setCompleter(completer);
    QObject::connect(box->lineEdit(), &QLineEdit::editingFinished, box, [box] {
        const int listed = box->findText(box->lineEdit()->text().trimmed(), Qt::MatchFixedString);
        if (listed >= 0)
            box->setCurrentIndex(listed);
        box->lineEdit()->setText(box->itemText(box->currentIndex()));
    });
}

bool isUserCode(const QString &code)
{
    static const QRegularExpression user(u"^U\\d+$"_s);
    return user.match(code).hasMatch();
}

} // namespace

EventForm::EventForm(CalendarApi &api, const QVector<bx::CalendarSection> &calendars, const CalendarEvent &event,
                     bool editing, QWidget *parent)
    : QDialog(parent), m_api(api), m_calendars(calendars), m_original(event), m_editing(editing)
    , m_clock([] { return QDateTime::currentDateTime(); })
{
    // The shared dialog frame with its own title bar, as the task card (DialogChrome).
    setObjectName(u"calendarEventForm"_s);
    setWindowTitle(editing ? tr("Изменить событие") : tr("Новое событие"));
    setMinimumWidth(520);
    m_reminders = event.reminders;
    m_hasExceptions = seriesHasExceptions(event, {});
    buildUi();
    fill();
    connect(&m_api, &CalendarApi::actionFinished, this, [this](const QString &id, CalendarAction action) {
        if (id.isEmpty() || id != m_request)
            return;
        m_request.clear();
        setSaving(false);
        emit saved(action);
        accept();
    });
    connect(&m_api, &CalendarApi::actionFailed, this,
            [this](const QString &id, CalendarAction, const QString &detail) {
                if (id.isEmpty() || id != m_request)
                    return;
                m_request.clear();
                setSaving(false);
                showError(detail.trimmed().isEmpty() ? calendarRefusalText({}) : detail);
            });

    // The planner follows the people, the room and the time; only its latest read counts.
    connect(&m_api, &CalendarApi::busyLoaded, this, [this](const QString &id, const CalendarBusy &busy) {
        if (id.isEmpty() || id != m_busyRequest)
            return;
        m_busyRequest.clear();
        m_busy = busy;
        m_busyReady = true;
        m_busyFailure.clear();
        fillNamesFromBusy();
        showBusy();
    });
    connect(&m_api, &CalendarApi::loadFailed, this, [this](const QString &id, const QString &detail) {
        if (id.isEmpty() || id != m_busyRequest)
            return;
        m_busyRequest.clear();
        m_busyFailure = detail.trimmed().isEmpty() ? tr("Занятость не загрузилась")
                                                   : tr("Занятость не загрузилась: %1").arg(detail.trimmed());
        showBusy();
    });
    // After fill(): its own settings of the fields ask nothing. These run after shiftEnd (connected in
    // timeBlock), so the end has already moved with the start.
    for (auto *date : {m_startDate, m_endDate})
        connect(date, &QDateEdit::dateChanged, this, &EventForm::refreshBusy);
    for (auto *time : {m_startTime, m_endTime})
        connect(time, &QTimeEdit::timeChanged, this, &EventForm::refreshBusy);
    connect(m_allDay, &QCheckBox::toggled, this, &EventForm::refreshBusy);
    connect(m_zone, &QComboBox::currentIndexChanged, this, &EventForm::refreshBusy);
    connect(m_endZone, &QComboBox::currentIndexChanged, this, &EventForm::refreshBusy);
    connect(m_splitZones, &QPushButton::toggled, this, &EventForm::refreshBusy);
    connect(m_room, &QComboBox::currentIndexChanged, this, &EventForm::refreshBusy);
    m_attendees->onChange = [this] { refreshBusy(); };
    refreshBusy();
}

CalendarEvent EventForm::chatMeetingDraft(const ChatMeetingDraft &meeting, const QDateTime &start,
                                          const QVector<bx::CalendarSection> &calendars, const QString &zone)
{
    auto draft = newDraft(start, false, calendars, zone);
    draft.chatId = meeting.chatId;
    draft.description = meeting.description;
    draft.attendees = meeting.attendees;
    for (const auto &person : std::as_const(draft.attendees))
        draft.attendeeCodes.append(u"U"_s + person.userId);
    draft.isMeeting = !draft.attendees.isEmpty();
    return draft;
}

CalendarEvent EventForm::newDraft(const QDateTime &start, bool allDay, const QVector<bx::CalendarSection> &calendars,
                                  const QString &zone)
{
    CalendarEvent draft;
    draft.allDay = allDay;
    draft.start = start;
    draft.end = allDay ? start : start.addSecs(tunables::kNewEventSeconds);
    draft.timeZone = zone.isEmpty() ? systemZone() : zone;
    draft.endTimeZone = draft.timeZone;
    draft.canEdit = true;
    const auto writable = writableCalendars(calendars);
    const auto own = std::find_if(writable.begin(), writable.end(),
                                  [](const bx::CalendarSection &s) { return s.ownership == CalendarOwnership::Own; });
    draft.sectionId = own != writable.end() ? own->id : writable.isEmpty() ? QString() : writable.first().id;
    return draft;
}

QVector<bx::CalendarSection> EventForm::writableCalendars(const QVector<bx::CalendarSection> &calendars)
{
    QVector<bx::CalendarSection> result;
    std::copy_if(calendars.begin(), calendars.end(), std::back_inserter(result), [](const bx::CalendarSection &s) {
        return s.canEdit && s.ownership != CalendarOwnership::Room;
    });
    return result;
}

void EventForm::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    if (auto *scroll = findChild<QScrollArea *>(); scroll && scroll->widget()) {
        const int needed = scroll->widget()->minimumSizeHint().width() + width() - scroll->viewport()->width();
        if (needed > minimumWidth())
            setMinimumWidth(needed);
    }
}

QWidget *EventForm::field(const QString &caption, QWidget *value, const QString &name)
{
    auto *box = new QWidget(this);
    if (!name.isEmpty())
        box->setObjectName(name);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(theme::space::Xs);
    auto *title = new QLabel(caption, box);
    theme::setTextRole(title, theme::TextRole::Caption);
    title->setBuddy(value);
    layout->addWidget(title);
    layout->addWidget(value);
    return box;
}

QWidget *EventForm::timeBlock()
{
    auto *box = new QWidget(this);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(theme::space::M);
    // The caption stands over its date and time, as every other field's does.
    auto row = [&](const QString &caption, QDateEdit *&date, QTimeEdit *&time, const QString &name) {
        auto *group = new QVBoxLayout;
        group->setContentsMargins(0, 0, 0, 0);
        group->setSpacing(theme::space::Xs);
        auto *line = new QHBoxLayout;
        line->setContentsMargins(0, 0, 0, 0);
        auto *label = new QLabel(caption, box);
        theme::setTextRole(label, theme::TextRole::Caption);
        date = new QDateEdit(box);
        date->setObjectName(name + u"Date"_s);
        date->setAccessibleName(caption + tr(", дата"));
        date->setCalendarPopup(true);
        date->setDisplayFormat(u"dd.MM.yyyy"_s);
        time = new QTimeEdit(box);
        time->setObjectName(name + u"Time"_s);
        time->setAccessibleName(caption + tr(", время"));
        time->setDisplayFormat(u"HH:mm"_s);
        label->setBuddy(date);
        line->addWidget(date);
        line->addWidget(time);
        line->addStretch(1);
        group->addWidget(label);
        group->addLayout(line);
        layout->addLayout(group);
    };
    row(tr("Начало"), m_startDate, m_startTime, u"eventFormStart"_s);
    row(tr("Окончание"), m_endDate, m_endTime, u"eventFormEnd"_s);
    m_allDay = checkBox(u"eventFormAllDay"_s, tr("Весь день"), box);
    layout->addWidget(m_allDay);
    connect(m_allDay, &QCheckBox::toggled, this, &EventForm::updateAllDay);
    connect(m_startDate, &QDateEdit::dateChanged, this, &EventForm::shiftEnd);
    connect(m_startTime, &QTimeEdit::timeChanged, this, &EventForm::shiftEnd);
    return box;
}

QWidget *EventForm::zoneBlock()
{
    m_zoneBlock = new QWidget(this);
    m_zoneBlock->setObjectName(u"eventFormZoneBlock"_s);
    auto *layout = new QVBoxLayout(m_zoneBlock);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(theme::space::Xs);
    m_zone = new QComboBox(m_zoneBlock);
    m_zone->setObjectName(u"eventFormZone"_s);
    m_zone->setAccessibleName(tr("Часовой пояс"));
    fillZones(m_zone);
    m_splitZones = textButton(u"eventFormSplitZones"_s, tr("Разные пояса начала и окончания"), m_zoneBlock);
    m_splitZones->setCheckable(true);
    auto *line = new QHBoxLayout;
    line->setContentsMargins(0, 0, 0, 0);
    line->addWidget(m_zone, 1);
    line->addWidget(m_splitZones);
    auto *caption = new QLabel(tr("Часовой пояс"), m_zoneBlock);
    theme::setTextRole(caption, theme::TextRole::Caption);
    caption->setBuddy(m_zone);
    layout->addWidget(caption);
    layout->addLayout(line);

    m_endZone = new QComboBox(m_zoneBlock);
    m_endZone->setObjectName(u"eventFormEndZone"_s);
    m_endZone->setAccessibleName(tr("Часовой пояс окончания"));
    fillZones(m_endZone);
    m_endZoneBlock = field(tr("Часовой пояс окончания"), m_endZone, u"eventFormEndZoneBlock"_s);
    layout->addWidget(m_endZoneBlock);
    connect(m_splitZones, &QPushButton::toggled, this, [this](bool split) {
        m_endZoneBlock->setHidden(!split);
        // Separate zones start from the same one: the user changes the end's zone from there.
        if (split)
            m_endZone->setCurrentIndex(m_endZone->findText(chosenZone(m_zone)));
    });
    return m_zoneBlock;
}

QWidget *EventForm::placeBlock()
{
    auto *box = new QWidget(this);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(theme::space::L);
    m_location = new QLineEdit(box);
    m_location->setObjectName(u"eventFormLocation"_s);
    m_location->setAccessibleName(tr("Место"));
    m_location->setPlaceholderText(tr("Адрес или название места"));
    m_room = new QComboBox(box);
    m_room->setObjectName(u"eventFormRoom"_s);
    m_room->setAccessibleName(tr("Переговорная"));
    m_room->addItem(tr("Без переговорной"), QString());
    for (const auto &calendar : std::as_const(m_calendars))
        if (calendar.ownership == CalendarOwnership::Room)
            m_room->addItem(calendar.name, roomLocationId(calendar.id));
    layout->addWidget(field(tr("Место"), m_location));
    layout->addWidget(field(tr("Переговорная"), m_room));
    connect(m_room, &QComboBox::currentIndexChanged, this, &EventForm::updateRoom);
    return box;
}

QWidget *EventForm::plannerBlock()
{
    m_plannerBlock = new QWidget(this);
    m_plannerBlock->setObjectName(u"eventFormPlannerBlock"_s);
    auto *layout = new QVBoxLayout(m_plannerBlock);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(theme::space::Xs);
    auto *line = new QHBoxLayout;
    line->setContentsMargins(0, 0, 0, 0);
    auto *caption = new QLabel(tr("Занятость"), m_plannerBlock);
    theme::setTextRole(caption, theme::TextRole::Caption);
    m_firstFree = textButton(u"eventFormFirstFree"_s, tr("Первое свободное время"), m_plannerBlock);
    connect(m_firstFree, &QPushButton::clicked, this, &EventForm::findFirstFree);
    line->addWidget(caption, 1);
    line->addWidget(m_firstFree);
    layout->addLayout(line);
    m_planner = new BusyPlanner(m_plannerBlock);
    caption->setBuddy(m_planner);
    layout->addWidget(m_planner);
    m_busyWarning = new QLabel(m_plannerBlock);
    m_busyWarning->setObjectName(u"eventFormBusyWarning"_s);
    m_busyWarning->setTextFormat(Qt::PlainText);
    m_busyWarning->setWordWrap(true);
    theme::setTextRole(m_busyWarning, theme::TextRole::Error);
    m_busyWarning->hide();
    layout->addWidget(m_busyWarning);
    m_busyNote = new QLabel(m_plannerBlock);
    m_busyNote->setObjectName(u"eventFormBusyNote"_s);
    m_busyNote->setTextFormat(Qt::PlainText);
    m_busyNote->setWordWrap(true);
    theme::setTextRole(m_busyNote, theme::TextRole::Meta);
    m_busyNote->hide();
    layout->addWidget(m_busyNote);
    m_plannerBlock->hide(); // shown once there is someone or a room to show
    return m_plannerBlock;
}

QWidget *EventForm::reminderBlock()
{
    auto *box = new QWidget(this);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(theme::space::Xs);
    m_reminderList = new QWidget(box);
    m_reminderList->setObjectName(u"eventFormReminders"_s);
    m_reminderRows = new QVBoxLayout(m_reminderList);
    m_reminderRows->setContentsMargins(0, 0, 0, 0);
    m_reminderRows->setSpacing(theme::space::Xxs);
    layout->addWidget(m_reminderList);

    // The portal's own choice: N minutes, hours or days before (REMIND type min|hour|day).
    auto *line = new QHBoxLayout;
    line->setContentsMargins(0, 0, 0, 0);
    auto *before = new QLabel(tr("за"), box);
    m_reminderCount = new QSpinBox(box);
    m_reminderCount->setObjectName(u"eventFormReminderCount"_s);
    m_reminderCount->setAccessibleName(tr("Напомнить за"));
    m_reminderUnit = new QComboBox(box);
    m_reminderUnit->setObjectName(u"eventFormReminderUnit"_s);
    m_reminderUnit->setAccessibleName(tr("Единица напоминания"));
    m_reminderUnit->addItem(tr("минут"), int(CalendarReminder::Kind::Minutes));
    m_reminderUnit->addItem(tr("часов"), int(CalendarReminder::Kind::Hours));
    m_reminderUnit->addItem(tr("дней"), int(CalendarReminder::Kind::Days));
    // The bound follows the unit; a value above the new bound is clamped by the spin box. It limits
    // only a reminder typed here: the portal's own reminders are shown and saved as they are.
    const auto fitCount = [this] {
        switch (CalendarReminder::Kind(m_reminderUnit->currentData().toInt())) {
        case CalendarReminder::Kind::Minutes: m_reminderCount->setMaximum(tunables::kReminderMaxMinutes); break;
        case CalendarReminder::Kind::Hours: m_reminderCount->setMaximum(tunables::kReminderMaxHours); break;
        case CalendarReminder::Kind::Days: m_reminderCount->setMaximum(tunables::kReminderMaxDays); break;
        }
    };
    connect(m_reminderUnit, &QComboBox::currentIndexChanged, this, fitCount);
    fitCount();
    auto *add = textButton(u"eventFormReminderAdd"_s, tr("Добавить напоминание"), box);
    connect(add, &QPushButton::clicked, this, &EventForm::addReminder);
    before->setBuddy(m_reminderCount);
    line->addWidget(before);
    line->addWidget(m_reminderCount);
    line->addWidget(m_reminderUnit);
    line->addWidget(add);
    line->addStretch(1);
    layout->addLayout(line);
    return box;
}

QWidget *EventForm::optionsBlock()
{
    auto *box = new QWidget(this);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(theme::space::Xs);
    m_important = checkBox(u"eventFormImportant"_s, tr("Важное событие"), box);
    m_private = checkBox(u"eventFormPrivate"_s, tr("Личное событие (другие видят только занятость)"), box);
    layout->addWidget(m_important);
    layout->addWidget(m_private);
    auto *title = new QLabel(tr("Параметры встречи"), box);
    theme::setTextRole(title, theme::TextRole::Caption);
    layout->addSpacing(theme::space::S);
    layout->addWidget(title);
    m_notify = checkBox(u"eventFormNotify"_s, tr("Уведомлять об ответах участников"), box);
    m_open = checkBox(u"eventFormOpen"_s, tr("Открытая встреча: присоединиться может любой"), box);
    m_hideGuests = checkBox(u"eventFormHideGuests"_s, tr("Скрыть список участников"), box);
    m_allowInvite = checkBox(u"eventFormAllowInvite"_s, tr("Участники могут приглашать других"), box);
    m_reinvite = checkBox(u"eventFormReinvite"_s, tr("Запросить подтверждение участия заново"), box);
    // Asking again only makes sense for an event the attendees have already answered.
    m_reinvite->setVisible(m_editing);
    for (auto *option : {m_notify, m_open, m_hideGuests, m_allowInvite, m_reinvite})
        layout->addWidget(option);
    return box;
}

void EventForm::buildUi()
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *body = new QWidget(scroll);
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(theme::space::Xl, theme::space::Xl, theme::space::Xl, theme::space::L);
    layout->setSpacing(theme::space::L);

    m_name = new QLineEdit(body);
    m_name->setObjectName(u"eventFormName"_s);
    m_name->setAccessibleName(tr("Название"));
    m_name->setPlaceholderText(tr("Например, планёрка"));
    layout->addWidget(field(tr("Название"), m_name));
    layout->addWidget(timeBlock());
    layout->addWidget(zoneBlock());

    auto *repeat = new QWidget(body);
    auto *repeatLayout = new QVBoxLayout(repeat);
    repeatLayout->setContentsMargins(0, 0, 0, 0);
    repeatLayout->setSpacing(theme::space::S);
    auto *repeatLine = new QHBoxLayout;
    repeatLine->setContentsMargins(0, 0, 0, 0);
    // The rule as text (event_text::recurrence): the preview of what the editor below describes.
    m_recurrence = new QLabel(repeat);
    m_recurrence->setObjectName(u"eventFormRecurrence"_s);
    m_recurrence->setTextFormat(Qt::PlainText);
    m_recurrence->setWordWrap(true);
    m_editRule = textButton(u"eventFormRecurrenceEdit"_s, tr("Изменить повторение"), repeat);
    m_editRule->setCheckable(true);
    repeatLine->addWidget(m_recurrence, 1);
    repeatLine->addWidget(m_editRule);
    repeatLayout->addLayout(repeatLine);
    m_ruleEditor = new RecurrenceEditor(repeat);
    m_ruleEditor->setObjectName(u"eventFormRuleEditor"_s);
    m_ruleEditor->hide();
    repeatLayout->addWidget(m_ruleEditor);
    connect(m_editRule, &QPushButton::toggled, m_ruleEditor, [this](bool shown) { m_ruleEditor->setVisible(shown); });
    connect(m_ruleEditor, &RecurrenceEditor::changed, this, &EventForm::updateRecurrenceText);
    layout->addWidget(field(tr("Повторение"), repeat));

    m_calendar = new QComboBox(body);
    m_calendar->setObjectName(u"eventFormCalendar"_s);
    m_calendar->setAccessibleName(tr("Календарь"));
    for (const auto &calendar : writableCalendars(m_calendars))
        m_calendar->addItem(CalendarSidebar::colorIcon(calendar.color), calendar.name, calendar.id);
    layout->addWidget(field(tr("Календарь"), m_calendar));

    m_color = new QComboBox(body);
    m_color->setObjectName(u"eventFormColor"_s);
    m_color->setAccessibleName(tr("Цвет события"));
    m_color->addItem(tr("Цвет календаря"), QString());
    for (const auto &color : CalendarSidebar::colorChoices())
        m_color->addItem(CalendarSidebar::colorIcon(color), color, color);
    layout->addWidget(field(tr("Цвет"), m_color));

    m_attendees = new EntityPicker(tr("Участники"), true, body);
    m_attendees->setObjectName(u"eventFormAttendees"_s);
    layout->addWidget(field(tr("Участники"), m_attendees));
    layout->addWidget(placeBlock());
    layout->addWidget(plannerBlock());
    layout->addWidget(field(tr("Напоминания"), reminderBlock()));
    layout->addWidget(optionsBlock());

    m_description = new TaskDescriptionEditor(body);
    m_description->setObjectName(u"eventFormDescription"_s);
    m_description->setCompactHeight();
    m_description->setUploadEnabled(false); // files of an event come with its attachments (later)
    layout->addWidget(field(tr("Описание"), m_description));
    layout->addStretch(1);
    scroll->setWidget(body);
    outer->addWidget(scroll, 1);

    // Footer: the error, the scope choice of a recurring change, and the buttons.
    auto *footer = new QWidget(this);
    auto *footerLayout = new QVBoxLayout(footer);
    footerLayout->setContentsMargins(theme::space::Xl, theme::space::S, theme::space::Xl, theme::space::L);
    footerLayout->setSpacing(theme::space::S);
    m_error = new QLabel(footer);
    m_error->setObjectName(u"eventFormError"_s);
    m_error->setTextFormat(Qt::PlainText);
    m_error->setWordWrap(true);
    theme::setTextRole(m_error, theme::TextRole::Error);
    m_error->hide();
    footerLayout->addWidget(m_error);
    m_status = new QLabel(footer);
    m_status->setObjectName(u"eventFormStatus"_s);
    m_status->setTextFormat(Qt::PlainText);
    m_status->hide();
    footerLayout->addWidget(m_status);

    // The scope choice of a recurring change (RecurrenceScopeChoice) is put here by showScope.
    m_scope = new QWidget(footer);
    m_scope->setObjectName(u"eventFormScopeBox"_s);
    m_scopeLayout = new QVBoxLayout(m_scope);
    m_scopeLayout->setContentsMargins(0, 0, 0, 0);
    m_scope->hide();
    footerLayout->addWidget(m_scope);

    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->addStretch(1);
    m_cancel = textButton(u"eventFormCancel"_s, tr("Отмена"), footer);
    m_save = textButton(u"eventFormSave"_s, m_editing ? tr("Сохранить") : tr("Создать"), footer);
    m_save->setDefault(true);
    connect(m_cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_save, &QPushButton::clicked, this, &EventForm::save);
    buttons->addWidget(m_cancel);
    buttons->addWidget(m_save);
    footerLayout->addLayout(buttons);
    outer->addWidget(footer);
}

void EventForm::fill()
{
    const auto &event = m_original;
    m_name->setText(event.name);
    const auto zone = event.timeZone.isEmpty() ? systemZone() : event.timeZone;
    const auto endZone = event.endTimeZone.isEmpty() ? zone : event.endTimeZone;
    selectZone(m_zone, zone);
    selectZone(m_endZone, endZone);
    const bool split = endZone != zone;
    {
        const QSignalBlocker block(m_splitZones); // keeps the end's own zone just selected
        m_splitZones->setChecked(split);
    }
    m_endZoneBlock->setHidden(!split);

    // All-day dates are floating: read as stored. Timed ones are shown in the event's own zones.
    const auto start = event.allDay ? event.start : inZone(event.start, zone);
    const auto end = event.allDay ? event.end : inZone(event.end, endZone);
    {
        const QSignalBlocker startDateBlock(m_startDate);
        const QSignalBlocker startTimeBlock(m_startTime);
        m_startDate->setDate(start.date());
        m_startTime->setTime(start.time());
    }
    m_endDate->setDate(end.date());
    m_endTime->setTime(end.time());
    m_lastStart = wall(m_startDate->date(), m_startTime->time());
    {
        const QSignalBlocker block(m_allDay);
        m_allDay->setChecked(event.allDay);
    }
    updateAllDay();

    m_ruleEditor->setRule(event.recurrence, startMoment());
    updateRecurrenceText();

    int calendar = m_calendar->findData(event.sectionId);
    if (calendar < 0 && !event.sectionId.isEmpty()) {
        // The event's calendar is not one the user writes to (a colleague's): it stays where it is.
        const auto known = std::find_if(m_calendars.begin(), m_calendars.end(),
                                        [&](const bx::CalendarSection &s) { return s.id == event.sectionId; });
        m_calendar->addItem(known != m_calendars.end() ? CalendarSidebar::colorIcon(known->color) : QIcon(),
                            known != m_calendars.end() ? known->name : event.sectionId, event.sectionId);
        calendar = m_calendar->count() - 1;
    }
    m_calendar->setCurrentIndex(calendar);

    int color = 0;
    if (!event.color.isEmpty()) {
        for (int i = 1; i < m_color->count(); ++i)
            if (m_color->itemData(i).toString().compare(event.color, Qt::CaseInsensitive) == 0)
                color = i;
        if (color == 0) {
            m_color->addItem(CalendarSidebar::colorIcon(event.color), event.color, event.color);
            color = m_color->count() - 1;
        }
    }
    m_color->setCurrentIndex(color);

    QVector<TaskPerson> people;
    for (const auto &person : event.attendees)
        people.append({person.userId, person.name, {}});
    m_attendees->setPeople(people);

    int room = 0;
    if (!event.locationId.isEmpty()) {
        room = m_room->findData(event.locationId);
        if (room < 0) {
            m_room->addItem(event.location.isEmpty() ? event.locationId : event.location, event.locationId);
            room = m_room->count() - 1;
        }
    } else {
        m_location->setText(event.location);
    }
    m_room->setCurrentIndex(room);
    updateRoom();

    renderReminders();
    m_important->setChecked(event.importance == EventImportance::High);
    m_private->setChecked(event.isPrivate);
    m_notify->setChecked(event.meeting.notify);
    m_open->setChecked(event.meeting.open);
    m_hideGuests->setChecked(event.meeting.hideGuests);
    m_allowInvite->setChecked(event.meeting.allowInvite);
    m_reinvite->setChecked(event.meeting.reinvite);
    m_description->setBbCode(event.description);
}

void EventForm::setPeopleSearch(PeopleSearch search)
{
    m_attendees->setSearchHandler(search);
}

void EventForm::setPeopleResults(const QString &requestId, const QVector<Person> &people)
{
    m_attendees->setResults(requestId, people);
}

void EventForm::updateAllDay()
{
    const bool allDay = m_allDay->isChecked();
    m_startTime->setHidden(allDay);
    m_endTime->setHidden(allDay);
    m_zoneBlock->setHidden(allDay); // all-day dates belong to no zone
    if (allDay) {
        if (m_endDate->date() < m_startDate->date())
            m_endDate->setDate(m_startDate->date());
        return;
    }
    // Back to a timed event: an empty or reversed span becomes a new event's length.
    if (wall(m_endDate->date(), m_endTime->time()) <= wall(m_startDate->date(), m_startTime->time())) {
        const auto end = wall(m_startDate->date(), m_startTime->time()).addSecs(tunables::kNewEventSeconds);
        m_endDate->setDate(end.date());
        m_endTime->setTime(end.time());
    }
}

void EventForm::shiftEnd()
{
    // Moving the start moves the end with it, keeping the length, as the portal's form does.
    const auto start = wall(m_startDate->date(), m_startTime->time());
    if (m_lastStart.isValid() && start.isValid()) {
        const auto end = wall(m_endDate->date(), m_endTime->time()).addSecs(m_lastStart.secsTo(start));
        m_endDate->setDate(end.date());
        m_endTime->setTime(end.time());
    }
    m_lastStart = start;
    // A new rule follows the start (its weekday, its date of the month); the preview names its year.
    if (m_ruleEditor) {
        m_ruleEditor->setStart(startMoment());
        updateRecurrenceText();
    }
}

void EventForm::updateRecurrenceText()
{
    const auto rule = m_ruleEditor->rule();
    m_recurrence->setText(rule.isRecurring() ? event_text::recurrence(rule, m_startDate->date())
                                             : tr("Не повторяется"));
}

void EventForm::setLoadedEvents(const QVector<CalendarEvent> &events)
{
    m_hasExceptions = seriesHasExceptions(m_original, events);
}

QString EventForm::scopeWarning() const
{
    return m_scopeChoice && isChoosingScope() ? m_scopeChoice->warning() : QString();
}

QVector<RecurrenceScope> EventForm::offeredScopes() const
{
    return m_scopeChoice && isChoosingScope() ? m_scopeChoice->scopes() : QVector<RecurrenceScope>();
}

void EventForm::updateRoom()
{
    // A meeting room is the place: the free text is not sent with it.
    const bool room = !m_room->currentData().toString().isEmpty();
    m_location->setEnabled(!room);
}

void EventForm::renderReminders()
{
    while (auto *item = m_reminderRows->takeAt(0)) {
        if (auto *widget = item->widget()) {
            widget->setParent(nullptr);
            widget->deleteLater();
        }
        delete item;
    }
    if (m_reminders.isEmpty()) {
        auto *none = new QLabel(tr("Без напоминаний"), m_reminderList);
        none->setObjectName(u"eventFormNoReminders"_s);
        m_reminderRows->addWidget(none);
        return;
    }
    for (int i = 0; i < m_reminders.size(); ++i) {
        auto *row = new QWidget(m_reminderList);
        row->setObjectName(u"eventFormReminder"_s);
        auto *line = new QHBoxLayout(row);
        line->setContentsMargins(0, 0, 0, 0);
        const auto text = event_text::reminder(m_reminders.at(i));
        auto *label = new QLabel(text, row);
        label->setTextFormat(Qt::PlainText);
        auto *remove = textButton(u"eventFormReminderRemove"_s, tr("Убрать"), row);
        remove->setAccessibleName(tr("Убрать напоминание «%1»").arg(text));
        connect(remove, &QPushButton::clicked, this, [this, i] {
            if (i < m_reminders.size()) {
                m_reminders.removeAt(i);
                renderReminders();
            }
        });
        line->addWidget(label, 1);
        line->addWidget(remove);
        m_reminderRows->addWidget(row);
    }
}

void EventForm::addReminder()
{
    CalendarReminder reminder;
    reminder.kind = CalendarReminder::Kind(m_reminderUnit->currentData().toInt());
    reminder.count = m_reminderCount->value();
    if (!m_reminders.contains(reminder))
        m_reminders.append(reminder);
    renderReminders();
}

QDateTime EventForm::startMoment() const
{
    if (m_allDay->isChecked())
        return QDateTime(m_startDate->date(), QTime(0, 0));
    return atZone(m_startDate->date(), m_startTime->time(), chosenZone(m_zone));
}

QDateTime EventForm::endMoment() const
{
    if (m_allDay->isChecked())
        return QDateTime(m_endDate->date(), QTime(0, 0)); // the last day, inclusive (DATE_TO)
    const auto zone = m_splitZones->isChecked() ? chosenZone(m_endZone) : chosenZone(m_zone);
    return atZone(m_endDate->date(), m_endTime->time(), zone);
}

CalendarEvent EventForm::collect() const
{
    auto event = m_original;
    event.name = m_name->text().trimmed();
    event.allDay = m_allDay->isChecked();
    event.timeZone = chosenZone(m_zone);
    event.endTimeZone = m_splitZones->isChecked() ? chosenZone(m_endZone) : event.timeZone;
    event.start = startMoment();
    event.end = endMoment();
    event.sectionId = m_calendar->currentData().toString();
    event.color = m_color->currentData().toString();

    const auto room = m_room->currentData().toString();
    event.locationId = room;
    event.location = room.isEmpty() ? m_location->text().trimmed() : m_room->currentText();

    // Departments and groups the event was sent to stay; the people are the picker's.
    QStringList codes;
    for (const auto &code : m_original.attendeeCodes)
        if (!isUserCode(code))
            codes.append(code);
    QVector<CalendarAttendee> attendees;
    for (const auto &person : m_attendees->people()) {
        auto status = AttendeeStatus::Pending;
        for (const auto &old : m_original.attendees)
            if (old.userId == person.id)
                status = old.status;
        attendees.append({person.id, person.name, status});
        codes.append(u"U"_s + person.id);
    }
    event.attendees = attendees;
    event.attendeeCodes = codes;
    event.isMeeting = !codes.isEmpty();

    event.recurrence = m_ruleEditor->rule();
    event.reminders = m_reminders;
    if (m_important->isChecked())
        event.importance = EventImportance::High;
    else if (event.importance == EventImportance::High)
        event.importance = EventImportance::Normal;
    event.isPrivate = m_private->isChecked();
    event.meeting.notify = m_notify->isChecked();
    event.meeting.open = m_open->isChecked();
    event.meeting.hideGuests = m_hideGuests->isChecked();
    event.meeting.allowInvite = m_allowInvite->isChecked();
    event.meeting.reinvite = m_editing && m_reinvite->isChecked();
    event.description = m_description->bbCode();
    return event;
}

QString EventForm::validate(const CalendarEvent &event) const
{
    if (event.name.isEmpty())
        return tr("Укажите название события");
    if (event.sectionId.isEmpty())
        return tr("Выберите календарь");
    if (!event.start.isValid() || !event.end.isValid())
        return tr("Укажите начало и окончание");
    if (event.allDay ? event.end.date() < event.start.date() : event.end < event.start)
        return tr("Окончание раньше начала");
    return {};
}

void EventForm::save()
{
    if (isSaving())
        return;
    const auto problem = validate(collect());
    if (!problem.isEmpty()) {
        showError(problem);
        return;
    }
    showError({});
    if (m_editing && m_original.recurrence.isRecurring()) {
        showScope(true);
        return;
    }
    send(RecurrenceScope::This);
}

void EventForm::send(RecurrenceScope scope)
{
    showScope(false);
    const auto event = collect();
    setSaving(true);
    m_request = m_editing ? m_api.updateEvent(m_original, event, scope) : m_api.createEvent(event);
}

void EventForm::setClock(Clock clock)
{
    m_clock = clock ? std::move(clock) : Clock([] { return QDateTime::currentDateTime(); });
}

CalendarBusyQuery EventForm::currentBusyQuery() const
{
    CalendarBusyQuery query;
    // An all-day event takes whole days: the planner of hours has nothing to say about it.
    if (m_allDay->isChecked())
        return query;
    for (const auto &person : m_attendees->people())
        if (!person.id.isEmpty())
            query.userIds.append(person.id);
    query.roomId = m_room->currentData().toString();
    if (query.userIds.isEmpty() && query.roomId.isEmpty())
        return query;
    // The days of the event in its start zone; an end at midnight does not take the day after.
    const auto zone = chosenZone(m_zone);
    const auto first = m_startDate->date();
    auto last = std::max(first, m_endDate->date());
    if (last > first && m_endTime->time() == QTime(0, 0))
        last = last.addDays(-1);
    query.from = atZone(first, QTime(0, 0), zone);
    query.to = atZone(last.addDays(1), QTime(0, 0), zone);
    query.zone = zone;
    query.eventId = m_editing ? m_original.id : QString();
    return query;
}

void EventForm::refreshBusy()
{
    const auto query = currentBusyQuery();
    if (!query.isValid()) {
        m_busyRequest.clear();
        m_busyQuery = {};
        m_busy = {};
        m_busyReady = false;
        m_busyFailure.clear();
        m_freeSlotNote.clear();
        m_plannerBlock->hide();
        return;
    }
    m_plannerBlock->show();
    if (query != m_busyQuery) {
        m_busyQuery = query;
        m_busy = {};
        m_busyReady = false;
        m_busyFailure.clear();
        m_freeSlotNote.clear();
        m_busyRequest = m_api.requestBusy(query);
    }
    showBusy();
}

void EventForm::showBusy()
{
    const auto start = startMoment();
    const auto end = endMoment();
    // The span: the event's days, narrowed to the portal's working day around the meeting.
    auto from = m_busyQuery.from;
    auto to = m_busyQuery.to;
    const auto zone = zoneOf(m_busyQuery.zone);
    if (m_busyReady && m_busy.hasWorkDay() && from.isValid()) {
        const auto local = [&zone](const QDateTime &moment) { return zone.isValid() ? moment.toTimeZone(zone) : moment; };
        auto open = atZone(local(from).date(), m_busy.workDayStart, m_busyQuery.zone);
        auto close = atZone(local(to).date().addDays(-1), m_busy.workDayEnd, m_busyQuery.zone);
        if (start.isValid() && start < open)
            open = std::max(from, start);
        if (end.isValid() && close < end)
            close = std::min(to, end);
        if (open < close) {
            from = open;
            to = close;
        }
    }
    m_planner->setSpan(from, to, zone);
    m_planner->setRows(m_busy.rows);
    m_planner->setMeeting(start, end);

    const auto warning = busyWarningText();
    m_busyWarning->setText(warning);
    m_busyWarning->setHidden(warning.isEmpty());
    const auto note = busyNoteText();
    m_busyNote->setText(note);
    m_busyNote->setHidden(note.isEmpty());
    m_firstFree->setEnabled(m_busyReady);
}

QString EventForm::busyWarningText() const
{
    return m_busyReady ? busyWarning(m_busy, startMoment(), endMoment()) : QString();
}

QString EventForm::busyNoteText() const
{
    if (!m_busyQuery.isValid())
        return {};
    if (!m_busyRequest.isEmpty())
        return tr("Загружается занятость…");
    if (!m_busyFailure.isEmpty())
        return m_busyFailure;
    QStringList notes;
    if (m_busyReady && m_busy.limitExceeded) {
        // The portal's own limit (maxPlannerUsers): the client sets none.
        notes.append(m_busy.maxPlannerUsers > 0
                         ? tr("Занятость показана не для всех участников: портал показывает не больше %1")
                               .arg(m_busy.maxPlannerUsers)
                         : tr("Занятость показана не для всех участников"));
    }
    if (m_busyReady && !m_busy.hasWorkDay())
        notes.append(tr("Рабочие часы портала неизвестны: свободное время ищется по всему дню"));
    if (!m_freeSlotNote.isEmpty())
        notes.append(m_freeSlotNote);
    return notes.join(u'\n');
}

void EventForm::findFirstFree()
{
    if (!m_busyReady || !m_busyQuery.isValid())
        return;
    const auto start = startMoment();
    const auto end = endMoment();
    const qint64 length = start.isValid() && end.isValid() && start < end ? start.secsTo(end) : tunables::kNewEventSeconds;
    // From the start of the shown day; today, from now on (rounded up to the minute).
    auto from = m_busyQuery.from;
    const auto now = m_clock();
    if (from < now && now < m_busyQuery.to) {
        from = now.addMSecs(-(now.time().msecsSinceStartOfDay() % 60000));
        if (from < now)
            from = from.addSecs(60);
    }
    const auto zone = zoneOf(m_busyQuery.zone);
    const auto slot = firstFreeSlot(m_busy, from, m_busyQuery.to, length, zone);
    if (!slot) {
        m_freeSlotNote = m_busy.hasWorkDay() ? tr("В рабочее время этого дня нет свободного интервала такой длины")
                                             : tr("В этот день нет свободного интервала такой длины");
        showBusy();
        return;
    }
    m_freeSlotNote.clear();
    const auto local = zone.isValid() ? slot->toTimeZone(zone) : *slot;
    // The end follows the start (shiftEnd); the planner redraws from the fields' signals.
    m_startDate->setDate(local.date());
    m_startTime->setTime(local.time());
    showBusy();
}

void EventForm::fillNamesFromBusy()
{
    // A meeting from a chat names its people by id only: the planner knows their names.
    auto people = m_attendees->people();
    bool changed = false;
    for (auto &person : people) {
        if (!person.name.isEmpty())
            continue;
        for (const auto &row : std::as_const(m_busy.rows)) {
            if (row.owner == BusyOwner::Person && row.id == person.id && !row.name.isEmpty()) {
                person.name = row.name;
                changed = true;
            }
        }
    }
    if (changed)
        m_attendees->setPeople(people);
}

QString EventForm::errorText() const
{
    return m_error->isHidden() ? QString() : m_error->text();
}

bool EventForm::isChoosingScope() const
{
    return !m_scope->isHidden();
}

void EventForm::showError(const QString &text)
{
    m_error->setText(text);
    m_error->setHidden(text.isEmpty());
}

void EventForm::showScope(bool shown)
{
    if (shown) {
        // Built afresh for each save: the options depend on the fields. A changed rule means nothing for
        // one day of a series («Только это» makes an exception and ignores the rule), so it is not offered.
        delete m_scopeChoice;
        const bool ruleChanged = !(m_ruleEditor->rule() == m_original.recurrence);
        m_scopeChoice = new RecurrenceScopeChoice(u"eventFormScope"_s, tr("Событие повторяется. Изменить:"),
                                                  RecurrenceScopeChoice::scopeOptions(!ruleChanged), m_scope);
        // The whole series overwrites the days changed on their own (calendar-live.md, «Повторы»).
        if (m_hasExceptions)
            m_scopeChoice->setWarning(RecurrenceScopeChoice::exceptionsWarning());
        connect(m_scopeChoice, &RecurrenceScopeChoice::chosen, this, &EventForm::send);
        connect(m_scopeChoice, &RecurrenceScopeChoice::cancelled, this, [this] { showScope(false); });
        m_scopeLayout->addWidget(m_scopeChoice);
    }
    m_scope->setHidden(!shown);
    m_save->setEnabled(!shown && !isSaving());
}

void EventForm::setSaving(bool saving)
{
    m_status->setText(saving ? tr("Сохраняется…") : QString());
    m_status->setHidden(!saving);
    m_save->setEnabled(!saving && m_scope->isHidden());
}

} // namespace bx::ui
