#pragma once

#include "core/domain_api.h"
#include "core/worktime.h"

#include <QDate>
#include <QTime>

namespace bx {

// Domain "Рабочее время": the workday status and actions, the monthly timesheet and its export.
class WorktimeApi : public DomainApi {
    Q_OBJECT
public:
    static constexpr QLatin1String id{"worktime"};

    explicit WorktimeApi(QObject *parent = nullptr);
    ~WorktimeApi() override;

    QLatin1String domainId() const override { return id; }

    virtual void requestWorkday() = 0;
    virtual void changeWorkday(WorkdayAction action, const QString &report = {}) = 0;
    virtual void changeWorkdayAt(WorkdayAction action, const QDate &date, const QTime &time, const QString &reason,
                                 const QString &report = {}) = 0;
    virtual void requestWorktimeSheet(const QDate &month) = 0;
    virtual void exportWorktimeSheet(const QDate &month, const QString &targetPath) = 0;

signals:
    void workdayLoaded(const WorkdayStatus &status);
    void workdayChanged(const WorkdayStatus &status);
    void worktimeSheetLoaded(const WorktimeSheet &sheet);
    void worktimeSheetExported(const QDate &month, const QString &targetPath);
};

} // namespace bx
