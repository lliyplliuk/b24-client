#include "ui/universal/record_list_model.h"

#include "ui/universal/field_cell.h"
#include "ui/universal/field_cell_renderer.h"

namespace bx::ui {

namespace {

QString failureText(const RecordSourceError &error)
{
    switch (error.kind) {
    case RecordSourceErrorKind::Transport: return QStringLiteral("Нет связи с порталом");
    case RecordSourceErrorKind::Forbidden: return QStringLiteral("Нет прав на просмотр");
    case RecordSourceErrorKind::NotFound: return QStringLiteral("Список не найден");
    case RecordSourceErrorKind::InvalidCursor:
    case RecordSourceErrorKind::InvalidQuery:
    case RecordSourceErrorKind::Portal: break;
    }
    return error.detail.isEmpty() ? QStringLiteral("Не удалось загрузить список") : error.detail;
}

} // namespace

RecordListModel::RecordListModel(RecordSource *source, QObject *parent)
    : QAbstractTableModel(parent), m_source(source)
{
    if (!source)
        return;
    connect(source, &RecordSource::schemaLoaded, this, &RecordListModel::schemaLoaded);
    connect(source, &RecordSource::pageLoaded, this,
            [this](quint64 request, const RecordQuery &, const QString &, const QVector<Record> &rows,
                   const QString &nextCursor) { pageLoaded(request, rows, nextCursor); });
    connect(source, &RecordSource::failed, this, &RecordListModel::requestFailed);
}

void RecordListModel::setCulture(const FieldCellCulture &culture)
{
    m_culture = culture;
    if (!m_rows.isEmpty() && !m_columns.isEmpty())
        emit dataChanged(index(0, 0), index(int(m_rows.size()) - 1, int(m_columns.size()) - 1));
}

void RecordListModel::setState(State state, const QString &error)
{
    m_state = state;
    m_error = state == State::Failed ? error : QString();
    emit stateChanged();
}

void RecordListModel::cancelPending()
{
    for (quint64 *request : {&m_schemaRequest, &m_firstRequest, &m_moreRequest}) {
        if (*request && m_source)
            m_source->cancel(*request);
        *request = 0;
    }
    m_moreFailed = false;
}

void RecordListModel::load()
{
    if (!m_source)
        return;
    if (m_hasSchema) {
        requestFirstPage();
        return;
    }
    cancelPending();
    m_schemaRequest = m_source->requestSchema();
    setState(State::Loading);
}

void RecordListModel::retry()
{
    if (m_moreFailed) {
        m_moreFailed = false;
        setState(State::Ready);
        fetchMore(QModelIndex());
        return;
    }
    load();
}

void RecordListModel::reset()
{
    if (m_source)
        m_source->reset(); // every outstanding answer is dropped by the source itself
    m_schemaRequest = m_firstRequest = m_moreRequest = 0;
    m_moreFailed = false;
    m_stalled = false;
    beginResetModel();
    m_schema = EntitySchema();
    m_hasSchema = false;
    m_columns.clear();
    m_rows.clear();
    m_rowById.clear();
    m_nextCursor.clear();
    m_query = RecordQuery();
    m_sectionFilters.clear();
    m_userFilters.clear();
    endResetModel();
    setState(State::Idle);
    emit schemaChanged();
    emit columnsChanged();
}

void RecordListModel::requestFirstPage()
{
    if (!m_source || !m_hasSchema)
        return;
    cancelPending();
    m_firstRequest = m_source->requestPage(m_query, QString());
    setState(State::Loading);
}

void RecordListModel::setSearch(const QString &text)
{
    const QString search = text.trimmed();
    if (search == m_query.search)
        return;
    m_query.search = search;
    requestFirstPage();
}

bool RecordListModel::setFilters(const QVector<FieldFilter> &filters, FilterLayer layer)
{
    QVector<FieldFilter> &own = layer == FilterLayer::Section ? m_sectionFilters : m_userFilters;
    if (filters == own)
        return false;
    own = filters;
    QVector<FieldFilter> combined = m_sectionFilters;
    combined += m_userFilters;
    if (combined == m_query.filters)
        return false;
    m_query.filters = combined;
    if (!m_source || !m_hasSchema)
        return false;
    requestFirstPage();
    return true;
}

void RecordListModel::sortByField(const QString &code, bool descending)
{
    if (!code.isEmpty()) {
        const FieldDescriptor *field = m_schema.field(code);
        if (!field || !field->sortable || !FieldValue::orderable(field->type))
            return;
    }
    if (code == m_query.sortField && (code.isEmpty() || descending == m_query.descending))
        return;
    m_query.sortField = code;
    m_query.descending = !code.isEmpty() && descending;
    requestFirstPage();
}

void RecordListModel::sort(int column, Qt::SortOrder order)
{
    if (column < 0) {
        sortByField(QString(), false);
        return;
    }
    if (isSortable(column))
        sortByField(fieldAt(column), order == Qt::DescendingOrder);
}

void RecordListModel::schemaLoaded(quint64 request, const EntitySchema &schema)
{
    if (request != m_schemaRequest || request == 0)
        return;
    m_schemaRequest = 0;
    beginResetModel();
    m_schema = schema;
    m_hasSchema = true;
    m_columns = columnsFor(defaultColumns());
    endResetModel();
    emit schemaChanged();
    emit columnsChanged();
    requestFirstPage();
}

void RecordListModel::pageLoaded(quint64 request, const QVector<Record> &rows, const QString &nextCursor)
{
    if (request == 0)
        return;
    if (request == m_firstRequest) {
        m_firstRequest = 0;
        beginResetModel();
        m_rows.clear();
        m_rowById.clear();
        for (const Record &record : rows) {
            if (m_rowById.contains(record.id)) {
                m_rows[m_rowById.value(record.id)] = record;
                continue;
            }
            m_rowById.insert(record.id, int(m_rows.size()));
            m_rows.append(record);
        }
        m_nextCursor = nextCursor;
        m_stalled = m_rows.isEmpty();
        endResetModel();
        // An empty page with a cursor is not the end of the list: the next page may hold records.
        setState(m_rows.isEmpty() && m_nextCursor.isEmpty() ? State::Empty : State::Ready);
        emitPageApplied(rows);
        return;
    }
    if (request != m_moreRequest)
        return; // an answer to an older query or cursor
    m_moreRequest = 0;
    QVector<Record> fresh;
    QSet<QString> freshIds;
    for (const Record &record : rows) {
        if (const int row = rowOfRecord(record.id); row >= 0) {
            m_rows[row] = record; // the record moved between pages: update it where it is
            if (!m_columns.isEmpty())
                emit dataChanged(index(row, 0), index(row, int(m_columns.size()) - 1));
            continue;
        }
        if (freshIds.contains(record.id))
            continue;
        freshIds.insert(record.id);
        fresh.append(record);
    }
    m_nextCursor = nextCursor;
    if (!fresh.isEmpty()) {
        const int first = int(m_rows.size());
        beginInsertRows(QModelIndex(), first, first + int(fresh.size()) - 1);
        for (const Record &record : fresh) {
            m_rowById.insert(record.id, int(m_rows.size()));
            m_rows.append(record);
        }
        endInsertRows();
    }
    m_stalled = fresh.isEmpty();
    setState(m_rows.isEmpty() && m_nextCursor.isEmpty() ? State::Empty : State::Ready);
    emitPageApplied(rows);
}

void RecordListModel::emitPageApplied(const QVector<Record> &rows)
{
    QStringList ids;
    for (const Record &record : rows)
        if (!ids.contains(record.id))
            ids.append(record.id);
    if (!ids.isEmpty())
        emit pageApplied(ids);
}

void RecordListModel::requestFailed(const RecordSourceError &error)
{
    if (error.request == 0)
        return;
    if (error.request == m_schemaRequest)
        m_schemaRequest = 0;
    else if (error.request == m_firstRequest)
        m_firstRequest = 0;
    else if (error.request == m_moreRequest) {
        m_moreRequest = 0;
        m_moreFailed = true;
    } else
        return;
    setState(State::Failed, failureText(error));
}

QStringList RecordListModel::defaultColumns() const
{
    QStringList shown;
    QStringList all;
    for (const FieldDescriptor &field : m_schema.fields) {
        all << field.code;
        if (!field.hidden)
            shown << field.code;
    }
    return shown.isEmpty() ? all : shown;
}

QStringList RecordListModel::visibleColumns() const
{
    QStringList codes;
    for (const FieldDescriptor &field : m_columns)
        codes << field.code;
    return codes;
}

QVector<FieldDescriptor> RecordListModel::columnsFor(const QStringList &codes) const
{
    QVector<FieldDescriptor> columns;
    QSet<QString> seen;
    for (const QString &code : codes) {
        const FieldDescriptor *field = m_schema.field(code);
        if (!field || seen.contains(code))
            continue;
        seen.insert(code);
        columns.append(*field);
    }
    return columns;
}

void RecordListModel::setVisibleColumns(const QStringList &codes)
{
    QVector<FieldDescriptor> columns = columnsFor(codes);
    if (columns.isEmpty())
        columns = columnsFor(defaultColumns());
    QStringList chosen;
    for (const FieldDescriptor &field : columns)
        chosen << field.code;
    if (chosen == visibleColumns())
        return;
    beginResetModel();
    m_columns = columns;
    endResetModel();
    emit columnsChanged();
}

int RecordListModel::columnOf(const QString &code) const
{
    for (int column = 0; column < m_columns.size(); ++column)
        if (m_columns.at(column).code == code)
            return column;
    return -1;
}

QString RecordListModel::fieldAt(int column) const
{
    return column >= 0 && column < m_columns.size() ? m_columns.at(column).code : QString();
}

bool RecordListModel::isSortable(int column) const
{
    if (column < 0 || column >= m_columns.size())
        return false;
    const FieldDescriptor &field = m_columns.at(column);
    return field.sortable && FieldValue::orderable(field.type);
}

QString RecordListModel::rowAccessibleName(int row) const
{
    if (row < 0 || row >= m_rows.size())
        return QString();
    const Record &record = m_rows.at(row);
    if (const FieldDescriptor *title = m_schema.field(m_schema.titleField)) {
        const QString text = FieldCellRenderer::text(*title, record.value(title->code), m_culture);
        if (!text.isEmpty() && !record.value(title->code).isEmpty())
            return text;
    }
    for (const FieldDescriptor &field : m_columns) {
        const FieldValue value = record.value(field.code);
        if (value.isEmpty())
            continue;
        if (const QString text = FieldCellRenderer::text(field, value, m_culture); !text.isEmpty())
            return text;
    }
    return QStringLiteral("Запись %1").arg(record.id);
}

void RecordListModel::setCellDecorator(CellDecorator decorator)
{
    m_decorator = std::move(decorator);
    refreshCells();
}

void RecordListModel::refreshCells()
{
    if (!m_rows.isEmpty() && !m_columns.isEmpty())
        emit dataChanged(index(0, 0), index(int(m_rows.size()) - 1, int(m_columns.size()) - 1));
}

int RecordListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

int RecordListModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_columns.size());
}

QVariant RecordListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size() || index.column() >= m_columns.size())
        return QVariant();
    const Record &record = m_rows.at(index.row());
    const FieldDescriptor &field = m_columns.at(index.column());
    switch (role) {
    case RecordIdRole: return record.id;
    case FieldCodeRole: return field.code;
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
    case Qt::AccessibleTextRole:
    case Qt::TextAlignmentRole:
    case FieldCellRole: break;
    default: return QVariant();
    }
    FieldCell cell = FieldCellRenderer::render(field, record.value(field.code), m_culture);
    if (m_decorator)
        m_decorator(record, field, cell);
    switch (role) {
    case Qt::DisplayRole:
    case Qt::ToolTipRole: return cell.text;
    case Qt::AccessibleTextRole: return cell.accessibleName;
    case Qt::TextAlignmentRole:
        return int((cell.numeric ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter);
    default: return QVariant::fromValue(cell);
    }
}

QVariant RecordListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Vertical) {
        if (role == Qt::DisplayRole || role == Qt::AccessibleTextRole)
            return rowAccessibleName(section);
        return QVariant();
    }
    if (section < 0 || section >= m_columns.size())
        return QVariant();
    const FieldDescriptor &field = m_columns.at(section);
    if (role == Qt::DisplayRole)
        return field.displayTitle();
    if (role == Qt::AccessibleTextRole) {
        QString name = field.displayTitle();
        if (field.code == m_query.sortField)
            name += m_query.descending ? QStringLiteral(", по убыванию") : QStringLiteral(", по возрастанию");
        else if (isSortable(section))
            name += QStringLiteral(", можно сортировать");
        return name;
    }
    return QVariant();
}

Qt::ItemFlags RecordListModel::flags(const QModelIndex &index) const
{
    return index.isValid() ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::NoItemFlags;
}

bool RecordListModel::canFetchMore(const QModelIndex &parent) const
{
    return !parent.isValid() && m_source && !m_nextCursor.isEmpty() && m_state == State::Ready
        && m_schemaRequest == 0 && m_firstRequest == 0 && m_moreRequest == 0 && !m_moreFailed;
}

void RecordListModel::fetchMore(const QModelIndex &parent)
{
    if (!canFetchMore(parent))
        return;
    m_moreRequest = m_source->requestPage(m_query, m_nextCursor);
    emit stateChanged();
}

} // namespace bx::ui
