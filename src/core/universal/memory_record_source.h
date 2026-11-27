#pragma once

#include "core/universal/record_source.h"

#include <functional>
#include <optional>

namespace bx {

// Records kept in memory: demo data and test double for list, card and form views. Answers come
// on later event-loop turns in request order, like a portal would. The cursor is the offset of the
// next record.
class MemoryRecordSource final : public RecordSource {
    Q_OBJECT
public:
    // pageSize comes from the caller (demo data or a test); 0 returns everything in one page.
    MemoryRecordSource(EntitySchema schema, int pageSize, QObject *parent = nullptr);

    // Adds or replaces records silently, keeping first-seen order.
    void seed(const QVector<Record> &records);
    // Adds or replaces a record as if it changed on the portal: emits recordChanged.
    void put(const Record &record);
    // The next save is refused with these errors, as a portal would refuse it.
    void rejectNextSave(const QVector<FieldError> &errors) { m_rejection = errors; }
    const Record *record(const QString &id) const;

    quint64 requestSchema() override;
    quint64 requestPage(const RecordQuery &query, const QString &cursor) override;
    quint64 requestRecord(const QString &id) override;
    quint64 save(const QString &id, const RecordPatch &patch) override;
    quint64 remove(const QString &id) override;

private:
    bool matches(const Record &record, const RecordQuery &query) const;
    QVector<Record> select(const RecordQuery &query) const;
    bool sortable(const QString &field) const;
    quint64 later(std::function<void(quint64)> answer);
    void fail(quint64 request, const QString &recordId, RecordSourceErrorKind kind, const QString &detail);
    void store(const Record &record);
    QString nextId() const;

    EntitySchema m_schema;
    int m_pageSize = 0;
    QVector<Record> m_records;
    std::optional<QVector<FieldError>> m_rejection;
};

} // namespace bx
