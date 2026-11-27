#pragma once

#include "ui/section.h"

class QTimer;

namespace bx::ui {

class SectionRegistry;
class WorktimePanel;

// Section adapter over the worktime panel; it also keeps the workday clock on the rail current.
class WorktimeSection final : public Section {
    Q_OBJECT
public:
    explicit WorktimeSection(const SectionContext &context);

    QWidget *widget() const override;
    void activate() override {}
    void deactivate() override {}
    void refresh(SectionRefresh kind) override;
    void resetAccount(bool previousAccount) override;
    bool handleFailure(SectionFailure &failure) override;
    SectionRailState railState() const override { return m_rail; }
    void started() override;
    void accountScopeChanged() override;
    void connectionChanged(bool online, bool restored) override;
    void sessionRecoveryChanged(bool recovering, bool wasRecovering) override;
    void windowStateChanged() override;

private:
    void requestWorkday();
    void updateRail();

    SectionHost *m_host;
    WorktimePanel *m_panel = nullptr;
    QTimer *m_timer = nullptr;
    bool m_workdayCurrent = false;
    SectionRailState m_rail;
};

void registerWorktimeSection(SectionRegistry &registry);

} // namespace bx::ui
