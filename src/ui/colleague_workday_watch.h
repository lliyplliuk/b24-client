#pragma once

#include "core/worktime/colleague_workday.h"
#include "ui/colleague_workday_badge.h"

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

// The colleagues' workdays one surface shows («Сотрудники», the chat list, the header of a personal
// chat), the one reader they all use. States live in one store per domain shared by every watch: a
// person read for one surface is known to the others, and nobody is asked again within
// tunables::kColleagueWorkdayPollMs. request() reads the people a surface just got (a loaded page,
// an opened chat). While the surface is on screen (visible, its window not minimized) the people it
// names (`onScreen`) are read every interval; hidden, minimized or in another section nothing is
// read, and back on screen what is due is read at once; refreshSoon reads it once events pause
// (tunables::kColleagueWorkdayDebounceMs after the last one). When the domain says the
// user may not see them, every state is dropped (changed()) and nothing is asked until clear().
class ColleagueWorkdayStore;

class ColleagueWorkdayWatch final : public QObject {
    Q_OBJECT
public:
    ColleagueWorkdayWatch(WorktimeApi *api, QWidget *surface, std::function<QStringList()> onScreen);

    void request(const QStringList &userIds);
    // The people on screen changed (rows came, the list scrolled or resized): reads the ones due in one
    // batch, tunables::kColleagueWorkdayDebounceMs after the last such call.
    void refreshSoon();
    ColleagueWorkday state(const QString &userId) const;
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

    ColleagueWorkdayStore *m_store;
    QWidget *m_surface;
    std::function<QStringList()> m_onScreen;
    QPointer<QWidget> m_window;
    QTimer *m_poll;
    QTimer *m_settle;
    bool m_refreshQueued = false;
    quint64 m_reads = 0;
};

} // namespace bx::ui
