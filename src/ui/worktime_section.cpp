#include "ui/worktime_section.h"

#include "ui/section_host.h"
#include "ui/section_registry.h"
#include "core/visible_areas.h"
#include "core/worktime/worktime_api.h"
#include "ui/worktime_panel.h"

#include <QGuiApplication>
#include <QTimer>

namespace bx::ui {

WorktimeSection::WorktimeSection(const SectionContext &context)
    : m_host(context.host)
    , m_panel(new WorktimePanel(context.backend, context.backend->domains().get<WorktimeApi>(), context.parent,
                                context.readOnly))
    , m_timer(new QTimer(this))
{
    m_timer->setObjectName(QStringLiteral("railWorkdayTimer"));
    m_timer->setSingleShot(true);
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &WorktimeSection::updateRail);
    connect(qApp, &QGuiApplication::applicationStateChanged, this, &WorktimeSection::updateRail);
    const auto applyWorkday = [this](const WorkdayStatus &) {
        m_workdayCurrent = m_panel->hasConfirmedWorkday();
        updateRail();
    };
    auto *worktime = context.backend->domains().get<WorktimeApi>();
    connect(worktime, &WorktimeApi::workdayLoaded, this, applyWorkday);
    connect(worktime, &WorktimeApi::workdayChanged, this, applyWorkday);
}

QWidget *WorktimeSection::widget() const
{
    return m_panel;
}

void WorktimeSection::refresh(SectionRefresh kind)
{
    m_panel->refresh(kind == SectionRefresh::Full);
}

void WorktimeSection::resetAccount(bool)
{
    // The panel follows the backend's account change itself; the rail clock follows accountScopeChanged.
}

bool WorktimeSection::handleFailure(SectionFailure &failure)
{
    switch (failure.kind) {
    case OperationKind::Workday:
    case OperationKind::WorkdayChange:
    case OperationKind::WorktimeSheet:
    case OperationKind::WorktimeExport:
        return true; // The worktime panel presents its own request-scoped errors.
    default:
        return false;
    }
}

void WorktimeSection::started()
{
    requestWorkday();
}

void WorktimeSection::accountScopeChanged()
{
    m_workdayCurrent = m_panel->hasConfirmedWorkday();
    requestWorkday();
    updateRail();
}

void WorktimeSection::connectionChanged(bool online, bool restored)
{
    if (!online)
        m_workdayCurrent = false;
    m_panel->setPortalOnline(online);
    if (restored)
        requestWorkday();
    updateRail();
}

void WorktimeSection::sessionRecoveryChanged(bool recovering, bool)
{
    if (recovering)
        m_workdayCurrent = false;
    else
        requestWorkday();
    updateRail();
}

void WorktimeSection::windowStateChanged()
{
    updateRail();
}

void WorktimeSection::requestWorkday()
{
    if (m_host->portalOnline() && m_host->sessionValid() && !m_workdayCurrent)
        m_panel->requestWorkdaySummary();
}

void WorktimeSection::updateRail()
{
    const auto state = m_host->portalOnline() && m_workdayCurrent && m_host->sessionValid()
        ? m_panel->workdayState() : WorkdayState::Unavailable;
    const bool running = state == WorkdayState::Running;
    const bool paused = state == WorkdayState::Paused;
    const auto elapsed = running || paused ? m_panel->elapsedWorkdaySeconds() : -1;
    const auto duration = elapsed >= 0
        ? QStringLiteral("%1:%2").arg(elapsed / 3600, 2, 10, QLatin1Char('0'))
                                 .arg((elapsed / 60) % 60, 2, 10, QLatin1Char('0')) : QString();
    const auto label = running ? QStringLiteral("В работе") : paused ? QStringLiteral("На паузе") : QString();
    m_rail.subtitle = duration;
    m_rail.live = running;
    m_rail.detail = duration.isEmpty() ? label : label + QStringLiteral(" · ") + duration;
    emit railStateChanged();
    const auto *window = m_panel->window();
    if (running && elapsed >= 0 && window->isVisible() && !window->isMinimized()
        && QGuiApplication::applicationState() == Qt::ApplicationActive)
        m_timer->start(int(60 - elapsed % 60) * 1000);
    else
        m_timer->stop();
}

void registerWorktimeSection(SectionRegistry &registry)
{
    registry.add({QString(area::worktime), QStringLiteral("Время"), {}, Glyph::Clock,
                  [](const SectionContext &context) { return new WorktimeSection(context); },
                  {},
                  // Only a backend with the worktime domain shows the section; the panel needs it.
                  [](Backend &backend) { return backend.domains().get<WorktimeApi>() != nullptr; }});
}

} // namespace bx::ui
