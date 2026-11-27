#include "ui/calendar/calendar_panel.h"

#include "ui/calendar/calendar_grid_items.h"
#include "ui/universal/time_grid.h"
#include "ui/widget_role.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace bx::ui {

namespace {

enum Page { GridPage, ErrorPage };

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
                                     std::pair{CalendarViewMode::Week, QStringLiteral("Неделя")}}) {
        auto *button = toolButton(text, text, this);
        button->setCheckable(true);
        theme::setRole(button, theme::Role::Segment);
        m_modes->addButton(button, int(mode));
        toolbar->addWidget(button);
    }

    connect(today, &QPushButton::clicked, this, [this] { setPeriod(m_period.at(m_clock().date())); });
    connect(back, &QPushButton::clicked, this, [this] { setPeriod(m_period.previous()); });
    connect(forward, &QPushButton::clicked, this, [this] { setPeriod(m_period.next()); });
    connect(m_modes, &QButtonGroup::idClicked, this,
            [this](int mode) { setPeriod(m_period.withMode(CalendarViewMode(mode))); });

    m_grid = new TimeGrid(this);
    m_grid->setTimeFormat(m_culture.timeFormat);
    m_grid->setNames(m_culture.names);
    connect(m_grid, &TimeGrid::itemActivated, this, [this](const QString &key) {
        for (const auto &event : std::as_const(m_events)) {
            if (event.instanceKey() == key)
                return emit eventOpenRequested(event);
        }
    });
    connect(m_grid, &TimeGrid::createRequested, this, &CalendarPanel::eventCreateRequested);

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
    gridLayout->addWidget(m_grid, 1);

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
    m_eventsRequest.clear();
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
    const bool sameDays = period.days() == m_period.days();
    m_period = period;
    if (!sameDays)
        m_failed = false; // a new range is read afresh; its answer decides what is shown
    showPeriod();
    if (sameDays)
        return;
    // Another range: the old events are not shown while the new ones load.
    m_events.clear();
    m_eventsRead = false;
    showItems();
    requestEvents();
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
    m_eventsRequest = m_api->requestEvents(m_period.range());
}

void CalendarPanel::requestCalendars()
{
    m_calendarsRequest = m_api->requestCalendars();
}

void CalendarPanel::onEventsLoaded(const QString &requestId, const CalendarRange &, const QVector<CalendarEvent> &events)
{
    if (requestId != m_eventsRequest)
        return; // an answer to an older request: a newer one is on its way
    m_eventsRequest.clear();
    m_events = events;
    m_eventsRead = true;
    m_failed = false;
    showItems();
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
    m_grid->setDays(m_period.days(), m_culture.zone);
}

void CalendarPanel::showItems()
{
    const auto items = calendarGridItems(m_events, m_calendars);
    m_grid->setItems(items);
    m_empty->setText(m_period.mode() == CalendarViewMode::Day ? QStringLiteral("В этот день событий нет")
                                                              : QStringLiteral("На этой неделе событий нет"));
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
    // The line moves with the clock while the section is on screen: at the next whole minute. A hidden
    // or minimized window stops it; the shell calls refreshClock again when the window comes back.
    const auto *top = window();
    if (m_active && top->isVisible() && !top->isMinimized())
        m_minute->start((60 - now.time().second()) * 1000);
    else
        m_minute->stop();
}

} // namespace bx::ui
