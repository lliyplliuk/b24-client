#include "ui/universal/record_list_view.h"

#include "ui/loading_indicator.h"
#include "core/tunables.h"
#include "core/universal/filter_period.h"
#include "ui/universal/field_cell_painter.h"
#include "ui/universal/record_filter_bar.h"
#include "ui/universal/record_list_model.h"
#include "ui/widget_role.h"

#include <QAction>
#include <QActionGroup>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <optional>
#include <utility>

namespace bx::ui {

namespace {

QSettings preferences()
{
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("bitrix24-client"),
                     QStringLiteral("bitrix24-client"));
}

QString keyPart(const QString &text)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(text.isEmpty() ? QStringLiteral("-") : text));
}

} // namespace

RecordListView::RecordListView(RecordSource *source, QWidget *parent)
    : QWidget(parent), m_model(new RecordListModel(source, this)), m_painter(new FieldCellPainter(this)),
      m_search(new QLineEdit(this)), m_columns(new QToolButton(this)), m_menu(new QMenu(this)),
      m_filters(new RecordFilterBar(this)), m_table(new QTableView(this)), m_state(new QLabel(this)),
      m_retry(new QPushButton(QStringLiteral("Повторить"), this)),
      m_more(new QPushButton(QStringLiteral("Загрузить ещё"), this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    auto *bar = new QHBoxLayout;
    bar->setContentsMargins(0, 0, 0, 0);
    m_search->setPlaceholderText(QStringLiteral("Поиск"));
    m_search->setAccessibleName(QStringLiteral("Поиск по списку"));
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);
    bar->addWidget(m_search, 1);
    m_columns->setText(QStringLiteral("Колонки"));
    m_columns->setAccessibleName(QStringLiteral("Колонки списка"));
    m_columns->setPopupMode(QToolButton::InstantPopup);
    m_columns->setMenu(m_menu);
    m_columns->setFocusPolicy(Qt::StrongFocus);
    bar->addWidget(m_columns);
    layout->addLayout(bar);
    layout->addWidget(m_filters);

    theme::setRole(m_table, theme::Role::List);
    m_table->setModel(m_model);
    m_table->setItemDelegate(m_painter);
    m_table->setAccessibleName(QStringLiteral("Записи"));
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setTabKeyNavigation(false);
    m_table->setShowGrid(false);
    m_table->setWordWrap(false);
    m_table->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_table->setFocusPolicy(Qt::StrongFocus);
    m_table->verticalHeader()->hide();
    auto *header = m_table->horizontalHeader();
    header->setSectionsClickable(true);
    header->setSortIndicatorShown(true);
    header->setStretchLastSection(true);
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(m_table, 1);

    auto *status = new QHBoxLayout;
    status->setContentsMargins(0, 0, 0, 0);
    theme::setRole(m_state, theme::Role::EmptyState);
    m_state->setAlignment(Qt::AlignCenter);
    m_state->setWordWrap(true);
    status->addWidget(m_state, 1);
    m_retry->setAccessibleName(QStringLiteral("Повторить загрузку"));
    status->addWidget(m_retry);
    m_more->setAccessibleName(QStringLiteral("Загрузить ещё записи"));
    status->addWidget(m_more);
    layout->addLayout(status);

    auto *find = new QAction(this);
    find->setShortcut(QKeySequence::Find);
    find->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(find, &QAction::triggered, this, [this] {
        m_search->setFocus(Qt::ShortcutFocusReason);
        m_search->selectAll();
    });
    addAction(find);
    auto *reload = new QAction(this);
    reload->setShortcut(QKeySequence::Refresh);
    reload->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(reload, &QAction::triggered, this, &RecordListView::load);
    addAction(reload);
    auto *addFilter = new QAction(this);
    addFilter->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));
    addFilter->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(addFilter, &QAction::triggered, m_filters, [this] { m_filters->openEditor(-1); });
    addAction(addFilter);

    // Typing searches after a pause (the model ignores a repeated text); Enter at once; clearing at once.
    m_searchTimer = new QTimer(this);
    m_searchTimer->setSingleShot(true);
    m_searchTimer->setInterval(tunables::kSearchDebounceMs);
    connect(m_searchTimer, &QTimer::timeout, this, [this] { m_model->setSearch(m_search->text()); });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        m_searchTimer->stop();
        m_model->setSearch(m_search->text());
    });
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (text.isEmpty()) {
            m_searchTimer->stop();
            m_model->setSearch(QString());
        } else {
            m_searchTimer->start();
        }
    });
    connect(m_retry, &QPushButton::clicked, m_model, &RecordListModel::retry);
    connect(m_more, &QPushButton::clicked, m_model, [this] { m_model->fetchMore(QModelIndex()); });
    connect(m_table, &QTableView::activated, this, [this](const QModelIndex &index) {
        if (const QString id = index.data(RecordListModel::RecordIdRole).toString(); !id.isEmpty())
            emit recordActivated(id);
    });
    connect(header, &QHeaderView::sortIndicatorChanged, this, [this](int section, Qt::SortOrder order) {
        if (m_syncingSort)
            return;
        if (m_model->isSortable(section))
            m_model->sortByField(m_model->fieldAt(section), order == Qt::DescendingOrder);
        syncSortIndicator();
    });
    connect(header, &QHeaderView::customContextMenuRequested, this, [this, header](const QPoint &point) {
        m_menu->exec(header->mapToGlobal(point));
    });
    connect(m_menu, &QMenu::aboutToShow, this, &RecordListView::rebuildMenu);
    connect(m_model, &RecordListModel::stateChanged, this, &RecordListView::presentState);
    connect(m_model, &RecordListModel::schemaChanged, this, &RecordListView::applySavedColumns);
    connect(m_model, &RecordListModel::schemaChanged, this, [this] {
        // The account is known before the schema: the storage key then names the right list.
        m_filters->setStorageKey(m_model->hasSchema() ? preferenceKey(QStringLiteral("filters")) : QString());
        m_filters->setSchema(m_model->schema());
    });
    connect(m_filters, &RecordFilterBar::conditionsChanged, this, &RecordListView::applyFilters);
    connect(m_model, &RecordListModel::columnsChanged, this, &RecordListView::syncSortIndicator);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &RecordListView::presentState);
    connect(m_model, &QAbstractItemModel::modelReset, this, &RecordListView::presentState);

    syncSortIndicator();
    presentState();
}

void RecordListView::setCulture(const FieldCellCulture &culture)
{
    m_model->setCulture(culture);
    syncFilterContext();
}

void RecordListView::setAvatarSource(RequisiteAvatarSource source)
{
    m_avatars = source;
    m_painter->setAvatarSource(std::move(source));
    m_table->viewport()->update();
    syncFilterContext();
}

void RecordListView::setEntitySearch(EntitySearch *search)
{
    m_search_source = search;
    syncFilterContext();
}

void RecordListView::setCurrentUserId(const QString &id) { m_filters->setCurrentUserId(id); }

void RecordListView::syncFilterContext()
{
    FieldEditorContext context;
    context.culture = m_model->culture();
    context.avatars = m_avatars;
    context.search = m_search_source;
    m_filters->setContext(context);
}

// Relative periods are resolved here, at the moment the filters are built, in the user's zone.
bool RecordListView::applyFilters()
{
    const FieldCellCulture &culture = m_model->culture();
    const FilterContext context =
        FilterContext::at(QDateTime::currentDateTimeUtc(), culture.zone, culture.names.firstDayOfWeek());
    QVector<FieldFilter> filters;
    for (const FilterCondition &condition : m_filters->conditions()) {
        const FieldDescriptor *field = m_model->schema().field(condition.field);
        if (!field)
            continue;
        if (const std::optional<FieldFilter> filter = condition.toFilter(*field, context))
            filters.append(*filter);
    }
    return m_model->setFilters(filters, RecordListModel::FilterLayer::User);
}

void RecordListView::setAccountScope(const QString &scope)
{
    m_accountScope = scope;
    m_search->blockSignals(true);
    m_search->clear();
    m_search->blockSignals(false);
    m_searchTimer->stop();
    m_model->reset();
    m_model->load();
}

void RecordListView::load()
{
    // «Сегодня» of a list left open overnight is today again; a changed filter already asked for the page.
    if (!applyFilters())
        m_model->load();
}

QString RecordListView::preferenceKey(const QString &part) const
{
    const EntityKey &entity = m_model->schema().entity;
    return QStringLiteral("ui/recordList/%1/%2/%3")
        .arg(keyPart(m_accountScope), keyPart(entity.domain + QLatin1Char(':') + entity.type + QLatin1Char(':') + entity.scope), part);
}

void RecordListView::applySavedColumns()
{
    if (!m_model->hasSchema())
        return;
    const QStringList saved = preferences().value(preferenceKey(QStringLiteral("columns"))).toStringList();
    if (!saved.isEmpty())
        m_model->setVisibleColumns(saved);
}

void RecordListView::saveColumns() const
{
    if (!m_model->hasSchema())
        return;
    auto settings = preferences();
    settings.setValue(preferenceKey(QStringLiteral("columns")), m_model->visibleColumns());
}

void RecordListView::setColumnVisible(const QString &code, bool visible)
{
    QStringList codes = m_model->visibleColumns();
    if (visible == codes.contains(code) || !m_model->schema().field(code))
        return;
    if (visible)
        codes.append(code);
    else if (codes.size() > 1)
        codes.removeAll(code);
    else
        return;
    m_model->setVisibleColumns(codes);
    saveColumns();
}

void RecordListView::rebuildMenu()
{
    // clear() deletes the actions but not the submenu objects: drop the previous «Сортировка».
    qDeleteAll(m_menu->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly));
    m_menu->clear();
    const EntitySchema &schema = m_model->schema();
    const QStringList visible = m_model->visibleColumns();
    for (const FieldDescriptor &field : schema.fields) {
        QAction *action = m_menu->addAction(field.displayTitle());
        action->setCheckable(true);
        action->setChecked(visible.contains(field.code));
        action->setEnabled(!(action->isChecked() && visible.size() == 1));
        const QString code = field.code;
        connect(action, &QAction::toggled, this, [this, code](bool on) { setColumnVisible(code, on); });
    }
    QMenu *order = m_menu->addMenu(QStringLiteral("Сортировка"));
    auto *fields = new QActionGroup(order);
    const RecordQuery &query = m_model->query();
    QAction *none = order->addAction(QStringLiteral("Без сортировки"));
    none->setCheckable(true);
    none->setChecked(query.sortField.isEmpty());
    fields->addAction(none);
    connect(none, &QAction::triggered, this, [this] { m_model->sortByField(QString(), false); syncSortIndicator(); });
    for (const FieldDescriptor &field : schema.fields) {
        if (!field.sortable || !FieldValue::orderable(field.type))
            continue;
        QAction *action = order->addAction(field.displayTitle());
        action->setCheckable(true);
        action->setChecked(query.sortField == field.code);
        fields->addAction(action);
        const QString code = field.code;
        connect(action, &QAction::triggered, this, [this, code] {
            m_model->sortByField(code, m_model->query().descending);
            syncSortIndicator();
        });
    }
    order->addSeparator();
    QAction *descending = order->addAction(QStringLiteral("По убыванию"));
    descending->setCheckable(true);
    descending->setChecked(query.descending);
    descending->setEnabled(!query.sortField.isEmpty());
    connect(descending, &QAction::toggled, this, [this](bool on) {
        m_model->sortByField(m_model->query().sortField, on);
        syncSortIndicator();
    });
}

void RecordListView::syncSortIndicator()
{
    m_syncingSort = true;
    const RecordQuery &query = m_model->query();
    const int column = m_model->columnOf(query.sortField);
    m_table->horizontalHeader()->setSortIndicator(column, query.descending ? Qt::DescendingOrder : Qt::AscendingOrder);
    m_syncingSort = false;
}

void RecordListView::presentState()
{
    using State = RecordListModel::State;
    const State state = m_model->state();
    const bool rows = m_model->rowCount() > 0;
    QString text;
    bool loading = false;
    switch (state) {
    case State::Idle: break;
    case State::Loading:
        text = QStringLiteral("Загрузка…");
        loading = true;
        break;
    case State::Ready:
        if (m_model->loadingMore()) {
            text = QStringLiteral("Загрузка…");
            loading = true;
        } else if (!rows && m_model->stalled()) {
            text = QStringLiteral("Пока ничего не найдено");
        }
        break;
    case State::Empty:
        text = m_model->query().search.isEmpty() && m_model->query().filters.isEmpty() ? QStringLiteral("Записей нет")
                                                                                       : QStringLiteral("Ничего не найдено");
        break;
    case State::Failed: text = m_model->errorText(); break;
    }
    m_table->setVisible(rows);
    m_state->setText(text);
    m_state->setAccessibleName(text);
    m_state->setVisible(!text.isEmpty());
    setLoadingIndicator(m_state, loading);
    m_retry->setVisible(state == State::Failed);
    m_more->setVisible(state == State::Ready && m_model->stalled() && !m_model->loadingMore());
    syncSortIndicator();
}

bool RecordListView::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::KeyPress)
        return QWidget::eventFilter(watched, event);
    const auto *key = static_cast<QKeyEvent *>(event);
    if (watched == m_search) {
        if (key->key() == Qt::Key_Escape && !m_search->text().isEmpty()) {
            m_search->clear();
            return true;
        }
        if (key->key() == Qt::Key_Down && !m_table->isHidden()) {
            m_table->setFocus(Qt::TabFocusReason);
            if (!m_table->currentIndex().isValid() && m_model->rowCount() > 0)
                m_table->setCurrentIndex(m_model->index(0, 0));
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace bx::ui
