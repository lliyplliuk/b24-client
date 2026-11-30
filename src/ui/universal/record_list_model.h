#pragma once

#include "core/universal/record_source.h"
#include "ui/universal/field_cell.h"
#include "ui/universal/field_cell_culture.h"

#include <QAbstractTableModel>
#include <QHash>
#include <QPointer>

#include <functional>

namespace bx::ui {

// Records of one RecordSource as a table: columns are schema fields (the visible ones, in the
// user's order), rows are records. Pages come by cursor when the view scrolls to the end
// (fetchMore); a record already in the list is updated in place, never added twice. Every request
// keeps its request id, and an answer to any other id (an older search or sort, a request before
// reset) is dropped. Sort, search and filters become a RecordQuery for the source; the model never sorts or
// filters itself.
class RecordListModel final : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Role { RecordIdRole = Qt::UserRole + 41, FieldCodeRole };
    // Idle: nothing asked yet (or after reset). Loading: the schema or the first page is on its way
    // (rows of the previous query stay until it arrives). Failed: the last request failed; rows
    // loaded before stay.
    enum class State { Idle, Loading, Ready, Empty, Failed };

    explicit RecordListModel(RecordSource *source, QObject *parent = nullptr);

    void setCulture(const FieldCellCulture &culture);
    const FieldCellCulture &culture() const { return m_culture; }

    // A section's own marks on a cell, added after the renderer (FieldCell::caption and badge): the
    // list itself never makes them. refreshCells() after what the decorator reads changed.
    using CellDecorator = std::function<void(const Record &record, const FieldDescriptor &field, FieldCell &cell)>;
    void setCellDecorator(CellDecorator decorator);
    bool hasCellDecorator() const { return bool(m_decorator); }
    void refreshCells();

    // The schema if not known yet, then the first page of the current query.
    void load();
    // After Failed: repeats what failed (the next page, or the schema and the first page).
    void retry();
    // Account switch: drops every outstanding answer of the source, the schema, the rows and the
    // query. Call load() for the new account.
    void reset();

    void setSearch(const QString &text);
    // Filters of the query (RecordQuery::filters), in the source's terms. Two layers combine with AND:
    // Section filters (the section's own bar, e.g. employees) come first, User filters (the generic
    // RecordFilterBar of RecordListView) after them; the query carries section + user filters. Each
    // layer replaces only its own part. The same filters of a layer ask nothing. When the combined
    // query changed and the schema is known, asks for the first page and returns true. reset()
    // clears both layers like the search.
    enum class FilterLayer { Section, User };
    bool setFilters(const QVector<FieldFilter> &filters, FilterLayer layer = FilterLayer::Section);
    // Sorts by the field of a sortable column; other fields are ignored. Empty code: source order.
    void sortByField(const QString &code, bool descending);
    const RecordQuery &query() const { return m_query; }

    bool hasSchema() const { return m_hasSchema; }
    const EntitySchema &schema() const { return m_schema; }
    // Fields not hidden by the schema, in schema order; every field when all are hidden.
    QStringList defaultColumns() const;
    QStringList visibleColumns() const;
    // Unknown and repeated codes are dropped; an empty choice falls back to defaultColumns().
    void setVisibleColumns(const QStringList &codes);
    int columnOf(const QString &code) const;
    QString fieldAt(int column) const;
    bool isSortable(int column) const;

    State state() const { return m_state; }
    bool loadingMore() const { return m_moreRequest != 0; }
    bool hasMore() const { return !m_nextCursor.isEmpty(); }
    // The last page brought no new rows but the source has more (a source that filters pages itself):
    // scrolling cannot ask for the next one, so the view offers «Загрузить ещё» — one request a click.
    bool stalled() const { return m_stalled && hasMore(); }
    QString errorText() const { return m_error; }

    int rowOfRecord(const QString &id) const { return m_rowById.value(id, -1); }
    const Record &recordAt(int row) const { return m_rows.at(row); }
    // What a screen reader calls the row: the title field, else the first filled visible cell.
    QString rowAccessibleName(int row) const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    bool canFetchMore(const QModelIndex &parent) const override;
    void fetchMore(const QModelIndex &parent) override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

signals:
    void stateChanged();
    void schemaChanged();
    void columnsChanged();
    // A page of the current query was taken into the list: the ids of its records, in page order.
    void pageApplied(const QStringList &recordIds);

private:
    void requestFirstPage();
    void cancelPending();
    void setState(State state, const QString &error = QString());
    void schemaLoaded(quint64 request, const EntitySchema &schema);
    void pageLoaded(quint64 request, const QVector<Record> &rows, const QString &nextCursor);
    void requestFailed(const RecordSourceError &error);
    void emitPageApplied(const QVector<Record> &rows);
    QVector<FieldDescriptor> columnsFor(const QStringList &codes) const;

    QPointer<RecordSource> m_source;
    FieldCellCulture m_culture;
    CellDecorator m_decorator;
    EntitySchema m_schema;
    bool m_hasSchema = false;
    QVector<FieldDescriptor> m_columns;
    RecordQuery m_query;
    QVector<FieldFilter> m_sectionFilters;
    QVector<FieldFilter> m_userFilters;
    QVector<Record> m_rows;
    QHash<QString, int> m_rowById;
    QString m_nextCursor;
    quint64 m_schemaRequest = 0;
    quint64 m_firstRequest = 0;
    quint64 m_moreRequest = 0;
    bool m_moreFailed = false;
    bool m_stalled = false;
    State m_state = State::Idle;
    QString m_error;
};

} // namespace bx::ui
