#include "cloud/employees/cloud_employee_source.h"

#include "cloud/cloud_module_host.h"
#include "cloud/employees/employee_decoder.h"
#include "core/employees/employee_schema.h"
#include "core/notification_targets.h"
#include "core/operation_catalog.h"
#include "core/origin_guard.h"

#include <QDate>
#include <QTimer>

#include <utility>

using namespace Qt::StringLiterals;

namespace bx {

namespace {

// Operations of the module (architecture 3.1): reads repeat after transient failures; the list has no
// changes. Every id is the RecordSource request id, so each read has its own key.
constexpr QLatin1String kModule("employees");
constexpr OperationSpec kPageOp(QLatin1String("employees-page:"), 1, RequestPolicy::Required,
                                OperationAccess::Read, true, false, kModule, nullptr);
constexpr OperationSpec kUserOp(QLatin1String("employees-user:"), 1, RequestPolicy::Required,
                                OperationAccess::Read, true, false, kModule, nullptr);
// Optional: without departments the list still shows, only the department filter is empty.
constexpr OperationSpec kDepartmentsOp(QLatin1String("employees-departments:"), 1, RequestPolicy::Optional,
                                       OperationAccess::Read, true, false, kModule, nullptr);
// Optional: without the messenger's data the rows show without absence and applications.
constexpr OperationSpec kMessengerOp(QLatin1String("employees-messenger:"), 1, RequestPolicy::Optional,
                                     OperationAccess::Read, true, false, kModule, nullptr);

QString keyOf(const OperationSpec &spec, quint64 request)
{
    return OperationCatalog::key(spec, {QString::number(request)});
}

EntitySchema cloudSchema()
{
    EmployeeSchemaOptions options;
    // TODO(проверить на портале, Ж-4): application use from im.user.list.get (mobile_last_date,
    // desktop_last_date). Two-factor authentication has no web method: no column (employee_schema.h).
    options.appUsage = true;
    return employeeSchema(options);
}

} // namespace

CloudEmployeeSource::CloudEmployeeSource(CloudModuleHost &host, QObject *parent) : RecordSource(parent), m_host(host) {}

CloudEmployeeSource::~CloudEmployeeSource() = default;

void CloudEmployeeSource::registerOperations(OperationCatalog &catalog)
{
    for (const auto *spec : {&kPageOp, &kUserOp, &kDepartmentsOp, &kMessengerOp})
        catalog.add(*spec);
}

void CloudEmployeeSource::cancel(quint64 request)
{
    RecordSource::cancel(request);
    m_dropped.insert(request);
}

void CloudEmployeeSource::reset()
{
    RecordSource::reset();
    ++m_revision;
    m_dropped.clear();
    m_schema = EntitySchema();
    m_hasSchema = false;
}

bool CloudEmployeeSource::live(quint64 request, quint64 revision) const
{
    return revision == m_revision && !m_dropped.contains(request);
}

const EntitySchema &CloudEmployeeSource::schema()
{
    if (!m_hasSchema) {
        m_schema = cloudSchema();
        m_hasSchema = true;
    }
    return m_schema;
}

quint64 CloudEmployeeSource::later(std::function<void(quint64)> answer)
{
    const quint64 request = beginRequest();
    QTimer::singleShot(0, this, [this, request, answer = std::move(answer)] {
        if (settle(request))
            answer(request);
    });
    return request;
}

void CloudEmployeeSource::fail(quint64 request, const QString &recordId, RecordSourceErrorKind kind,
                               const QString &detail)
{
    m_dropped.remove(request);
    if (settle(request))
        emit failed({request, recordId, kind, detail});
}

void CloudEmployeeSource::post(const EmployeeRequest &request, const QString &operation,
                               std::function<void(const QJsonValue &)> onData,
                               std::function<void(const QString &)> onError)
{
    const QUrl url = OriginGuard(m_host.context().portalOrigin()).resolve(request.path());
    // The whole answer with its meta: the page cursor is REST "next", beside "result".
    m_host.http().webRequest(url, request.fields, operation, u"result"_s,
                             PortalHttp::Handler(std::move(onData), std::move(onError)), QString(), {}, true);
}

quint64 CloudEmployeeSource::requestSchema()
{
    const quint64 request = beginRequest();
    loadDepartments(request, QString(), {});
    return request;
}

void CloudEmployeeSource::loadDepartments(quint64 request, const QString &cursor, QVector<FieldOption> collected)
{
    const quint64 revision = m_revision;
    const QString operation = keyOf(kDepartmentsOp, request);
    post(EmployeeRequest::forDepartments(cursor), operation,
        [this, request, revision, operation, cursor, collected](const QJsonValue &response) mutable {
            if (!live(request, revision))
                return;
            const auto departments = employee_decoder::decodeDepartments(response);
            if (!departments) {
                m_host.context().failShape(operation);
                finishSchema(request, collected);
                return;
            }
            collected += departments->options;
            // Every page of the structure: the filter offers all departments, cells name them all.
            if (!departments->nextCursor.isEmpty() && departments->nextCursor != cursor)
                loadDepartments(request, departments->nextCursor, collected);
            else
                finishSchema(request, collected);
        },
        [this, request, revision, collected](const QString &) {
            if (live(request, revision))
                finishSchema(request, collected);
        });
}

void CloudEmployeeSource::finishSchema(quint64 request, const QVector<FieldOption> &departments)
{
    EntitySchema next = cloudSchema();
    setEmployeeDepartments(next, departments);
    m_schema = next;
    m_hasSchema = true;
    m_dropped.remove(request);
    if (settle(request))
        emit schemaLoaded(request, m_schema);
}

quint64 CloudEmployeeSource::requestPage(const RecordQuery &query, const QString &cursor)
{
    if (!EmployeeRequest::forQuery(query, cursor))
        return later([this, query](quint64 request) {
            emit failed({request, QString(), RecordSourceErrorKind::InvalidQuery,
                         u"Список сотрудников нельзя сортировать по этому полю: %1"_s.arg(query.sortField)});
        });
    const quint64 request = beginRequest();
    loadPage(request, query, cursor);
    return request;
}

void CloudEmployeeSource::loadPage(quint64 request, const RecordQuery &query, const QString &cursor)
{
    const auto rest = EmployeeRequest::forQuery(query, cursor);
    if (!rest)
        return fail(request, QString(), RecordSourceErrorKind::InvalidQuery, u"Неверный запрос списка"_s);
    const quint64 revision = m_revision;
    const QString operation = keyOf(kPageOp, request);
    const bool absentOnly = rest->absentOnly;
    post(*rest, operation,
        [this, request, revision, operation, query, cursor, absentOnly](const QJsonValue &response) {
            if (!live(request, revision))
                return;
            const auto page = employee_decoder::decodePage(schema(), response, [this](const QString &value) {
                return m_host.context().avatarUrlFromPortal(value);
            });
            if (!page) {
                m_host.context().failShape(operation);
                fail(request, QString(), RecordSourceErrorKind::Portal, u"Портал вернул сотрудников в другом формате"_s);
                return;
            }
            const QString next = page->nextCursor == cursor ? QString() : page->nextCursor;
            enrich(request, page->rows,
                [this, request, revision, query, cursor, next, absentOnly](Rows rows, bool known) {
                    if (!live(request, revision))
                        return;
                    if (absentOnly) {
                        if (!known) {
                            fail(request, QString(), RecordSourceErrorKind::Transport,
                                 u"Не удалось узнать, кто из сотрудников отсутствует"_s);
                            return;
                        }
                        // One portal page, one answer: a page without absent people comes back empty
                        // with its cursor, and the list asks for the next one (scroll or «Загрузить ещё»).
                        rows.removeIf([](const Record &row) {
                            return !row.value(employee_field::absent).toBool();
                        });
                    }
                    m_dropped.remove(request);
                    if (settle(request))
                        emit pageLoaded(request, query, cursor, rows, next);
                });
        },
        [this, request, revision](const QString &detail) {
            if (live(request, revision))
                fail(request, QString(), RecordSourceErrorKind::Portal, detail);
        });
}

void CloudEmployeeSource::enrich(quint64 request, Rows rows, std::function<void(Rows, bool)> done)
{
    QStringList ids;
    for (const Record &row : rows)
        ids.append(row.id);
    if (ids.isEmpty()) {
        done(std::move(rows), true);
        return;
    }
    const quint64 revision = m_revision;
    post(EmployeeRequest::forMessengerUsers(ids), keyOf(kMessengerOp, request),
        [this, request, revision, rows, done](const QJsonValue &response) mutable {
            if (!live(request, revision))
                return;
            const auto users = employee_decoder::messengerUsers(response.toObject().value(u"result"_s));
            const QDate today = QDate::currentDate();
            for (Record &row : rows)
                employee_decoder::applyMessengerUser(row, schema(), users.value(row.id), today);
            done(std::move(rows), true);
        },
        [this, request, revision, rows, done](const QString &) {
            if (live(request, revision))
                done(rows, false);
        });
}

quint64 CloudEmployeeSource::requestRecord(const QString &id)
{
    const QString userId = portalTaskIdentifier(id);
    if (userId.isEmpty())
        return later([this, id](quint64 request) {
            emit failed({request, id, RecordSourceErrorKind::NotFound, u"Сотрудник не найден"_s});
        });
    const quint64 request = beginRequest();
    const quint64 revision = m_revision;
    const QString operation = keyOf(kUserOp, request);
    post(EmployeeRequest::forUser(userId), operation,
        [this, request, revision, operation, userId](const QJsonValue &response) {
            if (!live(request, revision))
                return;
            const auto page = employee_decoder::decodePage(schema(), response, [this](const QString &value) {
                return m_host.context().avatarUrlFromPortal(value);
            });
            if (!page) {
                m_host.context().failShape(operation);
                fail(request, userId, RecordSourceErrorKind::Portal, u"Портал вернул сотрудника в другом формате"_s);
                return;
            }
            Rows rows;
            for (const Record &row : page->rows)
                if (row.id == userId)
                    rows.append(row);
            if (rows.isEmpty()) {
                fail(request, userId, RecordSourceErrorKind::NotFound, u"Сотрудник не найден"_s);
                return;
            }
            enrich(request, rows, [this, request, revision](Rows known, bool) {
                if (!live(request, revision))
                    return;
                m_dropped.remove(request);
                if (settle(request))
                    emit recordLoaded(request, known.first());
            });
        },
        [this, request, revision, userId](const QString &detail) {
            if (live(request, revision))
                fail(request, userId, RecordSourceErrorKind::Portal, detail);
        });
    return request;
}

quint64 CloudEmployeeSource::save(const QString &id, const RecordPatch &)
{
    return later([this, id](quint64 request) {
        emit failed({request, id, RecordSourceErrorKind::Forbidden, u"Список сотрудников только для чтения"_s});
    });
}

quint64 CloudEmployeeSource::remove(const QString &id)
{
    return later([this, id](quint64 request) {
        emit failed({request, id, RecordSourceErrorKind::Forbidden, u"Список сотрудников только для чтения"_s});
    });
}

} // namespace bx
