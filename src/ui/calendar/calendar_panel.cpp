#include "ui/calendar/calendar_panel.h"

#include "ui/calendar/calendar_grid_items.h"
#include "ui/calendar/recurrence_scope_choice.h"
#include "ui/glyph_button.h"
#include "ui/task_picker_value_label.h"
#include "ui/universal/agenda_list.h"
#include "ui/universal/month_grid.h"
#include "ui/theme.h"
#include "ui/universal/time_grid.h"
#include "ui/widget_role.h"

#include <QAction>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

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
    // A button keeps the size its text needs; the period title and the sidebar give way instead.
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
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
    connect(m_api, &CalendarApi::actionFinished, this,
            [this](const QString &id, CalendarAction) { onActionFinished(id); });
    connect(m_api, &CalendarApi::actionFailed, this,
            [this](const QString &id, CalendarAction, const QString &detail) { onActionFailed(id, detail); });
    showPeriod();
    refreshClock();
}

void CalendarPanel::buildUi()
{
    m_toolbar = new QHBoxLayout;
    m_toolbar->setContentsMargins(theme::space::L, theme::space::M, theme::space::L, theme::space::S);
    m_toolbar->setSpacing(theme::space::S);
    auto *create = toolButton(QStringLiteral("Создать"), QStringLiteral("Создать событие"), this);
    create->setObjectName(QStringLiteral("primary"));
    m_toolbar->addWidget(create);
    m_toolbar->addSpacing(theme::space::S);
    auto *today = toolButton(QStringLiteral("Сегодня"), QStringLiteral("Сегодня"), this);
    auto *back = new GlyphButton(Glyph::ChevronLeft, QStringLiteral("Назад"), this);
    auto *forward = new GlyphButton(Glyph::ChevronRight, QStringLiteral("Вперёд"), this);
    back->setFocusPolicy(Qt::TabFocus);
    forward->setFocusPolicy(Qt::TabFocus);
    // The title is elided when the width is short (its full text is the tooltip), never the buttons.
    m_title = new TaskPickerValueLabel(this);
    m_title->setObjectName(QStringLiteral("sectionTitle"));
    m_title->setAccessibleName(QStringLiteral("Период"));
    // The title never raises the panel's minimum: it is elided, or moved under the buttons (fitToolbar).
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_toolbar->addWidget(today);
    m_toolbar->addWidget(back);
    m_toolbar->addWidget(forward);
    m_toolbar->addSpacing(theme::space::S);
    m_titleIndex = m_toolbar->count();
    m_toolbar->addWidget(m_title, 1);

    // The mode buttons are one item: when even the buttons alone do not fit, it moves to the second
    // line with the title (fitToolbar).
    m_modeBar = new QWidget(this);
    auto *modeLayout = new QHBoxLayout(m_modeBar);
    modeLayout->setContentsMargins(0, 0, 0, 0);
    modeLayout->setSpacing(theme::space::S);
    m_modes = new QButtonGroup(this);
    m_modes->setExclusive(true);
    for (const auto &[mode, text] : {std::pair{CalendarViewMode::Day, QStringLiteral("День")},
                                     std::pair{CalendarViewMode::Week, QStringLiteral("Неделя")},
                                     std::pair{CalendarViewMode::Month, QStringLiteral("Месяц")},
                                     std::pair{CalendarViewMode::List, QStringLiteral("Список")}}) {
        auto *button = toolButton(text, text, m_modeBar);
        button->setCheckable(true);
        theme::setRole(button, theme::Role::Segment);
        m_modes->addButton(button, int(mode));
        modeLayout->addWidget(button);
    }
    m_toolbar->addWidget(m_modeBar);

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
    connect(m_grid, &TimeGrid::itemMoveRequested, this, &CalendarPanel::onMoveRequested);
    connect(m_grid, &TimeGrid::itemMenuRequested, this, &CalendarPanel::showItemMenu);

    m_month = new MonthGrid(this);
    m_month->setTimeFormat(m_culture.timeFormat);
    m_month->setNames(m_culture.names);
    connect(m_month, &MonthGrid::itemActivated, this, open);
    connect(m_month, &MonthGrid::createRequested, this, &CalendarPanel::eventCreateRequested);
    connect(m_month, &MonthGrid::itemMoveRequested, this, &CalendarPanel::onMoveRequested);
    connect(m_month, &MonthGrid::itemMenuRequested, this, &CalendarPanel::showItemMenu);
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
    m_empty->setContentsMargins(theme::space::L, 0, theme::space::L, theme::space::Xs);
    m_empty->hide();
    auto *gridPage = new QWidget(this);
    auto *gridLayout = new QVBoxLayout(gridPage);
    gridLayout->setContentsMargins(0, 0, 0, 0);
    gridLayout->setSpacing(0);
    gridLayout->addWidget(m_empty);
    m_prompt = new QWidget(this);
    m_prompt->setObjectName(QStringLiteral("calendarPrompt"));
    auto *promptLayout = new QVBoxLayout(m_prompt);
    promptLayout->setContentsMargins(theme::space::L, 0, theme::space::L, theme::space::S);
    m_prompt->hide();
    gridLayout->addWidget(m_prompt);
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
    layout->addLayout(m_toolbar);
    // The title, then the mode buttons, move to a line of their own when the toolbar cannot hold
    // them (fitToolbar).
    m_titleRow = new QHBoxLayout;
    m_titleRow->setContentsMargins(theme::space::L, 0, theme::space::L, theme::space::S);
    layout->addLayout(m_titleRow);
    layout->addWidget(m_body, 1);

    m_minute = new QTimer(this);
    m_minute->setSingleShot(true);
    connect(m_minute, &QTimer::timeout, this, &CalendarPanel::refreshClock);
}

void CalendarPanel::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    fitToolbar();
}

// What the toolbar's buttons need on one line, without the title's own width (it is the same
// wherever the title is). The mode buttons are summed from their own bar, so the answer does not
// depend on where the bar is now.
int CalendarPanel::buttonsWidth(bool withModes) const
{
    const auto margins = m_toolbar->contentsMargins();
    int needed = margins.left() + margins.right();
    int items = 0;
    for (int i = 0; i < m_toolbar->count(); ++i) {
        const auto *item = m_toolbar->itemAt(i);
        if (item->widget() == m_title || item->widget() == m_modeBar)
            continue;
        needed += item->minimumSize().width();
        ++items;
    }
    if (withModes) {
        needed += m_modeBar->minimumSizeHint().width();
        ++items;
    }
    return needed + items * m_toolbar->spacing(); // a gap before each item and the title's own place
}

int CalendarPanel::wholeToolbarWidth() const
{
    return buttonsWidth(true) + m_title->fontMetrics().horizontalAdvance(m_period.title());
}

// The buttons keep their size and the title takes what is left; when that is less than the title
// needs, the title goes under the buttons, where it has the whole width; when even the buttons do
// not fit, the mode buttons go under too, next to the title. Each decision depends on the width
// alone, so the same width gives the same layout wherever the sweep comes from.
void CalendarPanel::fitToolbar()
{
    const bool modesBelow = width() < buttonsWidth(true);
    const bool below = modesBelow || width() < wholeToolbarWidth();
    if (below == m_titleBelow && modesBelow == m_modesBelow)
        return;
    if (below != m_titleBelow) {
        m_titleBelow = below;
        (below ? m_toolbar : m_titleRow)->removeWidget(m_title);
        if (below)
            m_titleRow->insertWidget(0, m_title, 1);
        else
            m_toolbar->insertWidget(m_titleIndex, m_title, 1);
    }
    if (modesBelow != m_modesBelow) {
        m_modesBelow = modesBelow;
        (modesBelow ? m_toolbar : m_titleRow)->removeWidget(m_modeBar);
        (modesBelow ? m_titleRow : m_toolbar)->addWidget(m_modeBar);
    }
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

void CalendarPanel::setCulture(const CalendarCulture &culture)
{
    if (culture == m_culture)
        return;
    m_culture = culture;
    m_grid->setTimeFormat(culture.timeFormat);
    m_grid->setNames(culture.names);
    m_month->setTimeFormat(culture.timeFormat);
    m_month->setNames(culture.names);
    m_agenda->setZone(culture.zone);
    m_agenda->setTimeFormat(culture.timeFormat);
    m_agenda->setNames(culture.names);
    m_period = m_period.withCulture(culture);
    dropInteraction();
    showPeriod();
    if (m_reading || m_eventsRead)
        reload(); // the days and their zone changed: the range is read again
    else
        showItems();
}

void CalendarPanel::resetAccount()
{
    dropInteraction();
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
    dropInteraction();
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
    // A finished move is read back: the item is at its new place, the ghost goes.
    if (std::exchange(m_moveLanded, false))
        endMove();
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
    if (requestId == m_eventsRequest) {
        m_eventsRequest.clear();
        if (std::exchange(m_moveLanded, false))
            endMove();
    } else if (requestId == m_moreRequest[0])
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
    m_title->setFullText(m_period.title());
    fitToolbar();
    updateGeometry(); // the section re-checks its sidebar against the new title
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
    const auto day = m_culture.zone.isValid() ? now.toTimeZone(m_culture.zone).date() : now.date();
    m_agenda->setToday(day);
    if (day != m_today) {
        m_today = day;
        emit todayChanged(day);
    }
    // The line moves with the clock while the section is on screen: at the next whole minute. A hidden
    // or minimized window stops it; the shell calls refreshClock again when the window comes back.
    const auto *top = window();
    if (m_active && top->isVisible() && !top->isMinimized())
        m_minute->start((60 - now.time().second()) * 1000);
    else
        m_minute->stop();
}

const CalendarEvent *CalendarPanel::findEvent(const QString &key) const
{
    for (const auto &event : m_events)
        if (event.instanceKey() == key)
            return &event;
    return nullptr;
}

void CalendarPanel::onMoveRequested(const QString &key, const QDateTime &start, const QDateTime &end)
{
    const auto *event = findEvent(key);
    // One move at a time, and only of an event the user may change (the grids drag only those).
    if (!event || !event->canEdit || !m_moveRequest.isEmpty()) {
        endMove();
        return;
    }
    m_moving = *event;
    m_moveStart = start;
    m_moveEnd = end;
    if (!m_moving.recurrence.isRecurring()) {
        sendMove(RecurrenceScope::This);
        return;
    }
    // The ghost stays at the new place while the user chooses.
    auto *choice = new RecurrenceScopeChoice(QStringLiteral("calendarMoveScope"),
                                             QStringLiteral("Событие повторяется. Перенести:"),
                                             RecurrenceScopeChoice::scopeOptions(), m_prompt);
    if (seriesHasExceptions(m_moving, m_events))
        choice->setWarning(RecurrenceScopeChoice::exceptionsWarning());
    connect(choice, &RecurrenceScopeChoice::chosen, this, &CalendarPanel::sendMove);
    connect(choice, &RecurrenceScopeChoice::cancelled, this, [this] {
        clearPrompt();
        endMove();
    });
    setPrompt(choice);
}

void CalendarPanel::sendMove(RecurrenceScope scope)
{
    clearPrompt();
    m_moveRequest = m_api->moveEvent(m_moving, m_moveStart, m_moveEnd, scope);
}

void CalendarPanel::showItemMenu(const QString &key, const QPoint &globalPos)
{
    const auto *found = findEvent(key);
    if (!found)
        return;
    const CalendarEvent event = *found;
    delete m_menu;
    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("calendarItemMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto *open = menu->addAction(QStringLiteral("Открыть"));
    connect(open, &QAction::triggered, this, [this, event] { emit eventOpenRequested(event); });
    if (event.canEdit) {
        auto *edit = menu->addAction(QStringLiteral("Изменить"));
        connect(edit, &QAction::triggered, this, [this, event] { emit eventEditRequested(event); });
        auto *remove = menu->addAction(QStringLiteral("Удалить"));
        connect(remove, &QAction::triggered, this, [this, event] { askDelete(event); });
    }
    m_menu = menu;
    menu->popup(globalPos);
}

void CalendarPanel::askDelete(const CalendarEvent &event)
{
    if (!m_deleteRequest.isEmpty())
        return;
    // The shared question: a single event to confirm, a recurring one its scope.
    auto *choice = RecurrenceScopeChoice::forDelete(event, QStringLiteral("calendarDeleteScope"), m_prompt);
    connect(choice, &RecurrenceScopeChoice::chosen, this, [this, event](RecurrenceScope scope) {
        setPromptStatus(QStringLiteral("Удаляется…"));
        m_deleteRequest = m_api->deleteEvent(event, scope);
    });
    connect(choice, &RecurrenceScopeChoice::cancelled, this, &CalendarPanel::clearPrompt);
    setPrompt(choice);
}

void CalendarPanel::onActionFinished(const QString &requestId)
{
    if (requestId.isEmpty())
        return;
    if (requestId == m_moveRequest) {
        m_moveRequest.clear();
        // The ghost stays until the moved event is read back (eventsChanged asks for it).
        m_moveLanded = true;
        if (m_eventsRequest.isEmpty())
            requestEvents();
    } else if (requestId == m_deleteRequest) {
        m_deleteRequest.clear();
        clearPrompt();
    }
}

void CalendarPanel::onActionFailed(const QString &requestId, const QString &detail)
{
    if (requestId.isEmpty())
        return;
    if (requestId == m_moveRequest) {
        m_moveRequest.clear();
        endMove(); // back to its place: the event was not moved
        showPromptError(detail.isEmpty() ? QStringLiteral("Не удалось перенести событие")
                                         : QStringLiteral("Не удалось перенести событие: %1").arg(detail));
    } else if (requestId == m_deleteRequest) {
        m_deleteRequest.clear();
        showPromptError(detail.isEmpty() ? QStringLiteral("Не удалось удалить событие")
                                         : QStringLiteral("Не удалось удалить событие: %1").arg(detail));
    }
}

void CalendarPanel::setPrompt(QWidget *content)
{
    clearPrompt();
    m_promptContent = content;
    m_prompt->layout()->addWidget(content);
    m_prompt->show();
}

void CalendarPanel::setPromptStatus(const QString &text)
{
    auto *status = new QLabel(text, m_prompt);
    status->setObjectName(QStringLiteral("calendarPromptStatus"));
    status->setTextFormat(Qt::PlainText);
    setPrompt(status);
}

void CalendarPanel::showPromptError(const QString &text)
{
    auto *box = new QWidget(m_prompt);
    auto *line = new QHBoxLayout(box);
    line->setContentsMargins(0, 0, 0, 0);
    auto *error = new QLabel(text, box);
    error->setObjectName(QStringLiteral("calendarPromptError"));
    error->setTextFormat(Qt::PlainText);
    error->setWordWrap(true);
    theme::setTextRole(error, theme::TextRole::Error);
    auto *close = new QPushButton(QStringLiteral("Закрыть"), box);
    close->setObjectName(QStringLiteral("calendarPromptClose"));
    close->setAccessibleName(QStringLiteral("Закрыть сообщение"));
    connect(close, &QPushButton::clicked, this, &CalendarPanel::clearPrompt);
    line->addWidget(error, 1);
    line->addWidget(close);
    setPrompt(box);
}

void CalendarPanel::clearPrompt()
{
    // The content may be the sender of this call: it goes on the next turn of the event loop.
    if (m_promptContent) {
        m_promptContent->hide();
        m_promptContent->setParent(nullptr);
        m_promptContent->deleteLater();
        m_promptContent = nullptr;
    }
    m_prompt->hide();
}

void CalendarPanel::endMove()
{
    m_grid->endMove();
    m_month->endMove();
}

void CalendarPanel::dropInteraction()
{
    // An answer to a request made before still arrives, but no longer concerns what is shown.
    m_moveRequest.clear();
    m_deleteRequest.clear();
    m_moveLanded = false;
    m_grid->cancelDrag();
    m_month->cancelDrag();
    endMove();
    clearPrompt();
    delete m_menu;
}

} // namespace bx::ui
