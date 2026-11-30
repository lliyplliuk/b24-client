#include "ui/employees/employees_section.h"

#include "core/backend.h"
#include "core/employees/employee_schema.h"
#include "core/employees/employees_api.h"
#include "core/worktime/worktime_api.h"
#include "ui/colleague_workday_watch.h"
#include "core/visible_areas.h"
#include "ui/employees/employee_filter_bar.h"
#include "ui/navigator.h"
#include "ui/section_host.h"
#include "ui/theme.h"
#include "ui/widget_role.h"
#include "ui/section_registry.h"
#include "ui/universal/record_list_model.h"
#include "ui/universal/record_list_view.h"

#include <QUrl>

#include <algorithm>

#include <QLabel>
#include <QScrollBar>
#include <QTableView>
#include <QVBoxLayout>

namespace bx::ui {

namespace {

const QString kOperationPrefix = QStringLiteral("employees-");

} // namespace

EmployeesSection::EmployeesSection(const SectionContext &context)
    : m_backend(context.backend)
    , m_host(context.host)
    , m_api(context.backend->domains().get<EmployeesApi>())
    , m_root(new QWidget(context.parent))
{
    m_root->setObjectName(QStringLiteral("employeesSection"));
    m_filters = new EmployeeFilterBar(m_root);
    m_list = new RecordListView(m_api ? m_api->records() : nullptr, m_root);
    auto *layout = new QVBoxLayout(m_root);
    layout->setContentsMargins(theme::space::L, theme::space::M, theme::space::L, theme::space::M);
    layout->setSpacing(theme::space::S);
    auto *title = new QLabel(QStringLiteral("Сотрудники"), m_root);
    theme::setTextRole(title, theme::TextRole::Page);
    layout->addWidget(title);
    // The department and the two checkboxes sit in the list's own toolbar, next to the search line.
    m_list->setSectionFilters(m_filters);
    layout->addWidget(m_list, 1);

    RecordListModel *model = m_list->model();
    connect(model, &RecordListModel::schemaChanged, this, [this, model] {
        const FieldDescriptor *department = model->schema().field(employee_field::department);
        m_filters->setDepartments(department ? department->options : QVector<FieldOption>());
    });
    connect(m_filters, &EmployeeFilterBar::filterChanged, this,
            [this, model] { model->setFilters(m_filters->filter().toFilters()); });
    connect(m_list, &RecordListView::recordActivated, this, &EmployeesSection::openEmployee);
    connect(m_list, &RecordListView::resetRequested, m_filters, &EmployeeFilterBar::reset);

    // The workday under the name: one request for the people of each page as it arrives.
    m_workdays = new ColleagueWorkdayWatch(context.backend->domains().get<WorktimeApi>(), m_list,
                                           [this] { return visibleIds(); });
    m_list->setCellDecorator([this](const Record &record, const FieldDescriptor &field, FieldCell &cell) {
        if (field.code != employee_field::name)
            return;
        const ColleagueWorkday state = m_workdays->state(record.id);
        cell.caption = colleagueWorkdayText(state);
        if (const auto badge = colleagueWorkdayBadge(state)) {
            cell.badge = badge->glyph;
            cell.badgeColor = badge->color;
        }
        if (!cell.caption.isEmpty())
            cell.accessibleName += QStringLiteral(", ") + cell.caption;
    });
    connect(m_workdays, &ColleagueWorkdayWatch::changed, this, [this, model] {
        model->refreshCells();
        m_list->refitColumns(); // a caption may be wider than the name
    });
    connect(model, &RecordListModel::pageApplied, m_workdays, &ColleagueWorkdayWatch::request);

    if (SectionHost *host = m_host) {
        m_list->setAvatarSource([host](const QUrl &url) { return host->avatarPhoto(url); });
        connect(model, &QAbstractItemModel::modelReset, this, &EmployeesSection::requestVisibleAvatars);
        connect(model, &QAbstractItemModel::rowsInserted, this, &EmployeesSection::requestVisibleAvatars);
        connect(m_list->table()->verticalScrollBar(), &QScrollBar::valueChanged, this,
                &EmployeesSection::requestVisibleAvatars);
    }
}

void EmployeesSection::requestVisibleAvatars()
{
    RecordListModel *model = m_list->model();
    if (!m_host || model->rowCount() == 0)
        return;
    QTableView *table = m_list->table();
    const int first = std::max(0, table->rowAt(0));
    int last = table->rowAt(table->viewport()->height() - 1);
    if (last < 0)
        last = model->rowCount() - 1; // a short list, or not laid out yet
    for (int row = first; row <= last && row < model->rowCount(); ++row) {
        const QUrl url = model->recordAt(row).value(employee_field::name).toReference().avatar;
        // The shell skips addresses it has or is loading and keeps its own limit of parallel loads.
        if (!url.isEmpty() && !m_host->avatarPhoto(url))
            m_host->requestAvatarPhoto(url);
    }
}

QStringList EmployeesSection::visibleIds() const
{
    RecordListModel *model = m_list->model();
    QStringList ids;
    if (model->rowCount() == 0)
        return ids;
    QTableView *table = m_list->table();
    const int first = std::max(0, table->rowAt(0));
    int last = table->rowAt(table->viewport()->height() - 1);
    if (last < 0)
        last = model->rowCount() - 1;
    for (int row = first; row <= last && row < model->rowCount(); ++row)
        ids.append(model->recordAt(row).id);
    return ids;
}

void EmployeesSection::avatarsLoaded()
{
    m_list->table()->viewport()->update();
    requestVisibleAvatars(); // the shell loads a few at a time: ask for the rest
}

QWidget *EmployeesSection::widget() const
{
    return m_root;
}

void EmployeesSection::ensureLoaded()
{
    if (m_loaded)
        return;
    m_loaded = true;
    m_list->setAccountScope(m_backend->settingsScope());
}

void EmployeesSection::activate()
{
    ensureLoaded();
}

void EmployeesSection::deactivate() {}

void EmployeesSection::refresh(SectionRefresh kind)
{
    if (!m_loaded) {
        ensureLoaded();
        return;
    }
    if (kind == SectionRefresh::Full)
        m_list->load();
}

void EmployeesSection::resetAccount(bool)
{
    // The rows and filters of the previous account go at once; the list is read again for the new
    // account the next time the section is shown.
    m_filters->clear();
    m_workdays->clear();
    m_list->model()->reset();
    m_loaded = false;
}

bool EmployeesSection::handleFailure(SectionFailure &failure)
{
    // The list shows its own failures (state line with «Повторить»), so the footer stays quiet.
    return failure.operation.startsWith(kOperationPrefix);
}

void EmployeesSection::openEmployee(const QString &id)
{
    if (id.isEmpty())
        return;
    emit employeeOpenRequested(id);
    if (const Navigator *navigator = m_host ? m_host->navigator() : nullptr) {
        Navigator::Context context;
        context.source = m_root;
        navigator->open(NavTarget{QStringLiteral("people"), QStringLiteral("person"), id, {}}, context);
    }
}

void registerEmployeesSection(SectionRegistry &registry)
{
    registry.add({QString(area::employees), QStringLiteral("Сотрудники"), {}, Glyph::Person,
                  [](const SectionContext &context) { return new EmployeesSection(context); },
                  {},
                  [](Backend &backend) { return backend.domains().get<EmployeesApi>() != nullptr; }});
}

} // namespace bx::ui
