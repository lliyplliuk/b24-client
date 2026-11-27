#pragma once

#include "ui/section.h"

namespace bx::ui {

class CalendarPanel;
class SectionRegistry;

// Section «Календарь»: the day and week views over the calendar domain.
class CalendarSection final : public Section {
    Q_OBJECT
public:
    explicit CalendarSection(const SectionContext &context);

    QWidget *widget() const override;
    void activate() override;
    void deactivate() override;
    void refresh(SectionRefresh kind) override;
    void resetAccount(bool previousAccount) override;
    bool handleFailure(SectionFailure &failure) override;
    void windowStateChanged() override;

    CalendarPanel *panel() const { return m_panel; }

private:
    CalendarPanel *m_panel;
};

// Offered only by a backend with the calendar domain (CalendarApi registered).
void registerCalendarSection(SectionRegistry &registry);

} // namespace bx::ui
