#pragma once

#include "core/worktime/colleague_workday.h"
#include "ui/glyphs.h"

#include <QColor>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QStringList>

#include <functional>
#include <optional>

class QTimer;
class QWidget;

namespace bx {
class WorktimeApi;
}

namespace bx::ui {

// The mark of a colleague's workday on a photo: a glyph in a token colour. None for a day not
// started (the words say it) and for an unknown one.
struct ColleagueWorkdayBadge {
    Glyph glyph;
    QColor color;
};
std::optional<ColleagueWorkdayBadge> colleagueWorkdayBadge(ColleagueWorkday state);

// The colleagues' workdays one surface shows («Сотрудники», the header of a personal chat), the one
// reader both use. request() reads the people a surface just got (a loaded page, an opened chat).
// While the surface is on screen (visible, its window not minimized) the people it names (`onScreen`)
// are read again every tunables::kColleagueWorkdayPollMs; hidden, minimized or in another section
// nothing is read, and back on screen they are read at once. The last known state of each person
// stays; when the domain says the user may not see them, every state is dropped (changed()) and
// nothing is asked until clear().
class ColleagueWorkdayWatch final : public QObject {
    Q_OBJECT
public:
    ColleagueWorkdayWatch(WorktimeApi *api, QWidget *surface, std::function<QStringList()> onScreen);

    void request(const QStringList &userIds);
    ColleagueWorkday state(const QString &userId) const { return m_states.value(userId, ColleagueWorkday::Unknown); }
    // Account change: the states of the previous account go, and the new account is asked again.
    void clear();

signals:
    void changed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool surfaceOnScreen() const;
    // Reads what is on screen, once per turn of the event loop however many events asked.
    void scheduleRefresh();
    void refresh();
    void followWindow();
    void dropStates();

    QPointer<WorktimeApi> m_api;
    QWidget *m_surface;
    std::function<QStringList()> m_onScreen;
    QPointer<QWidget> m_window;
    QTimer *m_poll;
    QHash<QString, ColleagueWorkday> m_states;
    bool m_refreshQueued = false;
    quint64 m_reads = 0;
    bool m_unavailable = false; // the domain said the user may not see them: nothing is asked
};

} // namespace bx::ui
