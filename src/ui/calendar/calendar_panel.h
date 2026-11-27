#pragma once

#include "core/calendar/calendar_api.h"
#include "ui/calendar/calendar_period.h"

#include <QDateTime>
#include <QWidget>

#include <functional>

class QButtonGroup;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTimer;

namespace bx::ui {

class AgendaList;
class MonthGrid;
class TimeGrid;

// The calendar's views: a toolbar (today, back, forward, day/week/month/list, period title) over a
// TimeGrid (day, week), a MonthGrid (month) or an AgendaList (list). It reads the visible range from
// CalendarApi and keeps only the answer to its latest request; a failed read shows the reason and
// «Повторить». The list reads the month's range first, then a month's range more before or after
// what it has whenever it is scrolled to an edge; each answer joins the list without duplicates.
class CalendarPanel final : public QWidget {
    Q_OBJECT
public:
    using Clock = std::function<QDateTime()>;

    CalendarPanel(CalendarApi *api, const CalendarCulture &culture, QWidget *parent = nullptr,
                  Clock clock = {});

    // Reads the visible range again; calendars too when withCalendars or not read yet.
    void reload(bool withCalendars = false);
    void resetAccount();
    void setActive(bool active);
    // Moves the current-time line to now and runs its minute timer only while the panel is the
    // active section of a visible, not minimized window (Section::windowStateChanged).
    void refreshClock();
    bool clockRunning() const;

    const CalendarPeriod &period() const { return m_period; }
    void setPeriod(const CalendarPeriod &period);
    void setViewMode(CalendarViewMode mode);
    bool hasError() const;
    QString errorText() const;
    const QVector<CalendarEvent> &events() const { return m_events; }
    TimeGrid *grid() const { return m_grid; }
    const QVector<bx::CalendarSection> &calendars() const { return m_calendars; }

    // Hides or shows one calendar's events at once, before the portal confirms (the sidebar checkbox).
    // A failed action reads the calendars again, which puts the portal's state back.
    void setCalendarVisible(const QString &calendarId, bool visible);
    // Shows the period of the given date in the current mode (the sidebar mini-calendar).
    void showDate(const QDate &date);
    MonthGrid *monthGrid() const { return m_month; }
    AgendaList *agenda() const { return m_agenda; }

signals:
    // The view mode changed (the switch, «ещё N» opening a day): the section remembers it.
    void viewModeChanged(bx::ui::CalendarViewMode mode);
    void eventOpenRequested(const bx::CalendarEvent &event);
    // A double click on a free slot or day of a grid (its time), or «Создать» (the next whole hour).
    void eventCreateRequested(const QDateTime &start, bool allDay);
    // The calendars as the panel knows them: read, or changed by setCalendarVisible.
    void calendarsUpdated(const QVector<bx::CalendarSection> &calendars);

private:
    void buildUi();
    void requestEvents();
    void requestMore(bool past);
    void goToday();
    // The start «Создать» offers: the next whole hour in the viewer's zone.
    QDateTime nextHour() const;
    bool isList() const { return m_period.mode() == CalendarViewMode::List; }
    void requestCalendars();
    void onEventsLoaded(const QString &requestId, const CalendarRange &range, const QVector<CalendarEvent> &events);
    void onCalendarsLoaded(const QString &requestId, const QVector<bx::CalendarSection> &calendars);
    void onLoadFailed(const QString &requestId, const QString &detail);
    void showPeriod();
    void showItems();
    void showError(const QString &detail);

    CalendarApi *m_api;
    CalendarCulture m_culture;
    Clock m_clock;
    CalendarPeriod m_period;
    QString m_eventsRequest;
    CalendarRange m_requested;   // what m_eventsRequest reads
    // The list's reads of a portion before ([0]) and after ([1]) what it has, one at a time each way.
    QString m_moreRequest[2];
    CalendarRange m_moreRange[2];
    QDate m_listFrom, m_listTo;  // the days the list has read, [from, to); invalid — none yet
    bool m_scrollToToday = false;
    QString m_calendarsRequest;
    QVector<CalendarEvent> m_events;
    QVector<bx::CalendarSection> m_calendars;
    bool m_calendarsRead = false;
    bool m_eventsRead = false;
    bool m_failed = false; // the last reload failed: the error page stays until the next one
    bool m_active = false;
    bool m_reading = false; // reload() was called: a new period is read at once
    bool m_scrolled = false;

    QLabel *m_title = nullptr;
    QButtonGroup *m_modes = nullptr;
    QStackedWidget *m_body = nullptr;
    QStackedWidget *m_views = nullptr;
    QLabel *m_empty = nullptr;
    QLabel *m_error = nullptr;
    QPushButton *m_retry = nullptr;
    TimeGrid *m_grid = nullptr;
    MonthGrid *m_month = nullptr;
    AgendaList *m_agenda = nullptr;
    QTimer *m_minute = nullptr;
};

} // namespace bx::ui
