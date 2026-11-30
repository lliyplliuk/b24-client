#include "ui/colleague_workday_watch.h"

#include "core/tunables.h"
#include "core/worktime/worktime_api.h"
#include "ui/theme.h"

#include <QEvent>
#include <QWindowStateChangeEvent>
#include <QTimer>
#include <QWidget>

namespace bx::ui {

std::optional<ColleagueWorkdayBadge> colleagueWorkdayBadge(ColleagueWorkday state)
{
    const auto &colors = theme::palette();
    switch (state) {
    case ColleagueWorkday::Running: return ColleagueWorkdayBadge{Glyph::Play, colors.accent};
    case ColleagueWorkday::Paused: return ColleagueWorkdayBadge{Glyph::Pause, colors.calendarOrange};
    case ColleagueWorkday::Finished: return ColleagueWorkdayBadge{Glyph::Stop, colors.muted};
    case ColleagueWorkday::NotStarted:
    case ColleagueWorkday::Unknown: break;
    }
    return std::nullopt;
}

ColleagueWorkdayWatch::ColleagueWorkdayWatch(WorktimeApi *api, QWidget *surface, std::function<QStringList()> onScreen)
    : QObject(surface), m_api(api), m_surface(surface), m_onScreen(std::move(onScreen)), m_poll(new QTimer(this))
{
    m_poll->setInterval(tunables::kColleagueWorkdayPollMs);
    connect(m_poll, &QTimer::timeout, this, [this] {
        if (surfaceOnScreen() && !m_unavailable)
            refresh();
    });
    if (!m_api)
        return;
    connect(m_api, &WorktimeApi::colleagueWorkdaysLoaded, this, [this](const QHash<QString, ColleagueWorkday> &states) {
        bool different = false;
        for (auto it = states.cbegin(); it != states.cend(); ++it) {
            if (m_states.value(it.key(), ColleagueWorkday::Unknown) != it.value()) {
                m_states.insert(it.key(), it.value());
                different = true;
            }
        }
        if (different)
            emit changed();
    });
    connect(m_api, &WorktimeApi::colleagueWorkdaysUnavailable, this, [this] {
        m_unavailable = true;
        m_poll->stop();
        dropStates();
    });
    m_surface->installEventFilter(this);
    followWindow();
    m_poll->start();
}

void ColleagueWorkdayWatch::request(const QStringList &userIds)
{
    if (!m_api || m_unavailable || userIds.isEmpty())
        return;
    ++m_reads; // a refresh queued before this read has nothing left to do
    m_poll->start(); // the next read comes a full interval after this one
    m_api->requestColleagueWorkdays(userIds);
}

void ColleagueWorkdayWatch::clear()
{
    m_unavailable = false;
    if (m_api && !m_poll->isActive())
        m_poll->start();
    dropStates();
}

void ColleagueWorkdayWatch::dropStates()
{
    if (m_states.isEmpty())
        return;
    m_states.clear();
    emit changed();
}

bool ColleagueWorkdayWatch::surfaceOnScreen() const
{
    const QWidget *window = m_surface->window();
    return m_surface->isVisible() && window && !(window->windowState() & Qt::WindowMinimized);
}

void ColleagueWorkdayWatch::followWindow()
{
    QWidget *window = m_surface->window();
    if (window == m_window || window == m_surface)
        return;
    if (m_window)
        m_window->removeEventFilter(this);
    m_window = window;
    m_window->installEventFilter(this);
}

bool ColleagueWorkdayWatch::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_surface && event->type() == QEvent::ParentChange)
        followWindow();
    if (watched == m_surface && event->type() == QEvent::Show)
        scheduleRefresh(); // back from another section or a hidden window
    if (watched == m_window && event->type() == QEvent::WindowStateChange) {
        const auto *change = static_cast<QWindowStateChangeEvent *>(event);
        if ((change->oldState() & Qt::WindowMinimized) && !(m_window->windowState() & Qt::WindowMinimized))
            scheduleRefresh();
    }
    return QObject::eventFilter(watched, event);
}

void ColleagueWorkdayWatch::scheduleRefresh()
{
    if (m_refreshQueued)
        return;
    m_refreshQueued = true;
    QTimer::singleShot(0, this, [this, reads = m_reads] {
        m_refreshQueued = false;
        if (reads == m_reads && surfaceOnScreen() && !m_unavailable)
            refresh();
    });
}

void ColleagueWorkdayWatch::refresh()
{
    request(m_onScreen());
}

} // namespace bx::ui
