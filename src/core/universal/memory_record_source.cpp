#include "core/universal/memory_record_source.h"

#include <QTimer>

#include <algorithm>
#include <utility>

namespace bx {

MemoryRecordSource::MemoryRecordSource(EntitySchema schema, int pageSize, QObject *parent)
    : RecordSource(parent), m_schema(std::move(schema)), m_pageSize(pageSize)
{
}

void MemoryRecordSource::seed(const QVector<Record> &records)
{
    for (const Record &record : records)
        store(record);
}

void MemoryRecordSource::put(const Record &record)
{
    store(record);
    emit recordChanged(record.id);
}

const Record *MemoryRecordSource::record(const QString &id) const
{
    for (const Record &candidate : m_records)
        if (candidate.id == id)
            return &candidate;
    return nullptr;
}

void MemoryRecordSource::store(const Record &record)
{
    for (Record &existing : m_records)
        if (existing.id == record.id) {
            existing = record;
            return;
        }
    m_records.append(record);
}

QString MemoryRecordSource::nextId() const
{
    qint64 highest = 0;
    for (const Record &record : m_records)
        highest = std::max(highest, record.id.toLongLong());
    return QString::number(highest + 1);
}

quint64 MemoryRecordSource::later(std::function<void(quint64)> answer)
{
    const quint64 request = beginRequest();
    QTimer::singleShot(0, this, [this, request, answer = std::move(answer)] {
        if (settle(request))
            answer(request);
    });
    return request;
}

void MemoryRecordSource::fail(quint64 request, const QString &recordId, RecordSourceErrorKind kind,
                              const QString &detail)
{
    emit failed({request, recordId, kind, detail});
}

bool MemoryRecordSource::matches(const Record &record, const RecordQuery &query) const
{
    for (const FieldFilter &filter : query.filters) {
        const FieldValue value = record.value(filter.field);
        const bool any = std::any_of(filter.value.items().cbegin(), filter.value.items().cend(),
                                     [&value](const FieldValue::Item &wanted) {
                                         return value.items().contains(wanted);
                                     });
        if (!any)
            return false;
    }
    if (query.search.isEmpty())
        return true;
    // A title field that holds people or another reference (an employee list) is searched by the
    // titles of its references, as a portal searches people by name.
    if (const FieldDescriptor *title = m_schema.field(m_schema.titleField)) {
        const FieldValue value = record.value(title->code);
        for (int index = 0; index < value.count(); ++index)
            if (value.toReference(index).title.contains(query.search, Qt::CaseInsensitive))
                return true;
    }
    for (const FieldDescriptor &field : m_schema.fields) {
        if (field.type != FieldType::String && field.type != FieldType::Text)
            continue;
        for (const QString &text : record.value(field.code).texts())
            if (text.contains(query.search, Qt::CaseInsensitive))
                return true;
    }
    return false;
}

bool MemoryRecordSource::sortable(const QString &field) const
{
    const FieldDescriptor *descriptor = m_schema.field(field);
    return descriptor && descriptor->sortable && FieldValue::orderable(descriptor->type);
}

QVector<Record> MemoryRecordSource::select(const RecordQuery &query) const
{
    QVector<Record> rows;
    for (const Record &record : m_records)
        if (record.rights.read && matches(record, query))
            rows.append(record);
    if (!query.sortField.isEmpty())
        std::stable_sort(rows.begin(), rows.end(), [&query](const Record &left, const Record &right) {
            const int order = FieldValue::compare(left.value(query.sortField), right.value(query.sortField));
            return query.descending ? order > 0 : order < 0;
        });
    return rows;
}

quint64 MemoryRecordSource::requestSchema()
{
    return later([this](quint64 request) { emit schemaLoaded(request, m_schema); });
}

quint64 MemoryRecordSource::requestPage(const RecordQuery &query, const QString &cursor)
{
    return later([this, query, cursor](quint64 request) {
        if (!query.sortField.isEmpty() && !sortable(query.sortField)) {
            fail(request, QString(), RecordSourceErrorKind::InvalidQuery,
                 QStringLiteral("Поле нельзя сортировать: %1").arg(query.sortField));
            return;
        }
        bool ok = true;
        const int offset = cursor.isEmpty() ? 0 : cursor.toInt(&ok);
        const QVector<Record> rows = select(query);
        if (!ok || offset < 0 || offset > rows.size()) {
            fail(request, QString(), RecordSourceErrorKind::InvalidCursor,
                 QStringLiteral("Неизвестный курсор: %1").arg(cursor));
            return;
        }
        const int rest = int(rows.size()) - offset;
        const int count = m_pageSize > 0 ? std::min(m_pageSize, rest) : rest;
        const int end = offset + count;
        emit pageLoaded(request, query, cursor, rows.mid(offset, count),
                        end < rows.size() ? QString::number(end) : QString());
    });
}

quint64 MemoryRecordSource::requestRecord(const QString &id)
{
    return later([this, id](quint64 request) {
        const Record *found = record(id);
        if (!found || !found->rights.read) {
            fail(request, id, RecordSourceErrorKind::NotFound, QStringLiteral("Запись не найдена"));
            return;
        }
        emit recordLoaded(request, *found);
    });
}

quint64 MemoryRecordSource::save(const QString &id, const RecordPatch &patch)
{
    std::optional<QVector<FieldError>> rejection = std::exchange(m_rejection, std::nullopt);
    return later([this, id, patch, rejection](quint64 request) {
        const bool creating = id.isEmpty();
        Record target;
        if (!creating) {
            const Record *found = record(id);
            if (!found) {
                fail(request, id, RecordSourceErrorKind::NotFound, QStringLiteral("Запись не найдена"));
                return;
            }
            target = *found;
        }
        QVector<FieldError> errors = rejection ? *rejection : patch.validate(m_schema, target.rights, creating, target);
        if (errors.isEmpty() && !creating)
            errors = patch.conflicts(target);
        if (errors.isEmpty() && !patch.applyTo(target, m_schema))
            errors.append({QString(), FieldErrorKind::TypeMismatch, QString()});
        if (!errors.isEmpty()) {
            emit saveRejected(request, id, errors);
            return;
        }
        if (creating) {
            target.id = nextId();
            target.rights.update = true;
            target.rights.remove = true;
        }
        store(target);
        emit recordSaved(request, id, target);
        emit recordChanged(target.id);
    });
}

quint64 MemoryRecordSource::remove(const QString &id)
{
    return later([this, id](quint64 request) {
        const Record *found = record(id);
        if (!found) {
            fail(request, id, RecordSourceErrorKind::NotFound, QStringLiteral("Запись не найдена"));
            return;
        }
        if (!found->rights.remove) {
            fail(request, id, RecordSourceErrorKind::Forbidden, QStringLiteral("Нет прав на удаление"));
            return;
        }
        m_records.removeIf([&id](const Record &record) { return record.id == id; });
        emit recordRemoved(request, id);
    });
}

} // namespace bx
