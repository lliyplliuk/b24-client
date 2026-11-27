#pragma once

#include "cloud/cloud_module.h"
#include "cloud/portal_http.h"
#include "core/worktime/worktime_api.h"

#include <QJsonObject>
#include <memory>

class QNetworkReply;

namespace bx {

class CloudModuleHost;

// Worktime on the portal: the workday through /bitrix/tools/timeman.php, the timesheet page and
// its Excel export. The module is its own domain API, so the section talks to it directly.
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

    QLatin1String moduleId() const override { return id; }
    DomainApi *api() override { return this; }
    void reset() override;
    void sessionRenewed() override { reset(); }
    void registerOperations(OperationCatalog &) override {} // built-in operations name this module

private:
    using Fields = PortalHttp::Fields;
    struct Export;

    void queryWorkday(const QString &action, Fields fields, bool allowSessionRetry = true);
    void loadSheet(const QDate &month);
    void pollExport(const std::shared_ptr<Export> &job);
    void downloadExport(const std::shared_ptr<Export> &job, const QUrl &url);
    QNetworkReply *startRequest(const QUrl &url, const QByteArray &form, qsizetype limit);

    CloudModuleHost &m_host;
    QJsonObject m_workday;
    QNetworkReply *m_workdayReply = nullptr;
    QDate m_sheetMonth;
    bool m_loadingSheet = false;
    QDate m_exportMonth;
    Fields m_exportFields;
    std::weak_ptr<Export> m_export;
    quint64 m_revision = 0;
};

} // namespace bx
