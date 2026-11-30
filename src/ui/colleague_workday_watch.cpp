#include "ui/colleague_workday_watch.h"

#include "core/tunables.h"
#include "core/worktime/worktime_api.h"
#include "ui/theme.h"

#include <QElapsedTimer>
#include <QEvent>
#include <QWindowStateChangeEvent>
#include <QTimer>
#include <QWidget>

namespace bx::ui {

// The states of colleagues' workdays for every surface of one domain: what is known, who was asked
// when, and whether the user may see them at all. One per WorktimeApi (its child), so the employees
// list, the chat list and the chat header never ask for a person twice within the poll interval.
class ColleagueWorkdayStore final : public QObject {
    Q_OBJECT
public:
    static ColleagueWorkdayStore *of(WorktimeApi *api)
    {
        static const QString name = QStringLiteral("colleagueWorkdayStore");
        if (auto *store = api->findChild<ColleagueWorkdayStore *>(name, Qt::FindDirectChildrenOnly))
            return store;
        return new ColleagueWorkdayStore(api, name);
    }

    ColleagueWorkday state(const QString &id) const { return m_states.value(id, ColleagueWorkday::Unknown); }
    bool unavailable() const { return m_unavailable; }

    // Asks for the people not asked within the poll interval; true when a request went out.
    bool request(const QStringList &userIds)
    {
        if (m_unavailable)
            return false;
        const qint64 now = m_clock.elapsed();
        QStringList due;
        for (const QString &id : userIds) {
            const auto asked = m_asked.constFind(id);
            if (id.isEmpty() || due.contains(id)
                || (asked != m_asked.constEnd() && now - *asked < tunables::kColleagueWorkdayPollMs))
                continue;
            due.append(id);
            m_asked.insert(id, now);
        }
        if (due.isEmpty())
            return false;
        m_api->requestColleagueWorkdays(due);
        return true;
    }

    void clear()
    {
        m_unavailable = false;
        m_asked.clear();
        drop();
    }

signals:
    void changed();

private:
    ColleagueWorkdayStore(WorktimeApi *api, const QString &name) : QObject(api), m_api(api)
    {
        setObjectName(name);
        m_clock.start();
        connect(api, &WorktimeApi::colleagueWorkdaysLoaded, this, [this](const QHash<QString, ColleagueWorkday> &states) {
            bool different = false;
            for (auto it = states.cbegin(); it != states.cend(); ++it) {
                if (state(it.key()) != it.value()) {
                    m_states.insert(it.key(), it.value());
                    different = true;
                }
            }
            if (different)
                emit changed();
        });
        connect(api, &WorktimeApi::colleagueWorkdaysUnavailable, this, [this] {
            m_unavailable = true;
            if (m_states.isEmpty())
                emit changed(); // the watches stop polling even with nothing to drop
            else
                drop();
        });
    }

    void drop()
    {
        if (m_states.isEmpty())
            return;
        m_states.clear();
        emit changed();
    }

    WorktimeApi *m_api;
    QElapsedTimer m_clock;
    QHash<QString, qint64> m_asked; // ms of m_clock when each person was last asked
    QHash<QString, ColleagueWorkday> m_states;
    bool m_unavailable = false;
};

ColleagueWorkdayWatch::ColleagueWorkdayWatch(WorktimeApi *api, QWidget *surface, std::function<QStringList()> onScreen)
    : QObject(surface), m_store(api ? ColleagueWorkdayStore::of(api) : nullptr), m_surface(surface),
      m_onScreen(std::move(onScreen)), m_poll(new QTimer(this)), m_settle(new QTimer(this))
{
    // Scrolling, resizing, rows coming: one read of what is on screen once they pause.
    m_settle->setSingleShot(true);
    m_settle->setInterval(tunables::kColleagueWorkdayDebounceMs);
    connect(m_settle, &QTimer::timeout, this, [this] {
        if (surfaceOnScreen())
            refresh();
    });
    // Precise: a coarse timer may fire before the interval of the store has passed, and skip a read.
    m_poll->setTimerType(Qt::PreciseTimer);
    m_poll->setInterval(tunables::kColleagueWorkdayPollMs);
    connect(m_poll, &QTimer::timeout, this, [this] {
        if (surfaceOnScreen())
            refresh();
    });
    if (!m_store)
        return;
    connect(m_store, &ColleagueWorkdayStore::changed, this, [this] {
        if (m_store->unavailable())
            m_poll->stop(); // refused: no more reads until clear()
        emit changed();
    });
    connect(m_store, &QObject::destroyed, this, [this] { m_store = nullptr; }); // the domain went first
    m_surface->installEventFilter(this);
    followWindow();
    m_poll->start();
}

ColleagueWorkday ColleagueWorkdayWatch::state(const QString &userId) const
{
    return m_store ? m_store->state(userId) : ColleagueWorkday::Unknown;
}

void ColleagueWorkdayWatch::request(const QStringList &userIds)
{
    if (!m_store || userIds.isEmpty() || m_store->unavailable())
        return;
    ++m_reads; // a refresh queued before this read has nothing left to do
    m_poll->start(); // the next read comes a full interval after this one
    m_store->request(userIds);
}

void ColleagueWorkdayWatch::refreshSoon()
{
    m_settle->start(); // every new event moves the read further
}

void ColleagueWorkdayWatch::clear()
{
    if (!m_store)
        return;
    m_store->clear();
    if (!m_poll->isActive())
        m_poll->start();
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
        if (reads == m_reads && surfaceOnScreen())
            refresh();
    });
}

void ColleagueWorkdayWatch::refresh()
{
    request(m_onScreen());
}

} // namespace bx::ui

#include "colleague_workday_watch.moc"
