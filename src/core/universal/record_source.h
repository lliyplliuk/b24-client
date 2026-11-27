#pragma once

#include "core/universal/entity_schema.h"
#include "core/universal/field_error.h"
#include "core/universal/record.h"
#include "core/universal/record_patch.h"
#include "core/universal/record_query.h"
#include "core/universal/record_source_error.h"

#include <QObject>
#include <QSet>

namespace bx {

// Asynchronous source of records of one entity. Every request returns a request id (never 0) and
// every answer echoes it, so a view tells a stale answer from the current one even for the same
// query or the same empty id (two creates). cancel() drops one request's answer, reset() drops all
// outstanding answers (account switch). Implementations: portal dialect adapters (cloud),
// MemoryRecordSource (demo and tests).
class RecordSource : public QObject {
    Q_OBJECT
public:
    explicit RecordSource(QObject *parent = nullptr);
    ~RecordSource() override;

    virtual quint64 requestSchema() = 0;
    // Empty cursor: first page. nextCursor in pageLoaded is empty after the last page.
    virtual quint64 requestPage(const RecordQuery &query, const QString &cursor) = 0;
    virtual quint64 requestRecord(const QString &id) = 0;
    // Empty id creates a record. Answer: recordSaved or saveRejected.
    virtual quint64 save(const QString &id, const RecordPatch &patch) = 0;
    virtual quint64 remove(const QString &id) = 0;

    // No answer will be emitted for the request. A write may still have reached the portal.
    virtual void cancel(quint64 request);
    // Drops every outstanding answer; requests made afterwards answer normally.
    virtual void reset();

signals:
    void schemaLoaded(quint64 request, const bx::EntitySchema &schema);
    void pageLoaded(quint64 request, const bx::RecordQuery &query, const QString &cursor,
                    const QVector<bx::Record> &rows, const QString &nextCursor);
    void recordLoaded(quint64 request, const bx::Record &record);
    // id is the one passed to save (empty for a create); record carries the stored id.
    void recordSaved(quint64 request, const QString &id, const bx::Record &record);
    void saveRejected(quint64 request, const QString &id, const QVector<bx::FieldError> &errors);
    void recordRemoved(quint64 request, const QString &id);
    // The record changed outside this client (pull): re-read it or drop it.
    void recordChanged(const QString &id);
    void failed(const bx::RecordSourceError &error);

protected:
    quint64 beginRequest();
    // True when the answer to request should be emitted; forgets the request either way.
    bool settle(quint64 request);

private:
    quint64 m_next = 1;
    quint64 m_firstLive = 1;
    QSet<quint64> m_cancelled;
};

} // namespace bx
