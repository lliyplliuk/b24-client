#include "ui/calendar/calendar_section.h"

#include "core/backend.h"
#include "core/calendar/calendar_api.h"
#include "core/visible_areas.h"
#include "ui/calendar/calendar_panel.h"
#include "ui/calendar/calendar_sidebar.h"
#include "ui/calendar/event_card.h"
#include "ui/calendar/event_form.h"
#include "ui/section_host.h"
#include "ui/section_registry.h"
#include "ui/workspace_directory.h"

#include <QEvent>

#include <algorithm>
#include <QHBoxLayout>
#include <QTimeZone>

namespace bx::ui {

namespace {

const QLatin1String kViewPreference("calendarView");
const QLatin1String kMeetingTarget("meeting");

} // namespace

CalendarSection::CalendarSection(const SectionContext &context)
    : m_backend(context.backend)
    , m_host(context.host)
    , m_api(context.backend->domains().get<CalendarApi>())
    , m_root(new QWidget(context.parent))
    , m_culture(CalendarCulture::from(context.backend->portalCulture()))
{
    const auto culture = m_culture;
    m_sidebar = new CalendarSidebar(m_api, culture, m_root);
    m_panel = new CalendarPanel(m_api, culture, m_root);
    auto *layout = new QHBoxLayout(m_root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_sidebar);
    layout->addWidget(m_panel, 1);
    m_root->installEventFilter(this);
    m_panel->installEventFilter(this); // its own minimum changes with the layout and the font
    connect(m_panel, &CalendarPanel::todayChanged, m_sidebar, &CalendarSidebar::setToday);
    m_sidebar->setToday(m_panel->today());
    connect(m_panel, &CalendarPanel::calendarsUpdated, m_sidebar, &CalendarSidebar::setCalendars);
    connect(m_sidebar, &CalendarSidebar::calendarVisibilityChanged, m_panel, &CalendarPanel::setCalendarVisible);
    connect(m_sidebar, &CalendarSidebar::dateChosen, m_panel, &CalendarPanel::showDate);
    Backend *backend = context.backend;
    m_sidebar->setPeopleSearch([backend](const QString &id, const QString &query) { backend->searchPeople(id, query); });
    connect(backend, &Backend::peopleFound, m_sidebar, &CalendarSidebar::setPeopleResults);
    // The portal's culture arrives after the section is built (and goes back with the account).
    connect(backend, &Backend::portalCultureChanged, this, [this, backend] {
        m_culture = CalendarCulture::from(backend->portalCulture());
        m_sidebar->setCulture(m_culture);
        m_panel->setCulture(m_culture);
    });
    restoreView();
    connect(m_panel, &CalendarPanel::viewModeChanged, this, &CalendarSection::saveView);
    connect(m_panel, &CalendarPanel::eventOpenRequested, this, &CalendarSection::openEvent);
    connect(m_panel, &CalendarPanel::eventCreateRequested, this, &CalendarSection::createEvent);
    connect(m_api, &CalendarApi::invitationCountChanged, this, [this](int count) {
        if (count == m_invitations)
            return;
        m_invitations = count;
        emit railStateChanged();
    });
    connect(m_panel, &CalendarPanel::eventEditRequested, this,
            [this](const CalendarEvent &event) { openForm(event, true); });
    connect(m_api, &CalendarApi::chatMeetingPrepared, this, [this](const QString &id, const ChatMeetingDraft &meeting) {
        if (id.isEmpty() || id != m_meetingRequest)
            return;
        m_meetingRequest.clear();
        emit statusResolved(tr("Готовится встреча из чата…"));
        openMeetingForm(meeting);
    });
    connect(m_api, &CalendarApi::loadFailed, this, [this](const QString &id, const QString &detail) {
        if (id.isEmpty() || id != m_meetingRequest)
            return;
        m_meetingRequest.clear();
        emit statusChanged(tr("Не удалось подготовить встречу: %1").arg(detail));
    });
}

bool CalendarSection::eventFilter(QObject *watched, QEvent *event)
{
    const auto type = event->type();
    // fitSidebar only sets a state that is already set when nothing changed, so a layout request it
    // causes ends there.
    if ((watched == m_root && (type == QEvent::Resize || type == QEvent::Show))
        || (watched == m_panel && (type == QEvent::LayoutRequest || type == QEvent::FontChange)))
        fitSidebar();
    return Section::eventFilter(watched, event);
}

void CalendarSection::fitSidebar()
{
    // The sidebar is the part that gives way, and a user who opened it anyway is not overruled. It
    // folds before the title leaves the toolbar: the fold gives the panel its width back, so the
    // other order would send the title under the buttons and back again.
    const int free = m_root->width() - CalendarSidebar::expandedWidth();
    m_sidebar->setFitCollapsed(free < std::max(m_panel->minimumSizeHint().width(), m_panel->wholeToolbarWidth()));
}

QWidget *CalendarSection::widget() const
{
    return m_root;
}

void CalendarSection::activate()
{
    m_panel->setActive(true);
}

void CalendarSection::deactivate()
{
    m_panel->setActive(false);
}

void CalendarSection::refresh(SectionRefresh kind)
{
    m_panel->reload(kind == SectionRefresh::Full);
}

void CalendarSection::resetAccount(bool)
{
    // Cards of the previous account go with it.
    for (const auto &card : std::as_const(m_cards))
        if (card)
            card->close();
    m_cards.clear();
    for (const auto &form : std::as_const(m_forms))
        if (form)
            form->close();
    m_forms.clear();
    m_meetingRequest.clear(); // a meeting of the previous account's chat does not open
    m_panel->resetAccount();
    restoreView();
    // The badge of the previous account clears at once; the new account's count comes with the next
    // invitationCountChanged.
    if (m_invitations != 0) {
        m_invitations = 0;
        emit railStateChanged();
    }
}

void CalendarSection::started()
{
    m_api->requestInvitationCount();
}

SectionRailState CalendarSection::railState() const
{
    SectionRailState state;
    state.unreadCount = m_invitations;
    if (m_invitations > 0)
        state.detail = QStringLiteral("Приглашений без ответа · %1").arg(m_invitations);
    return state;
}

bool CalendarSection::handleFailure(SectionFailure &)
{
    return false; // calendar reads report through CalendarApi::loadFailed, shown by the panel
}

void CalendarSection::windowStateChanged()
{
    m_panel->refreshClock();
}

void CalendarSection::openEvent(const CalendarEvent &event)
{
    const auto key = event.identityKey();
    // A closed card is on its way out (deleted on close): a new one replaces it.
    if (auto card = m_cards.value(key); card && card->isVisible()) {
        card->raise();
        card->activateWindow();
        return;
    }
    auto *card = new EventCard(event, *m_api, m_host ? m_host->navigator() : nullptr, m_backend, m_panel->window());
    card->setAttribute(Qt::WA_DeleteOnClose);
    m_cards.insert(key, card);
    connect(card, &EventCard::editRequested, this, [this](const CalendarEvent &shown) { openForm(shown, true); });
    card->show();
}

QString CalendarSection::userZone() const
{
    return m_culture.zone.isValid() ? QString::fromUtf8(m_culture.zone.id())
                                    : QString::fromUtf8(QTimeZone::systemTimeZoneId());
}

void CalendarSection::createEvent(const QDateTime &start, bool allDay)
{
    // A new event is in the user's zone: the one the views show.
    openForm(EventForm::newDraft(start, allDay, m_panel->calendars(), userZone()), false);
}

bool CalendarSection::open(const NavTarget &target)
{
    if (target.entityType != kMeetingTarget || target.entityId.isEmpty())
        return false;
    // The latest request wins: a second «Создать встречу» replaces one still being prepared.
    m_meetingRequest = m_api->prepareChatMeeting(target.entityId);
    emit statusChanged(tr("Готовится встреча из чата…"), true);
    return true;
}

void CalendarSection::openMeetingForm(const ChatMeetingDraft &meeting)
{
    // At the next whole hour, as «Создать» offers; the same form as any new event.
    auto *form = openForm(EventForm::chatMeetingDraft(meeting, m_panel->nextHour(), m_panel->calendars(), userZone()),
                          false);
    // After the save the calendar goes to the meeting's day (the form emits saved before it closes).
    connect(form, &EventForm::saved, this, [this, form](CalendarAction) {
        m_panel->showDate(form->collect().start.date());
    });
}

EventForm *CalendarSection::openForm(const CalendarEvent &event, bool editing)
{
    auto *form = new EventForm(*m_api, m_panel->calendars(), event, editing, m_panel->window());
    form->setAttribute(Qt::WA_DeleteOnClose);
    // Exceptions of the series among the loaded events make «Все» warn that they are reset.
    form->setLoadedEvents(m_panel->events());
    Backend *backend = m_backend;
    form->setPeopleSearch([backend](const QString &id, const QString &query) { backend->searchPeople(id, query); });
    connect(backend, &Backend::peopleFound, form, &EventForm::setPeopleResults);
    m_forms.removeIf([](const QPointer<EventForm> &open) { return open.isNull(); });
    m_forms.append(form);
    form->show();
    return form;
}

QList<EventForm *> CalendarSection::forms() const
{
    QList<EventForm *> open;
    for (const auto &form : m_forms)
        if (form && form->isVisible())
            open.append(form.data());
    return open;
}

void CalendarSection::restoreView()
{
    const auto key = chatPreferenceKey(m_backend->settingsScope(), kViewPreference);
    const auto saved = key.isEmpty() ? std::nullopt : calendarViewMode(chatPreferences().value(key).toString());
    m_restoring = true;
    m_panel->setViewMode(saved.value_or(CalendarViewMode::Week));
    m_restoring = false;
}

void CalendarSection::saveView()
{
    if (m_restoring)
        return;
    const auto key = chatPreferenceKey(m_backend->settingsScope(), kViewPreference);
    if (!key.isEmpty())
        chatPreferences().setValue(key, calendarViewModeName(m_panel->period().mode()));
}

void registerCalendarSection(SectionRegistry &registry)
{
    registry.add({QString(area::calendar), QStringLiteral("Календарь"), {}, Glyph::Calendar,
                  [](const SectionContext &context) { return new CalendarSection(context); },
                  {},
                  [](Backend &backend) { return backend.domains().get<CalendarApi>() != nullptr; }});
}

} // namespace bx::ui
