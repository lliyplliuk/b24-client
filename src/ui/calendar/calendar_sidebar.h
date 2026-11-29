#pragma once

#include "core/calendar/calendar_api.h"
#include "core/models.h"
#include "ui/calendar/calendar_culture.h"

#include <QIcon>
#include <QSet>
#include <QWidget>

#include <functional>

class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QVBoxLayout;

namespace bx::ui {

class EntityPicker;
class GlyphButton;
class MiniCalendar;

// The calendar section's left panel: a month mini-calendar and the calendars grouped as mine, shared,
// rooms and colleagues', each with its colour and a «show» checkbox. It never reads the calendars: the
// owner of the list (CalendarPanel) hands them in with setCalendars. Actions go to CalendarApi; an own
// calendar is created and edited, and deleted after a confirmation, in blocks inside the panel (no
// dialogs). The collapsed state is kept between runs.
class CalendarSidebar final : public QWidget {
    Q_OBJECT
public:
    using PeopleSearch = std::function<void(const QString &requestId, const QString &query)>;

    CalendarSidebar(CalendarApi *api, const CalendarCulture &culture, QWidget *parent = nullptr);

    // The colours an own calendar can take: tokens of the theme palette, "#rrggbb".
    static QStringList colorChoices();
    // The round swatch of a colour as the calendar rows show it (the event form's colour list too).
    static QIcon colorIcon(const QString &color);

    void setCalendars(const QVector<bx::CalendarSection> &calendars);
    void setPeopleSearch(PeopleSearch search);
    void setPeopleResults(const QString &requestId, const QVector<Person> &people);
    bool showPeopleError(const QString &requestId);
    void setSelectedDate(const QDate &date);
    // The date the mini-calendar marks as today (the panel's clock moves it at midnight).
    void setToday(const QDate &date);
    void setCulture(const CalendarCulture &culture); // the mini calendar's names and first day

    // The sidebar is folded by the user's choice (kept between runs) or, while the window is too narrow
    // for the views beside it, by the section (setFitCollapsed); a user who opens it in a narrow window
    // keeps it open until the window is wide enough again.
    bool isCollapsed() const { return m_collapsed || (m_fitCollapsed && !m_openedOverFit); }
    void setCollapsed(bool collapsed);
    void setFitCollapsed(bool tight);
    static int expandedWidth();
    QString statusText() const;

signals:
    void dateChosen(const QDate &date);
    // The checkbox was clicked: the views hide or show the calendar's events at once.
    void calendarVisibilityChanged(const QString &calendarId, bool visible);

protected:
    void changeEvent(QEvent *event) override;

private:
    void buildUi();
    int measureRowHeight() const;
    void rebuildList();
    QWidget *calendarRow(const bx::CalendarSection &calendar);
    void addGroup(const QString &title, const QVector<bx::CalendarSection> &calendars);
    void track(const QString &request);
    void openEditor(const QString &calendarId); // empty: a new calendar
    void closeBlocks();
    void saveEditor();
    void askDelete(const bx::CalendarSection &calendar);
    void onActionFinished(const QString &requestId);
    void onActionFailed(const QString &requestId, const QString &detail);
    void setStatus(const QString &text);
    void applyCollapsed();

    CalendarApi *m_api;
    CalendarCulture m_culture;
    QVector<bx::CalendarSection> m_calendars;
    QSet<QString> m_requests;
    bool m_collapsed = false;      // the user's choice
    bool m_fitCollapsed = false;   // the window is too narrow for it
    bool m_openedOverFit = false;  // the user opened it despite that
    int m_rowHeight = 0;
    QString m_editing; // id of the calendar in the editor
    QString m_deleting;
    QString m_color;
    PeopleSearch m_search;

    QWidget *m_body = nullptr;
    GlyphButton *m_toggle = nullptr;
    QLabel *m_title = nullptr;
    MiniCalendar *m_mini = nullptr;
    QVBoxLayout *m_list = nullptr;
    QLabel *m_status = nullptr;
    QFrame *m_editor = nullptr;
    QLineEdit *m_name = nullptr;
    QPushButton *m_save = nullptr;
    QVector<QPushButton *> m_swatches;
    QFrame *m_confirm = nullptr;
    QLabel *m_confirmText = nullptr;
    QFrame *m_peopleBlock = nullptr;
    EntityPicker *m_people = nullptr;
};

} // namespace bx::ui
