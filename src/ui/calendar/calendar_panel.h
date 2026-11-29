#pragma once

#include "core/calendar/calendar_api.h"
#include "ui/calendar/calendar_period.h"

#include <QDateTime>
#include <QPointer>
#include <QWidget>
#include <QMenu>

#include <functional>

class QButtonGroup;
class QHBoxLayout;
class QResizeEvent;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTimer;

namespace bx::ui {

class AgendaList;
class MonthGrid;
class TaskPickerValueLabel;
class TimeGrid;

// The calendar's views: a toolbar (today, back, forward, day/week/month/list, period title) over a
// TimeGrid (day, week), a MonthGrid (month) or an AgendaList (list). It reads the visible range from
// CalendarApi and keeps only the answer to its latest request; a failed read shows the reason and
// «Повторить». The list reads the month's range first, then a month's range more before or after
// what it has whenever it is scrolled to an edge; each answer joins the list without duplicates.
// An event the user may change is dragged in the grids (another time, day or end): a recurring one asks
// «только это / это и следующие / все» in a bar over the views, then CalendarApi::moveEvent; the
// grid's ghost stays until the moved event is read back, an error puts it back and shows the reason.
// A right click on an event opens its menu: «Открыть», and «Изменить», «Удалить» when it may be
// changed; a deletion asks in the same bar (to confirm, or the scope of a recurring event).
class CalendarPanel final : public QWidget {
    Q_OBJECT
public:
    // The width at which the toolbar holds the buttons and the whole period title on one line.
    int wholeToolbarWidth() const;
    using Clock = std::function<QDateTime()>;

    CalendarPanel(CalendarApi *api, const CalendarCulture &culture, QWidget *parent = nullptr,
                  Clock clock = {});

    // Reads the visible range again; calendars too when withCalendars or not read yet.
    void reload(bool withCalendars = false);
    void resetAccount();
    // The portal answered with another culture: formats, zone and first day change, the range is read again.
    void setCulture(const CalendarCulture &culture);
    void setActive(bool active);
    // Moves the current-time line to now and runs its minute timer only while the panel is the
    // active section of a visible, not minimized window (Section::windowStateChanged).
    void refreshClock();
    bool clockRunning() const;
    // The date the clock shows (in the portal's zone); todayChanged tells when it moves on.
    QDate today() const { return m_today; }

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
    // The bar over the views with the scope choice, a deletion's confirmation or an action's error.
    QWidget *prompt() const { return m_prompt; }
    QMenu *itemMenu() const { return m_menu; }
    // The start «Создать» offers: the next whole hour in the viewer's zone (also a meeting from a chat).
    QDateTime nextHour() const;

protected:
    void resizeEvent(QResizeEvent *event) override;

signals:
    void todayChanged(const QDate &today);
    // The view mode changed (the switch, «ещё N» opening a day): the section remembers it.
    void viewModeChanged(bx::ui::CalendarViewMode mode);
    void eventOpenRequested(const bx::CalendarEvent &event);
    // «Изменить» in an event's menu.
    void eventEditRequested(const bx::CalendarEvent &event);
    // A double click on a free slot or day of a grid (its time), or «Создать» (the next whole hour).
    void eventCreateRequested(const QDateTime &start, bool allDay);
    // The calendars as the panel knows them: read, or changed by setCalendarVisible.
    void calendarsUpdated(const QVector<bx::CalendarSection> &calendars);

private:
    void buildUi();
    void fitToolbar();
    int buttonsWidth(bool withModes) const;
    void requestEvents();
    void requestMore(bool past);
    void goToday();
    bool isList() const { return m_period.mode() == CalendarViewMode::List; }
    void requestCalendars();
    void onEventsLoaded(const QString &requestId, const CalendarRange &range, const QVector<CalendarEvent> &events);
    void onCalendarsLoaded(const QString &requestId, const QVector<bx::CalendarSection> &calendars);
    void onLoadFailed(const QString &requestId, const QString &detail);
    void showPeriod();
    void showItems();
    void showError(const QString &detail);
    const CalendarEvent *findEvent(const QString &key) const;
    void onMoveRequested(const QString &key, const QDateTime &start, const QDateTime &end);
    void sendMove(RecurrenceScope scope);
    void showItemMenu(const QString &key, const QPoint &globalPos);
    void askDelete(const CalendarEvent &event);
    void onActionFinished(const QString &requestId);
    void onActionFailed(const QString &requestId, const QString &detail);
    void setPrompt(QWidget *content);
    void setPromptStatus(const QString &text);
    void showPromptError(const QString &text);
    void clearPrompt();
    void endMove();
    // A new period or account: a pending move and the bar's question go.
    void dropInteraction();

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
    QDate m_today;
    QHBoxLayout *m_toolbar = nullptr;
    QHBoxLayout *m_titleRow = nullptr;
    int m_titleIndex = 0;
    bool m_titleBelow = false;
    bool m_modesBelow = false;
    QWidget *m_modeBar = nullptr;

    TaskPickerValueLabel *m_title = nullptr;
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
    QWidget *m_prompt = nullptr;
    QPointer<QWidget> m_promptContent;
    QPointer<QMenu> m_menu;

    CalendarEvent m_moving;   // the event being moved, as it was read
    QDateTime m_moveStart, m_moveEnd;
    QString m_moveRequest;
    bool m_moveLanded = false; // the move is done: the ghost goes when the events are read back
    QString m_deleteRequest;
};

} // namespace bx::ui
