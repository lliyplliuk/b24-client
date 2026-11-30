#include "core/worktime/worktime_api.h"

namespace bx {

WorktimeApi::WorktimeApi(QObject *parent) : DomainApi(parent) {}

WorktimeApi::~WorktimeApi() = default;

void WorktimeApi::requestColleagueWorkdays(const QStringList &) {}

} // namespace bx
