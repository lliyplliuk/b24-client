#pragma once

#include "ui/section.h"

namespace bx {
class EmployeesApi;
}

namespace bx::ui {

class ColleagueWorkdayWatch;
class EmployeeFilterBar;
class RecordListView;
class SectionHost;
class SectionRegistry;

// Section «Сотрудники»: the title, and the universal record list with the section's filters (department,
// «В сети», «Отсутствуют») in its toolbar row of the employees domain, with its search, column chooser and paging. The list is read when
// the section is first shown and again for each account. Activating an employee asks to open the
// profile (employeeOpenRequested); until the profile of С2 exists the shell's person card opens
// through the Navigator target {people, person, <id>}.
// Photos in the name cells come from the shell's avatar cache (SectionHost::avatarPhoto), asked for
// the rows on screen; initials until a photo arrives. Under each name, the person's workday
// (ColleagueWorkdayWatch: the people of each loaded page at once, the rows on screen again while the
// section is on screen) with its mark on the photo. TODO(С2): open the employee profile.
class EmployeesSection final : public Section {
    Q_OBJECT
public:
    explicit EmployeesSection(const SectionContext &context);

    QWidget *widget() const override;
    void activate() override;
    void deactivate() override;
    void refresh(SectionRefresh kind) override;
    void resetAccount(bool previousAccount) override;
    bool handleFailure(SectionFailure &failure) override;
    void avatarsLoaded() override;

    RecordListView *list() const { return m_list; }
    EmployeeFilterBar *filters() const { return m_filters; }

signals:
    void employeeOpenRequested(const QString &id);

private:
    void ensureLoaded();
    void openEmployee(const QString &id);
    // Asks the shell for the photos of the rows on screen that it does not have yet.
    void requestVisibleAvatars();
    // Ids of the rows on screen (all rows when the table is not laid out yet).
    QStringList visibleIds() const;

    Backend *m_backend;
    SectionHost *m_host;
    EmployeesApi *m_api;
    QWidget *m_root;
    EmployeeFilterBar *m_filters;
    RecordListView *m_list;
    ColleagueWorkdayWatch *m_workdays;
    bool m_loaded = false;
};

// Offered only by a backend with the employees domain (EmployeesApi registered).
void registerEmployeesSection(SectionRegistry &registry);

} // namespace bx::ui
