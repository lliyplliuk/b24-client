#include "ui/calendar/calendar_panel.h"

#include "ui/calendar/calendar_grid_items.h"
#include "ui/universal/agenda_list.h"
#include "ui/universal/month_grid.h"
#include "ui/universal/time_grid.h"
#include "ui/widget_role.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace bx::ui {

namespace {

enum Page { GridPage, ErrorPage };

QString emptyText(CalendarViewMode mode)
{
    switch (mode) {
    case CalendarViewMode::Day: return QStringLiteral("В этот день событий нет");
    case CalendarViewMode::Week: return QStringLiteral("На этой неделе событий нет");
    case CalendarViewMode::Month: return QStringLiteral("В этом месяце событий нет");
    case CalendarViewMode::List: return QStringLiteral("Событий нет");
    }
    return {};
}

QPushButton *toolButton(const QString &text, const QString &name, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setAccessibleName(name);
    button->setToolTip(name);
    button->setFocusPolicy(Qt::TabFocus);
    return button;
}

} // namespace

CalendarPanel::CalendarPanel(CalendarApi *api, const CalendarCulture &culture, QWidget *parent, Clock clock)
    : QWidget(parent)
    , m_api(api)
    , m_culture(culture)
    , m_clock(clock ? std::move(clock) : Clock([] { return QDateTime::currentDateTime(); }))
    , m_period(CalendarViewMode::Week, m_clock().date(), culture)
{
    setObjectName(QStringLiteral("calendarPanel"));
    buildUi();
    connect(m_api, &CalendarApi::eventsLoaded, this, &CalendarPanel::onEventsLoaded);
    connect(m_api, &CalendarApi::calendarsLoaded, this, &CalendarPanel::onCalendarsLoaded);
    connect(m_api, &CalendarApi::loadFailed, this, &CalendarPanel::onLoadFailed);
    connect(m_api, &CalendarApi::calendarsChanged, this, &CalendarPanel::requestCalendars);
    connect(m_api, &CalendarApi::eventsChanged, this, &CalendarPanel::requestEvents);
    connect(m_api, &CalendarApi::actionFailed, this, [this](const QString &, CalendarAction action, const QString &) {
        if (action == CalendarAction::SetCalendarVisible)
            requestCalendars();
    });
    showPeriod();
    refreshClock();
}

void CalendarPanel::buildUi()
{
    auto *toolbar = new QHBoxLayout;
    toolbar->setContentsMargins(16, 12, 16, 10);
    toolbar->setSpacing(6);
    auto *create = toolButton(QStringLiteral("Создать"), QStringLiteral("Создать событие"), this);
    create->setObjectName(QStringLiteral("primary"));
    toolbar->addWidget(create);
    toolbar->addSpacing(8);
    auto *today = toolButton(QStringLiteral("Сегодня"), QStringLiteral("Сегодня"), this);
    auto *back = toolButton(QStringLiteral("‹"), QStringLiteral("Назад"), this);
    auto *forward = toolButton(QStringLiteral("›"), QStringLiteral("Вперёд"), this);
    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("sectionTitle"));
    m_title->setAccessibleName(QStringLiteral("Период"));
    toolbar->addWidget(today);
    toolbar->addWidget(back);
    toolbar->addWidget(forward);
    toolbar->addSpacing(8);
    toolbar->addWidget(m_title, 1);

    m_modes = new QButtonGroup(this);
    m_modes->setExclusive(true);
    for (const auto &[mode, text] : {std::pair{CalendarViewMode::Day, QStringLiteral("День")},
                                     std::pair{CalendarViewMode::Week, QStringLiteral("Неделя")},
                                     std::pair{CalendarViewMode::Month, QStringLiteral("Месяц")},
                                     std::pair{CalendarViewMode::List, QStringLiteral("Список")}}) {
        auto *button = toolButton(text, text, this);
        button->setCheckable(true);
        theme::setRole(button, theme::Role::Segment);
        m_modes->addButton(button, int(mode));
        toolbar->addWidget(button);
    }

    connect(create, &QPushButton::clicked, this, [this] { emit eventCreateRequested(nextHour(), false); });
    connect(today, &QPushButton::clicked, this, &CalendarPanel::goToday);
    connect(back, &QPushButton::clicked, this, [this] { setPeriod(m_period.previous()); });
    connect(forward, &QPushButton::clicked, this, [this] { setPeriod(m_period.next()); });
    connect(m_modes, &QButtonGroup::idClicked, this, [this](int mode) { setViewMode(CalendarViewMode(mode)); });

    const auto open = [this](const QString &key) {
        for (const auto &event : std::as_const(m_events)) {
            if (event.instanceKey() == key)
                return emit eventOpenRequested(event);
        }
    };
    m_grid = new TimeGrid(this);
    m_grid->setTimeFormat(m_culture.timeFormat);
    m_grid->setNames(m_culture.names);
    connect(m_grid, &TimeGrid::itemActivated, this, open);
    connect(m_grid, &TimeGrid::createRequested, this, &CalendarPanel::eventCreateRequested);

    m_month = new MonthGrid(this);
    m_month->setTimeFormat(m_culture.timeFormat);
    m_month->setNames(m_culture.names);
    connect(m_month, &MonthGrid::itemActivated, this, open);
    connect(m_month, &MonthGrid::createRequested, this, &CalendarPanel::eventCreateRequested);
    connect(m_month, &MonthGrid::dayActivated, this,
            [this](const QDate &day) { setPeriod(CalendarPeriod(CalendarViewMode::Day, day, m_culture)); });

    m_agenda = new AgendaList(this);
    m_agenda->setZone(m_culture.zone);
    m_agenda->setTimeFormat(m_culture.timeFormat);
    m_agenda->setNames(m_culture.names);
    connect(m_agenda, &AgendaList::itemActivated, this, open);
    connect(m_agenda, &AgendaList::edgeReached, this, &CalendarPanel::requestMore);

    m_views = new QStackedWidget(this);
    m_views->addWidget(m_grid);
    m_views->addWidget(m_month);
    m_views->addWidget(m_agenda);

    m_empty = new QLabel(this);
    m_empty->setObjectName(QStringLiteral("calendarEmpty"));
    theme::setRole(m_empty, theme::Role::EmptyState);
    m_empty->setContentsMargins(16, 0, 16, 6);
    m_empty->hide();
    auto *gridPage = new QWidget(this);
    auto *gridLayout = new QVBoxLayout(gridPage);
    gridLayout->setContentsMargins(0, 0, 0, 0);
    gridLayout->setSpacing(0);
    gridLayout->addWidget(m_empty);
    gridLayout->addWidget(m_views, 1);

    auto *errorPage = new QWidget(this);
    m_error = new QLabel(errorPage);
    theme::setRole(m_error, theme::Role::EmptyState);
    m_error->setAlignment(Qt::AlignCenter);
    m_error->setWordWrap(true);
    m_retry = new QPushButton(QStringLiteral("Повторить"), errorPage);
    m_retry->setObjectName(QStringLiteral("primary"));
    m_retry->setAccessibleName(QStringLiteral("Повторить"));
    connect(m_retry, &QPushButton::clicked, this, [this] { reload(!m_calendarsRead); });
    auto *errorLayout = new QVBoxLayout(errorPage);
    errorLayout->addStretch();
    errorLayout->addWidget(m_error);
    errorLayout->addWidget(m_retry, 0, Qt::AlignHCenter);
    errorLayout->addStretch();

    m_body = new QStackedWidget(this);
    m_body->addWidget(gridPage);
    m_body->addWidget(errorPage);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(toolbar);
    layout->addWidget(m_body, 1);

    m_minute = new QTimer(this);
    m_minute->setSingleShot(true);
    connect(m_minute, &QTimer::timeout, this, &CalendarPanel::refreshClock);
}

void CalendarPanel::reload(bool withCalendars)
{
    m_reading = true;
    m_failed = false;
    m_body->setCurrentIndex(GridPage);
    if (withCalendars || (!m_calendarsRead && m_calendarsRequest.isEmpty()))
        requestCalendars();
    requestEvents();
    if (!m_scrolled) {
        m_scrolled = true;
        m_grid->scrollToTime(m_culture.workdayStart);
    }
}

void CalendarPanel::resetAccount()
{
    m_reading = false;
    m_eventsRequest.clear();
    for (auto &request : m_moreRequest)
        request.clear();
    m_listFrom = m_listTo = QDate();
    m_calendarsRequest.clear();
    m_events.clear();
    m_calendars.clear();
    m_calendarsRead = false;
    m_eventsRead = false;
    m_failed = false;
    m_scrolled = false;
    m_body->setCurrentIndex(GridPage);
    m_period = m_period.at(m_clock().date());
    showPeriod();
    showItems();
    emit calendarsUpdated(m_calendars);
}

void CalendarPanel::setActive(bool active)
{
    m_active = active;
    refreshClock();
}

void CalendarPanel::setPeriod(const CalendarPeriod &period)
{
    const bool modeChanged = period.mode() != m_period.mode();
    const bool sameDays = !modeChanged && period.days() == m_period.days();
    m_period = period;
    if (!sameDays)
        m_failed = false; // a new range is read afresh; its answer decides what is shown
    showPeriod();
    if (modeChanged)
        emit viewModeChanged(m_period.mode());
    if (sameDays)
        return;
    // Another range: the old events are not shown while the new ones load. The list starts over.
    m_events.clear();
    m_eventsRead = false;
    for (auto &request : m_moreRequest)
        request.clear();
    m_listFrom = m_listTo = QDate();
    showItems();
    if (m_reading)
        requestEvents();
}

void CalendarPanel::setViewMode(CalendarViewMode mode)
{
    setPeriod(m_period.withMode(mode));
}

void CalendarPanel::goToday()
{
    const QDate today = m_clock().date();
    if (isList() && m_listFrom.isValid() && today >= m_listFrom && today < m_listTo) {
        m_agenda->scrollToDay(today);
        return;
    }
    m_scrollToToday = true;
    const auto target = m_period.at(today);
    if (isList() && target.days() == m_period.days()) {
        // Today's month is being read: the list opens on today when the answer comes.
        return;
    }
    setPeriod(target);
}

QDateTime CalendarPanel::nextHour() const
{
    const auto now = m_culture.zone.isValid() ? m_clock().toTimeZone(m_culture.zone) : m_clock().toLocalTime();
    const QTime hour(now.time().hour(), 0);
    const auto start = m_culture.zone.isValid() ? QDateTime(now.date(), hour, m_culture.zone) : QDateTime(now.date(), hour);
    return start.addSecs(3600);
}

bool CalendarPanel::clockRunning() const
{
    return m_minute->isActive();
}

bool CalendarPanel::hasError() const
{
    return m_body->currentIndex() == ErrorPage;
}

QString CalendarPanel::errorText() const
{
    return hasError() ? m_error->text() : QString();
}

void CalendarPanel::requestEvents()
{
    // The list reads again everything it has; the other views, their period.
    m_requested = isList() && m_listFrom.isValid() ? CalendarRange{m_listFrom, m_listTo, m_culture.zone}
                                                   : m_period.range();
    m_eventsRequest = m_api->requestEvents(m_requested);
}

void CalendarPanel::requestMore(bool past)
{
    const int side = past ? 0 : 1;
    if (!isList() || !m_listFrom.isValid() || !m_moreRequest[side].isEmpty() || !m_eventsRequest.isEmpty() || m_failed)
        return;
    // A month view's range next to what is read, cut where the read days begin or end.
    const auto month = CalendarPeriod(CalendarViewMode::List, past ? m_listFrom.addDays(-1) : m_listTo, m_culture).range();
    m_moreRange[side] = past ? CalendarRange{month.from, m_listFrom, m_culture.zone}
                             : CalendarRange{m_listTo, month.to, m_culture.zone};
    m_moreRequest[side] = m_api->requestEvents(m_moreRange[side]);
}

void CalendarPanel::requestCalendars()
{
    m_calendarsRequest = m_api->requestCalendars();
}

void CalendarPanel::onEventsLoaded(const QString &requestId, const CalendarRange &, const QVector<CalendarEvent> &events)
{
    if (const int side = requestId == m_moreRequest[0] ? 0 : requestId == m_moreRequest[1] ? 1 : -1; side >= 0) {
        m_moreRequest[side].clear();
        // Days already read are not taken twice: an event over the edge comes back in both answers.
        for (const auto &event : events) {
            const auto key = event.instanceKey();
            const bool known = std::any_of(m_events.cbegin(), m_events.cend(),
                                           [&](const CalendarEvent &other) { return other.instanceKey() == key; });
            if (!known)
                m_events.append(event);
        }
        m_listFrom = std::min(m_listFrom, m_moreRange[side].from);
        m_listTo = std::max(m_listTo, m_moreRange[side].to);
        showItems();
        return;
    }
    if (requestId != m_eventsRequest)
        return; // an answer to an older request: a newer one is on its way
    m_eventsRequest.clear();
    m_events = events;
    m_eventsRead = true;
    m_failed = false;
    const bool firstPortion = isList() && !m_listFrom.isValid();
    if (isList()) {
        m_listFrom = m_requested.from;
        m_listTo = m_requested.to;
    }
    showItems();
    if (firstPortion || (isList() && m_scrollToToday)) {
        // A new list opens on today when it has today, else on its first day.
        const QDate today = m_clock().date();
        if (today >= m_listFrom && today < m_listTo)
            m_agenda->scrollToDay(today);
        else
            m_agenda->scrollToTop();
    }
    m_scrollToToday = false;
}

void CalendarPanel::onCalendarsLoaded(const QString &requestId, const QVector<bx::CalendarSection> &calendars)
{
    if (requestId != m_calendarsRequest)
        return;
    m_calendarsRequest.clear();
    m_calendars = calendars;
    m_calendarsRead = true;
    showItems();
    emit calendarsUpdated(m_calendars);
}

void CalendarPanel::setCalendarVisible(const QString &calendarId, bool visible)
{
    for (auto &calendar : m_calendars)
        if (calendar.id == calendarId)
            calendar.visible = visible;
    showItems();
    emit calendarsUpdated(m_calendars);
}

void CalendarPanel::showDate(const QDate &date)
{
    setPeriod(m_period.at(date));
}

void CalendarPanel::onLoadFailed(const QString &requestId, const QString &detail)
{
    if (requestId.isEmpty())
        return;
    if (requestId == m_eventsRequest)
        m_eventsRequest.clear();
    else if (requestId == m_moreRequest[0])
        m_moreRequest[0].clear();
    else if (requestId == m_moreRequest[1])
        m_moreRequest[1].clear();
    else if (requestId == m_calendarsRequest)
        m_calendarsRequest.clear();
    else
        return;
    showError(detail);
}

void CalendarPanel::showPeriod()
{
    m_title->setText(m_period.title());
    if (auto *button = m_modes->button(int(m_period.mode())))
        button->setChecked(true);
    switch (m_period.mode()) {
    case CalendarViewMode::Day:
    case CalendarViewMode::Week:
        m_grid->setDays(m_period.days(), m_culture.zone);
        m_views->setCurrentWidget(m_grid);
        break;
    case CalendarViewMode::Month:
        m_month->setDays(m_period.days(), m_period.monthStart(), m_culture.zone);
        m_views->setCurrentWidget(m_month);
        break;
    case CalendarViewMode::List:
        m_views->setCurrentWidget(m_agenda);
        break;
    }
}

void CalendarPanel::showItems()
{
    const auto items = calendarGridItems(m_events, m_calendars);
    switch (m_period.mode()) {
    case CalendarViewMode::Day:
    case CalendarViewMode::Week: m_grid->setItems(items); break;
    case CalendarViewMode::Month: m_month->setItems(items); break;
    case CalendarViewMode::List:
        m_agenda->setItems(items, m_listFrom.isValid() ? m_listFrom : m_period.range().from,
                           m_listFrom.isValid() ? m_listTo : m_period.range().to);
        break;
    }
    m_empty->setText(emptyText(m_period.mode()));
    m_empty->setVisible(m_eventsRead && items.isEmpty());
    if (!m_failed)
        m_body->setCurrentIndex(GridPage);
}

void CalendarPanel::showError(const QString &detail)
{
    m_failed = true;
    m_error->setText(detail.isEmpty() ? QStringLiteral("Не удалось загрузить календарь.")
                                      : QStringLiteral("Не удалось загрузить календарь: %1").arg(detail));
    m_body->setCurrentIndex(ErrorPage);
}

void CalendarPanel::refreshClock()
{
    const auto now = m_clock();
    m_grid->setNow(now);
    m_month->setNow(now);
    m_agenda->setToday(m_culture.zone.isValid() ? now.toTimeZone(m_culture.zone).date() : now.date());
    // The line moves with the clock while the section is on screen: at the next whole minute. A hidden
    // or minimized window stops it; the shell calls refreshClock again when the window comes back.
    const auto *top = window();
    if (m_active && top->isVisible() && !top->isMinimized())
        m_minute->start((60 - now.time().second()) * 1000);
    else
        m_minute->stop();
}

} // namespace bx::ui
