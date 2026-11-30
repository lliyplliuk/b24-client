#include "core/worktime/demo_worktime.h"

#include "core/operations.h"

namespace bx {

DemoWorktime::DemoWorktime(QObject *parent) : WorktimeApi(parent) {}

void DemoWorktime::requestWorkday()
{
    emit workdayLoaded({});
}

void DemoWorktime::changeWorkday(WorkdayAction, const QString &)
{
    emit failed(operationKey(OperationKind::WorkdayChange), QStringLiteral("Рабочий день недоступен"));
}

void DemoWorktime::changeWorkdayAt(WorkdayAction, const QDate &, const QTime &, const QString &, const QString &)
{
    emit failed(operationKey(OperationKind::WorkdayChange), QStringLiteral("Изменение времени рабочего дня недоступно"));
}

void DemoWorktime::requestWorktimeSheet(const QDate &month)
{
    emit worktimeSheetLoaded({month, {}, false, QStringLiteral("Табель недоступен")});
}

void DemoWorktime::exportWorktimeSheet(const QDate &month, const QString &)
{
    emit failed(operationKey(OperationKind::WorktimeExport, month.toString(QStringLiteral("yyyy-MM"))),
                QStringLiteral("Экспорт табеля недоступен"));
}

void DemoWorktime::requestColleagueWorkdays(const QStringList &userIds)
{
    static const QHash<QString, ColleagueWorkday> demo{{QStringLiteral("1"), ColleagueWorkday::Running},
                                                       {QStringLiteral("2"), ColleagueWorkday::NotStarted},
                                                       {QStringLiteral("3"), ColleagueWorkday::Paused}};
    QHash<QString, ColleagueWorkday> known;
    for (const QString &id : userIds)
        if (demo.contains(id))
            known.insert(id, demo.value(id));
    if (!known.isEmpty())
        emit colleagueWorkdaysLoaded(known);
}

} // namespace bx
