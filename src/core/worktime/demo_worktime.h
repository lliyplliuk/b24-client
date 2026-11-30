#pragma once

#include "core/worktime/worktime_api.h"

namespace bx {

// Worktime without a portal: the demo has no workday or timesheet, so every read reports the
// domain as unavailable and every change fails with an explanation. Colleagues' workdays are the
// demo people's (ids of DemoBackend): one at work, one on a break, one finished: each mark shows.
class DemoWorktime : public WorktimeApi {
    Q_OBJECT
public:
    explicit DemoWorktime(QObject *parent = nullptr);

    void requestWorkday() override;
    void changeWorkday(WorkdayAction action, const QString &report = {}) override;
    void changeWorkdayAt(WorkdayAction action, const QDate &date, const QTime &time, const QString &reason,
                         const QString &report = {}) override;
    void requestWorktimeSheet(const QDate &month) override;
    void exportWorktimeSheet(const QDate &month, const QString &targetPath) override;
    void requestColleagueWorkdays(const QStringList &userIds) override;
};

} // namespace bx
