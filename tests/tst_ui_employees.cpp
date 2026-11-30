#include "pilot_fixture.h"
#include "workspace_sections.h"

#include "core/employees/demo_employees.h"
#include "core/employees/employee_filter.h"
#include "core/employees/employee_schema.h"
#include "core/worktime/colleague_workday.h"
#include "ui/employees/employee_filter_bar.h"
#include "ui/employees/employees_section.h"
#include "ui/navigator.h"
#include "ui/section_host.h"
#include "ui/theme.h"
#include "ui/universal/field_cell.h"
#include "ui/universal/field_cell_painter.h"
#include "ui/universal/record_filter_bar.h"
#include "ui/universal/record_list_model.h"
#include "ui/universal/record_list_view.h"

#include <QApplication>
#include <QCheckBox>
#include <QLabel>
#include <QComboBox>
#include <QLineEdit>
#include <QHash>
#include <QFontMetrics>
#include <QHeaderView>
#include <QTableView>
#include <QListWidget>
#include <QPixmap>
#include <QUrl>
#include <QSignalSpy>
#include <QTest>
#include <QToolButton>

#include <utility>

using namespace bx;
using namespace bx::test;

namespace {

// A record source the test answers by hand; every page request is kept with its query.
class RecordingSource final : public RecordSource {
public:
    struct Page {
        quint64 request;
        RecordQuery query;
        QString cursor;
    };

    explicit RecordingSource(EntitySchema schema) : m_schema(std::move(schema)) {}

    quint64 requestSchema() override
    {
        schemaRequests.append(beginRequest());
        return schemaRequests.last();
    }
    quint64 requestPage(const RecordQuery &query, const QString &cursor) override
    {
        pages.append({beginRequest(), query, cursor});
        return pages.last().request;
    }
    quint64 requestRecord(const QString &) override { return beginRequest(); }
    quint64 save(const QString &, const RecordPatch &) override { return beginRequest(); }
    quint64 remove(const QString &) override { return beginRequest(); }

    void answerSchema()
    {
        const quint64 request = schemaRequests.last();
        if (settle(request))
            emit schemaLoaded(request, m_schema);
    }
    void answerPage(const QVector<Record> &rows)
    {
        const Page page = pages.last();
        if (settle(page.request))
            emit pageLoaded(page.request, page.query, page.cursor, rows, QString());
    }

    QVector<quint64> schemaRequests;
    QVector<Page> pages;

private:
    EntitySchema m_schema;
};

class StubEmployees final : public EmployeesApi {
    Q_OBJECT
public:
    explicit StubEmployees(EntitySchema schema) : source(std::move(schema)) {}
    RecordSource *records() override { return &source; }

    RecordingSource source;
};

EntitySchema schemaWithDepartments()
{
    EntitySchema schema = employeeSchema();
    setEmployeeDepartments(schema, {{QStringLiteral("1"), QStringLiteral("Компания")},
                                    {QStringLiteral("7"), QStringLiteral("Отдел продаж")}});
    return schema;
}

Record employee(const EntitySchema &schema, const QString &id, const QString &name)
{
    Record record;
    record.id = id;
    record.set(*schema.field(employee_field::name), FieldValue::reference(FieldType::User, FieldReference{id, name}));
    return record;
}

// The shell side: a Navigator that records the person targets.
class PeopleHost final : public ui::SectionHost {
public:
    PeopleHost() : m_navigator([](const QString &) -> ui::Section * { return nullptr; }, {})
    {
        m_navigator.addHandler(QStringLiteral("people"), QStringLiteral("person"),
                               [this](const NavTarget &target, const ui::Navigator::Context &) {
                                   opened.append(target.entityId);
                                   return true;
                               });
    }
    bool portalOnline() const override { return true; }
    bool sessionValid() const override { return true; }
    const ui::Navigator *navigator() const override { return &m_navigator; }
    const QPixmap *avatarPhoto(const QUrl &url) const override
    {
        const auto found = photos.constFind(url);
        return found == photos.constEnd() ? nullptr : &found.value();
    }
    void requestAvatarPhoto(const QUrl &url) override { asked.append(url); }

    QStringList opened;
    QHash<QUrl, QPixmap> photos;
    QList<QUrl> asked;

private:
    ui::Navigator m_navigator;
};

} // namespace

class UiEmployeesTest final : public PilotFixture {
    Q_OBJECT

private slots:
    void sectionFollowsTheCalendarOnTheRail()
    {
        const auto &registry = workspaceSections();
        const int employees = registry.indexOf(QStringLiteral("employees"));
        QVERIFY(employees >= 0);
        QCOMPARE(employees, registry.indexOf(QStringLiteral("calendar")) + 1);
        const ui::SectionDescriptor &descriptor = registry.descriptors().at(employees);
        QCOMPARE(descriptor.title, QStringLiteral("Сотрудники"));
        QCOMPARE(int(descriptor.icon), int(ui::Glyph::Person));
    }

    void sectionOnlyWithTheDomain()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        QVERIFY(!backend->domains().get<EmployeesApi>());
        QCOMPARE(workspaceSections().availableFor(*backend).indexOf(QStringLiteral("employees")), -1);

        StubEmployees api(schemaWithDepartments());
        backend->domains().add(&api);
        QVERIFY(workspaceSections().availableFor(*backend).indexOf(QStringLiteral("employees")) >= 0);

        // The demo offers it with its demo people.
        DemoBackend demo;
        QVERIFY(demo.domains().get<EmployeesApi>());
        QVERIFY(workspaceSections().availableFor(demo).indexOf(QStringLiteral("employees")) >= 0);
    }

    void listShowsTheSchemaColumnsAndDepartments()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubEmployees api(schemaWithDepartments());
        backend->domains().add(&api);
        ui::EmployeesSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});

        // Nothing is read until the section is shown.
        QVERIFY(api.source.schemaRequests.isEmpty());
        section.activate();
        section.refresh(ui::SectionRefresh::Shown);
        QCOMPARE(api.source.schemaRequests.size(), 1);
        api.source.answerSchema();
        QCOMPARE(api.source.pages.size(), 1);

        ui::RecordListModel *model = section.list()->model();
        QCOMPARE(model->visibleColumns(),
                 (QStringList{employee_field::name, employee_field::position, employee_field::department,
                              employee_field::email, employee_field::phone, employee_field::online,
                              employee_field::lastActivity, employee_field::absent}));
        QComboBox *departments = section.filters()->departmentBox();
        QCOMPARE(departments->count(), 3); // «Все подразделения» and the two departments
        QCOMPARE(departments->itemText(2), QStringLiteral("Отдел продаж"));

        const EntitySchema schema = schemaWithDepartments();
        api.source.answerPage({employee(schema, QStringLiteral("11"), QStringLiteral("Анна Петрова"))});
        QCOMPARE(model->rowCount(), 1);
        QCOMPARE(model->rowAccessibleName(0), QStringLiteral("Анна Петрова"));
    }

    void sectionHasATitleAndOneToolbarRow()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubEmployees api(schemaWithDepartments());
        backend->domains().add(&api);
        ui::EmployeesSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        section.widget()->resize(1100, 600);
        section.widget()->show();
        section.refresh(ui::SectionRefresh::Shown);
        api.source.answerSchema();
        api.source.answerPage({});
        QApplication::processEvents();

        QLabel *title = nullptr;
        for (QLabel *label : section.widget()->findChildren<QLabel *>())
            if (label->text() == QStringLiteral("Сотрудники"))
                title = label;
        QVERIFY(title);
        QCOMPARE(title->property("textRole").toString(), QStringLiteral("page"));

        // Search, the section's filters, «Фильтр», «Сохранённые» and «Колонки» share one row.
        ui::RecordListView *list = section.list();
        const auto top = [list](QWidget *widget) { return widget->mapTo(list, QPoint()).y(); };
        const int row = top(list->searchField());
        QVERIFY(top(section.filters()->departmentBox()) - row < list->searchField()->height());
        QVERIFY(top(section.filters()->onlineBox()) - row < list->searchField()->height());
        QVERIFY(top(list->filterBar()->addButton()) - row < list->searchField()->height());
        QVERIFY(top(list->filterBar()->savedButton()) - row < list->searchField()->height());
        QVERIFY(top(list->columnsButton()) - row < list->searchField()->height());
        QVERIFY(section.filters()->mapTo(list, QPoint()).x() > list->searchField()->mapTo(list, QPoint()).x());
        QVERIFY(list->filterBar()->isHidden()); // no chips: no second row

        // Too narrow for one row: the section's filters step down under the search line, nothing is clipped.
        section.widget()->resize(640, 600);
        QApplication::processEvents();
        QVERIFY(top(section.filters()->departmentBox()) >= row + list->searchField()->height());
        QVERIFY(section.filters()->departmentBox()->width() >= section.filters()->departmentBox()->sizeHint().width());
        QVERIFY(section.filters()->onlineBox()->width() >= section.filters()->onlineBox()->sizeHint().width());
    }

    void searchAndFiltersBecomeTheQuery()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubEmployees api(schemaWithDepartments());
        backend->domains().add(&api);
        ui::EmployeesSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        section.refresh(ui::SectionRefresh::Shown);
        api.source.answerSchema();
        QCOMPARE(api.source.pages.size(), 1);
        QVERIFY(api.source.pages.last().query.filters.isEmpty());

        ui::EmployeeFilterBar *filters = section.filters();
        filters->departmentBox()->setCurrentIndex(filters->departmentBox()->findData(QStringLiteral("7")));
        QCOMPARE(api.source.pages.size(), 2);
        EmployeeFilter expected;
        expected.departmentId = QStringLiteral("7");
        QCOMPARE(EmployeeFilter::fromFilters(api.source.pages.last().query.filters), expected);

        filters->onlineBox()->setChecked(true);
        expected.onlineOnly = true;
        QCOMPARE(api.source.pages.size(), 3);
        QCOMPARE(api.source.pages.last().query.filters, expected.toFilters());

        filters->absentBox()->setChecked(true);
        expected.absentOnly = true;
        QCOMPARE(api.source.pages.size(), 4);
        QCOMPARE(EmployeeFilter::fromFilters(api.source.pages.last().query.filters), expected);

        // The search line goes into the same query, with the filters kept.
        section.list()->model()->setSearch(QStringLiteral("Петрова"));
        QCOMPARE(api.source.pages.size(), 5);
        QCOMPARE(api.source.pages.last().query.search, QStringLiteral("Петрова"));
        QCOMPARE(EmployeeFilter::fromFilters(api.source.pages.last().query.filters), expected);

        // Another account: the filters are cleared and nothing is read until the section is shown.
        section.resetAccount(true);
        QVERIFY(section.filters()->filter().isEmpty());
        const int asked = api.source.schemaRequests.size();
        section.refresh(ui::SectionRefresh::Shown);
        QCOMPARE(api.source.schemaRequests.size(), asked + 1);
    }

    void activatingAnEmployeeOpensThePerson()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubEmployees api(schemaWithDepartments());
        backend->domains().add(&api);
        PeopleHost host;
        ui::EmployeesSection section(ui::SectionContext{backend.get(), false, nullptr, &host});
        section.refresh(ui::SectionRefresh::Shown);
        api.source.answerSchema();
        const EntitySchema schema = schemaWithDepartments();
        api.source.answerPage({employee(schema, QStringLiteral("11"), QStringLiteral("Анна Петрова"))});

        QSignalSpy asked(&section, &ui::EmployeesSection::employeeOpenRequested);
        emit section.list()->recordActivated(QStringLiteral("11"));
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked.first().first().toString(), QStringLiteral("11"));
        QCOMPARE(host.opened, QStringList{QStringLiteral("11")});
    }

    void photosComeFromTheShellCache()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubEmployees api(schemaWithDepartments());
        backend->domains().add(&api);
        PeopleHost host;
        ui::EmployeesSection section(ui::SectionContext{backend.get(), false, nullptr, &host});
        section.refresh(ui::SectionRefresh::Shown);
        api.source.answerSchema();
        const EntitySchema schema = schemaWithDepartments();
        const QUrl anna(QStringLiteral("https://portal.example/upload/anna.jpg"));
        const QUrl ivan(QStringLiteral("https://portal.example/upload/ivan.jpg"));
        const auto withPhoto = [&schema](const QString &id, const QString &name, const QUrl &photo) {
            Record record;
            record.id = id;
            record.set(*schema.field(employee_field::name),
                       FieldValue::reference(FieldType::User, FieldReference{id, name, photo}));
            return record;
        };
        host.photos.insert(ivan, QPixmap(8, 8)); // already in the shell's cache
        api.source.answerPage({withPhoto(QStringLiteral("11"), QStringLiteral("Анна"), anna),
                               withPhoto(QStringLiteral("12"), QStringLiteral("Иван"), ivan),
                               employee(schema, QStringLiteral("13"), QStringLiteral("Без фото"))});
        // Only the missing photo is asked for, from the one shared cache.
        QCOMPARE(host.asked, QList<QUrl>{anna});

        host.photos.insert(anna, QPixmap(8, 8));
        host.asked.clear();
        section.avatarsLoaded();
        QVERIFY(host.asked.isEmpty()); // everything on screen is there now
    }

    void workdayCaptionAndBadgeUnderTheName()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->worktime->colleagues = {{QStringLiteral("11"), ColleagueWorkday::Running},
                                         {QStringLiteral("12"), ColleagueWorkday::Paused},
                                         {QStringLiteral("13"), ColleagueWorkday::NotStarted}};
        StubEmployees api(schemaWithDepartments());
        backend->domains().add(&api);
        ui::EmployeesSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        section.refresh(ui::SectionRefresh::Shown);
        api.source.answerSchema();
        const EntitySchema schema = schemaWithDepartments();
        api.source.answerPage({employee(schema, QStringLiteral("11"), QStringLiteral("Анна")),
                               employee(schema, QStringLiteral("12"), QStringLiteral("Иван")),
                               employee(schema, QStringLiteral("13"), QStringLiteral("Олег")),
                               employee(schema, QStringLiteral("14"), QStringLiteral("Без прав"))});
        // One request for the people of the loaded page.
        QCOMPARE(backend->worktime->colleagueRequests,
                 (QList<QStringList>{{QStringLiteral("11"), QStringLiteral("12"), QStringLiteral("13"),
                                      QStringLiteral("14")}}));

        ui::RecordListModel *model = section.list()->model();
        const int name = model->columnOf(employee_field::name);
        const auto cell = [model, name](int row) {
            return model->data(model->index(row, name), ui::FieldCellRole).value<ui::FieldCell>();
        };
        QCOMPARE(cell(0).text, QStringLiteral("Анна"));
        QCOMPARE(cell(0).caption, QStringLiteral("Рабочий день начат"));
        QVERIFY(cell(0).badge.has_value());
        QCOMPARE(cell(1).caption, QStringLiteral("На перерыве"));
        QVERIFY(cell(1).badge.has_value());
        QVERIFY(*cell(0).badge != *cell(1).badge);
        QCOMPARE(cell(2).caption, QStringLiteral("Рабочий день не начат"));
        QVERIFY(!cell(2).badge.has_value()); // a day not started is said, not marked on the photo
        QCOMPARE(cell(3).caption, QString()); // unknown: nothing
        {
            // The name column grew for the captions that came after the page: none is cut.
            QTableView *table = section.list()->table();
            const int text = table->horizontalHeader()->sectionSize(name) - 2 * theme::space::S - 22 - theme::space::S;
            const QFontMetrics metrics(ui::FieldCellPainter::captionFont(table->font()));
            for (int row = 0; row < 3; ++row)
                QCOMPARE(metrics.elidedText(cell(row).caption, Qt::ElideRight, text), cell(row).caption);
        }
        QVERIFY(!cell(3).badge.has_value());
        QVERIFY(cell(0).accessibleName.contains(QStringLiteral("Рабочий день начат")));
        // Other columns stay as they were.
        const int position = model->columnOf(employee_field::position);
        QCOMPARE(model->data(model->index(0, position), ui::FieldCellRole).value<ui::FieldCell>().caption, QString());

        // Rows take two lines for the caption, in the table's font, again after a font change.
        QTableView *table = section.list()->table();
        QCOMPARE(table->verticalHeader()->defaultSectionSize(), ui::FieldCellPainter::rowHeight(table->font(), true));
        QFont bigger = table->font();
        bigger.setPixelSize(30);
        table->setFont(bigger);
        QCOMPARE(table->verticalHeader()->defaultSectionSize(), ui::FieldCellPainter::rowHeight(bigger, true));
        QVERIFY(ui::FieldCellPainter::rowHeight(bigger, true) > ui::FieldCellPainter::rowHeight(QFont(), true));

        // The portal refused (no rights, worktime off): nothing is shown any more.
        emit backend->worktime->colleagueWorkdaysUnavailable();
        QCOMPARE(cell(0).caption, QString());
        QVERIFY(!cell(0).badge.has_value());
        // No caption in any row: one-line rows again, the style's height as in any other list.
        QVERIFY(table->verticalHeader()->defaultSectionSize() < ui::FieldCellPainter::rowHeight(bigger, true));
        QVERIFY(table->verticalHeader()->defaultSectionSize() < QFontMetrics(bigger).height() * 2);
    }

    void listFailuresStayInTheList()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubEmployees api(schemaWithDepartments());
        backend->domains().add(&api);
        ui::EmployeesSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        ui::SectionFailure own;
        own.operation = QStringLiteral("employees-page:3");
        QVERIFY(section.handleFailure(own));
        ui::SectionFailure other;
        other.operation = QStringLiteral("calendar-events:2026-11/2026-12");
        QVERIFY(!section.handleFailure(other));
    }

    void demoSectionInTheWorkspace()
    {
        DemoBackend demo;
        MainWindow window(&demo, workspaceSections());
        window.show();
        auto *rail = window.findChild<QListWidget *>(QStringLiteral("sections"));
        QVERIFY(rail);
        int row = -1;
        for (int index = 0; index < rail->count(); ++index)
            if (rail->item(index)->text() == QStringLiteral("Сотрудники"))
                row = index;
        QVERIFY(row >= 0);
        rail->setCurrentRow(row);
        auto *view = window.findChild<ui::RecordListView *>();
        QVERIFY(view);
        QTRY_COMPARE(view->model()->rowCount(), 3); // the demo people
    }
};

QTEST_MAIN(UiEmployeesTest)
#include "tst_ui_employees.moc"
