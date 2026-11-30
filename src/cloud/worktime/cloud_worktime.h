#pragma once

#include "cloud/cloud_module.h"
#include "cloud/portal_http.h"
#include "core/worktime/worktime_api.h"

#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <memory>

class QNetworkReply;

namespace bx {

class CloudModuleHost;

// Worktime on the portal: the workday through /bitrix/tools/timeman.php, the timesheet page and
// its Excel export, and colleagues' workdays through REST timeman.status (USER_ID) in batches. The
// module is its own domain API, so the section talks to it directly.
class CloudWorktime final : public WorktimeApi, public CloudModule {
    Q_OBJECT
public:
    explicit CloudWorktime(CloudModuleHost &host);
    ~CloudWorktime() override;

    void requestWorkday() override;
    void changeWorkday(WorkdayAction action, const QString &report = {}) override;
    void changeWorkdayAt(WorkdayAction action, const QDate &date, const QTime &time, const QString &reason,
                         const QString &report = {}) override;
    void requestWorktimeSheet(const QDate &month) override;
    void exportWorktimeSheet(const QDate &month, const QString &targetPath) override;
    // TODO(проверить на портале): built from the REST documentation of timeman.status only.
    void requestColleagueWorkdays(const QStringList &userIds) override;

    QLatin1String moduleId() const override { return id; }
    DomainApi *api() override { return this; }
    void reset() override;
    // A renewed session of the same account: its rights stay, so a refusal of colleagues' workdays stays too.
    void sessionRenewed() override;
    void registerOperations(OperationCatalog &catalog) override; // colleagues' workdays; the rest are built in

private:
    using Fields = PortalHttp::Fields;
    struct Export;

    void queryWorkday(const QString &action, Fields fields, bool allowSessionRetry = true);
    void loadSheet(const QDate &month);
    void pollExport(const std::shared_ptr<Export> &job);
    void downloadExport(const std::shared_ptr<Export> &job, const QUrl &url);
    void readColleagueWorkdays(const QStringList &userIds);

    CloudModuleHost &m_host;
    QJsonObject m_workday;
    QPointer<QNetworkReply> m_workdayReply;
    QDate m_sheetMonth;
    bool m_loadingSheet = false;
    QDate m_exportMonth;
    Fields m_exportFields;
    std::weak_ptr<Export> m_export;
    quint64 m_revision = 0;
    quint64 m_colleagueRequests = 0;
    // Until the account changes: the whole feature is off (worktime off, the method unavailable, or every
    // person of a batch refused), or only these people are not asked (ACCESS_DENIED for them).
    bool m_colleaguesRefused = false;
    QSet<QString> m_refusedColleagues;
};

} // namespace bx
