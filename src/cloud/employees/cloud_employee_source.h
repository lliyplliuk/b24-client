#pragma once

#include "cloud/employees/employee_request.h"
#include "core/universal/record_source.h"

#include <QSet>

#include <functional>

namespace bx {

class CloudModuleHost;
class OperationCatalog;

// Employees of the portal as records of employeeSchema(): the schema with the company departments
// (department.get, every page), pages of user.get / user.search (EmployeeRequest), and for each page
// the messenger's data of its people (im.user.list.get: absence, last activity, applications). The
// absence filter has no REST counterpart: each portal page is filtered here and answered as is, even
// when nothing is left, with its cursor; the list asks for the next page itself (one request each). The list is read-only: save and remove are refused.
// TODO(проверить на портале, Ж-4): every call here is built from the REST documentation only.
class CloudEmployeeSource final : public RecordSource {
    Q_OBJECT
public:
    explicit CloudEmployeeSource(CloudModuleHost &host, QObject *parent = nullptr);
    ~CloudEmployeeSource() override;

    static void registerOperations(OperationCatalog &catalog);

    quint64 requestSchema() override;
    quint64 requestPage(const RecordQuery &query, const QString &cursor) override;
    quint64 requestRecord(const QString &id) override;
    quint64 save(const QString &id, const RecordPatch &patch) override;
    quint64 remove(const QString &id) override;
    void cancel(quint64 request) override;
    // Account change: every answer in flight is dropped and the departments are read again.
    void reset() override;

private:
    using Rows = QVector<Record>;
    void loadDepartments(quint64 request, const QString &cursor, QVector<FieldOption> collected);
    void finishSchema(quint64 request, const QVector<FieldOption> &departments);
    void loadPage(quint64 request, const RecordQuery &query, const QString &cursor);
    // Adds the messenger's data to the rows; done(rows, false) when it could not be read.
    void enrich(quint64 request, Rows rows, std::function<void(Rows rows, bool known)> done);
    void post(const EmployeeRequest &request, const QString &operation, std::function<void(const QJsonValue &)> onData,
              std::function<void(const QString &)> onError);
    // Answers on the next turn of the event loop, through the request bookkeeping.
    quint64 later(std::function<void(quint64)> answer);
    void fail(quint64 request, const QString &recordId, RecordSourceErrorKind kind, const QString &detail);
    // False once the request was cancelled or its account is gone: its chain of reads stops.
    bool live(quint64 request, quint64 revision) const;
    const EntitySchema &schema();

    CloudModuleHost &m_host;
    quint64 m_revision = 0;
    EntitySchema m_schema;
    bool m_hasSchema = false;
    QSet<quint64> m_dropped;
};

} // namespace bx
