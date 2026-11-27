#pragma once

#include "ui/section.h"

namespace bx {

class NotificationsPanel;

namespace ui {

class SectionRegistry;

// Section adapter over the existing notifications panel.
class NotificationsSection final : public Section {
    Q_OBJECT
public:
    explicit NotificationsSection(const SectionContext &context);

    NotificationsPanel *panel() const { return m_panel; }
    QWidget *widget() const override;
    void activate() override;
    void deactivate() override;
    void shown() override;
    void refresh(SectionRefresh kind) override;
    void resetAccount(bool previousAccount) override;
    bool handleFailure(SectionFailure &failure) override;
    SectionRailState railState() const override;
    void started() override;
    void connectionChanged(bool online, bool restored) override;
    void sessionRecoveryChanged(bool recovering, bool wasRecovering) override;
    void windowStateChanged() override;

private:
    NotificationsPanel *m_panel = nullptr;
    qint64 m_unread = 0;
};

void registerNotificationsSection(SectionRegistry &registry);

} // namespace ui
} // namespace bx
