#include "core/universal/demo_records.h"
#include "core/universal/memory_record_source.h"
#include "ui/universal/field_cell.h"
#include "ui/universal/field_cell_painter.h"
#include "ui/universal/field_cell_renderer.h"
#include "ui/theme.h"
#include "ui/universal/record_filter_bar.h"
#include "ui/universal/record_list_model.h"
#include "core/tunables.h"
#include "ui/universal/record_list_view.h"

#include "key_text.h"
#include <QAccessible>
#include <QApplication>
#include <QDir>
#include <QAbstractListModel>
#include <QHeaderView>
#include <QImage>
#include <QPainter>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTableView>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

#include <utility>

using namespace bx;
using namespace bx::ui;

namespace {

using State = RecordListModel::State;

const QString nbsp = QString(QChar(u'\u00A0'));

// A source the test answers by hand: every request is recorded, answers go out when the test says,
// through the base class's request bookkeeping (answer*) or straight past it (raw*), to prove the
// model drops stale answers itself.
class ScriptedSource final : public RecordSource {
public:
    struct Page {
        quint64 request;
        RecordQuery query;
        QString cursor;
    };

    explicit ScriptedSource(EntitySchema schema) : m_schema(std::move(schema)) {}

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
    void cancel(quint64 request) override
    {
        cancelled.append(request);
        RecordSource::cancel(request);
    }

    void answerSchema()
    {
        const quint64 request = schemaRequests.last();
        if (settle(request))
            emit schemaLoaded(request, m_schema);
    }
    void answerPage(int index, const QVector<Record> &rows, const QString &next = QString())
    {
        const Page page = pages.at(index);
        if (settle(page.request))
            emit pageLoaded(page.request, page.query, page.cursor, rows, next);
    }
    void rawPage(int index, const QVector<Record> &rows, const QString &next = QString())
    {
        const Page page = pages.at(index);
        emit pageLoaded(page.request, page.query, page.cursor, rows, next);
    }
    void failPage(int index, RecordSourceErrorKind kind, const QString &detail = QString())
    {
        const Page page = pages.at(index);
        if (settle(page.request))
            emit failed({page.request, QString(), kind, detail});
    }

    QVector<quint64> schemaRequests;
    QVector<Page> pages;
    QVector<quint64> cancelled;

private:
    EntitySchema m_schema;
};

Record titled(const EntitySchema &schema, const QString &id, const QString &title)
{
    Record record;
    record.id = id;
    record.set(*schema.field(QStringLiteral("title")), FieldValue::text(title, FieldType::String));
    return record;
}

QStringList ids(const RecordListModel &model)
{
    QStringList out;
    for (int row = 0; row < model.rowCount(); ++row)
        out << model.recordAt(row).id;
    return out;
}

FieldCellCulture moscowCulture()
{
    FieldCellCulture culture;
    culture.zone = QTimeZone(3 * 3600);
    return culture;
}

const Record &demoRecord(const QVector<Record> &records, const QString &id)
{
    for (const Record &record : records)
        if (record.id == id)
            return record;
    return records.first();
}

} // namespace

class UiRecordListTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(m_settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
    }

    void columnsComeFromSchema()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordListModel model(&source);
        model.load();
        QTRY_COMPARE(model.state(), State::Ready);

        QStringList shown;
        for (const FieldDescriptor &field : schema.fields)
            if (!field.hidden)
                shown << field.code;
        QCOMPARE(model.visibleColumns(), shown);
        QCOMPARE(model.columnCount(), int(shown.size()));
        QVERIFY(!model.visibleColumns().contains(QStringLiteral("description")));
        for (int column = 0; column < model.columnCount(); ++column)
            QCOMPARE(model.headerData(column, Qt::Horizontal).toString(),
                     schema.field(shown.at(column))->displayTitle());
        QCOMPARE(model.rowCount(), 5);

        model.setVisibleColumns({QStringLiteral("amount"), QStringLiteral("title"), QStringLiteral("bogus"),
                                 QStringLiteral("title")});
        QCOMPARE(model.visibleColumns(), (QStringList{QStringLiteral("amount"), QStringLiteral("title")}));
        QCOMPARE(model.headerData(0, Qt::Horizontal).toString(), QStringLiteral("Сумма"));
        model.setVisibleColumns({});
        QCOMPARE(model.visibleColumns(), shown);
    }

    void rendersEveryType_data()
    {
        QTest::addColumn<QString>("record");
        QTest::addColumn<QString>("field");
        QTest::addColumn<QString>("text");

        const QLocale names = FieldCellCulture().names;
        QTest::newRow("String") << "1" << "title" << QStringLiteral("Поставка велосипедов");
        QTest::newRow("Text") << "1" << "description" << QStringLiteral("Первая партия до конца года");
        QTest::newRow("Integer") << "1" << "count" << names.toString(qint64(12500));
        QTest::newRow("Double") << "1" << "rating" << names.toString(4.5, 'f', 1);
        QTest::newRow("Boolean yes") << "1" << "paid" << QStringLiteral("Да");
        QTest::newRow("Boolean no") << "2" << "paid" << QStringLiteral("Нет");
        QTest::newRow("Date") << "1" << "due" << QStringLiteral("31.12.2026");
        QTest::newRow("DateTime in user zone") << "2" << "createdAt" << QStringLiteral("20.11.2026  23:30");
        QTest::newRow("Money") << "1" << "amount"
                               << QStringLiteral("1") + nbsp + QStringLiteral("250") + nbsp + QStringLiteral("000")
                                      + names.decimalPoint() + QStringLiteral("50") + nbsp + QStringLiteral("RUB");
        QTest::newRow("Money negative") << "3" << "amount"
                                        << names.negativeSign() + QStringLiteral("300") + names.decimalPoint()
                                               + QStringLiteral("75") + nbsp + QStringLiteral("EUR");
        QTest::newRow("Url") << "1" << "site" << QStringLiteral("https://example.com");
        QTest::newRow("Address") << "1" << "address" << QStringLiteral("Москва, ул. Тверская, 1");
        QTest::newRow("File") << "1" << "contract" << QStringLiteral("Договор поставки.pdf");
        QTest::newRow("Enumeration") << "1" << "priority" << QStringLiteral("Высокий");
        QTest::newRow("User") << "1" << "owner" << QStringLiteral("Анна Смирнова");
        QTest::newRow("User multiple") << "1" << "observers" << QStringLiteral("Борис Орлов, ещё 1");
        QTest::newRow("Department") << "1" << "department" << QStringLiteral("Отдел продаж");
        QTest::newRow("EntityLink") << "1" << "company" << QStringLiteral("ООО «Вело»");
        QTest::newRow("Status") << "1" << "stage" << QStringLiteral("Новая");
        QTest::newRow("Category from option") << "2" << "category" << QStringLiteral("Партнёры");
        QTest::newRow("IblockElement") << "1" << "product" << QStringLiteral("Велосипед городской");
        QTest::newRow("IblockSection") << "1" << "catalogSection" << QStringLiteral("Велосипеды");
        QTest::newRow("HlblockElement") << "1" << "dictionary" << QStringLiteral("Красный");
        QTest::newRow("Html") << "1" << "note" << QStringLiteral("Звонить после 12");
        QTest::newRow("Multifield") << "1" << "phone" << QStringLiteral("+7 495 000-00-01, ещё 1");
        QTest::newRow("Client") << "1" << "client" << QStringLiteral("Иван Петров, ещё 1");
        QTest::newRow("Client single") << "2" << "client" << QStringLiteral("Мария Лебедева");
        QTest::newRow("ResourceBooking") << "1" << "booking" << QStringLiteral("01.12.2026  10:00–11:30, Консультация");
        QTest::newRow("Composite") << "1" << "size" << QStringLiteral("120, 80, см");
        QTest::newRow("Opaque") << "1" << "legacy" << QStringLiteral("{\"x\":1}");
        QTest::newRow("Opaque empty") << "2" << "legacy" << QStringLiteral("—");
        QTest::newRow("empty") << "4" << "amount" << QString();
    }

    void rendersEveryType()
    {
        QFETCH(QString, record);
        QFETCH(QString, field);
        QFETCH(QString, text);
        const EntitySchema schema = demoRecordSchema();
        const QVector<Record> records = demoRecords(schema);
        const FieldDescriptor *descriptor = schema.field(field);
        QVERIFY(descriptor);
        const FieldValue value = demoRecord(records, record).value(field);
        const FieldCell cell = FieldCellRenderer::render(*descriptor, value, moscowCulture());
        QCOMPARE(cell.text, text);
        const QString spoken = value.isEmpty() ? QStringLiteral("пусто") : text;
        QCOMPARE(cell.accessibleName, descriptor->displayTitle() + QStringLiteral(": ") + spoken);
    }

    void everyTypeHasARenderer()
    {
        // Every FieldType gives a cell; the demo schema has one field of each.
        const EntitySchema schema = demoRecordSchema();
        QSet<int> types;
        for (const FieldDescriptor &field : schema.fields)
            types.insert(int(field.type));
        for (int type = 0; type <= int(FieldType::Opaque); ++type)
            QVERIFY2(types.contains(type), qPrintable(QStringLiteral("type %1 missing in the demo").arg(type)));
    }

    void cellMarks()
    {
        const EntitySchema schema = demoRecordSchema();
        const QVector<Record> records = demoRecords(schema);
        const Record &deal = demoRecord(records, QStringLiteral("1"));
        const FieldCellCulture culture = moscowCulture();

        const FieldCell stage = FieldCellRenderer::render(*schema.field(QStringLiteral("stage")),
                                                          deal.value(QStringLiteral("stage")), culture);
        QCOMPARE(stage.color, QColor(QStringLiteral("#39A8EF")));
        const FieldCell priority = FieldCellRenderer::render(*schema.field(QStringLiteral("priority")),
                                                             deal.value(QStringLiteral("priority")), culture);
        QCOMPARE(priority.color, QColor(QStringLiteral("#ff5752")));
        const FieldCell category = FieldCellRenderer::render(*schema.field(QStringLiteral("category")),
                                                             deal.value(QStringLiteral("category")), culture);
        QVERIFY(!category.color.isValid());

        const FieldCell owner = FieldCellRenderer::render(*schema.field(QStringLiteral("owner")),
                                                          deal.value(QStringLiteral("owner")), culture);
        QVERIFY(owner.avatar);
        QCOMPARE(owner.avatarName, QStringLiteral("Анна Смирнова"));
        const FieldCell observers = FieldCellRenderer::render(*schema.field(QStringLiteral("observers")),
                                                              deal.value(QStringLiteral("observers")), culture);
        QVERIFY(observers.avatar);
        QCOMPARE(observers.avatarName, QStringLiteral("Борис Орлов"));

        const FieldCell amount = FieldCellRenderer::render(*schema.field(QStringLiteral("amount")),
                                                           deal.value(QStringLiteral("amount")), culture);
        QVERIFY(amount.numeric);
        QVERIFY(!owner.numeric);
    }

    void dateTimeFollowsUserZone()
    {
        const EntitySchema schema = demoRecordSchema();
        const QVector<Record> records = demoRecords(schema);
        const FieldDescriptor &created = *schema.field(QStringLiteral("createdAt"));
        const FieldValue value = demoRecord(records, QStringLiteral("2")).value(QStringLiteral("createdAt"));
        FieldCellCulture utc;
        utc.zone = QTimeZone(0);
        QCOMPARE(FieldCellRenderer::text(created, value, utc), QStringLiteral("20.11.2026  20:30"));
        FieldCellCulture vladivostok;
        vladivostok.zone = QTimeZone(10 * 3600);
        QCOMPARE(FieldCellRenderer::text(created, value, vladivostok), QStringLiteral("21.11.2026  06:30"));
    }

    void cellsWriteDatesInThePortalCulture()
    {
        const EntitySchema schema = demoRecordSchema();
        const QVector<Record> records = demoRecords(schema);
        const FieldDescriptor &created = *schema.field(QStringLiteral("createdAt"));
        const FieldValue moment = demoRecord(records, QStringLiteral("2")).value(QStringLiteral("createdAt"));
        PortalCulture portal;
        portal.dateFormat = QStringLiteral("MM/dd/yyyy");
        portal.zone = QTimeZone(0);
        const FieldCellCulture culture = FieldCellCulture::from(portal);
        QCOMPARE(FieldCellRenderer::text(created, moment, culture), QStringLiteral("11/20/2026  20:30"));
        FieldDescriptor dateField = created;
        dateField.type = FieldType::Date;
        QCOMPARE(FieldCellRenderer::text(dateField, FieldValue::date(QDate(2026, 11, 29)), culture),
                 QStringLiteral("11/29/2026"));
        // Nothing known of the portal: the format the cells always had.
        QCOMPARE(FieldCellRenderer::text(dateField, FieldValue::date(QDate(2026, 11, 29)), FieldCellCulture{}),
                 QStringLiteral("29.11.2026"));
        QCOMPARE(FieldCellCulture::from(PortalCulture()).dateFormat, FieldCellCulture().dateFormat);
    }

    void modelCellsCarryTextAndAccessibleNames()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordListModel model(&source);
        model.setCulture(moscowCulture());
        model.load();
        QTRY_COMPARE(model.state(), State::Ready);

        const int row = model.rowOfRecord(QStringLiteral("1"));
        const int amount = model.columnOf(QStringLiteral("amount"));
        QVERIFY(row >= 0 && amount >= 0);
        const QModelIndex cell = model.index(row, amount);
        const FieldCell expected = FieldCellRenderer::render(*schema.field(QStringLiteral("amount")),
                                                             model.recordAt(row).value(QStringLiteral("amount")),
                                                             moscowCulture());
        QCOMPARE(cell.data(Qt::DisplayRole).toString(), expected.text);
        QCOMPARE(cell.data(Qt::AccessibleTextRole).toString(), expected.accessibleName);
        QCOMPARE(cell.data(FieldCellRole).value<FieldCell>().text, expected.text);
        QCOMPARE(cell.data(RecordListModel::RecordIdRole).toString(), QStringLiteral("1"));
        QCOMPARE(cell.data(RecordListModel::FieldCodeRole).toString(), QStringLiteral("amount"));
        QVERIFY(cell.data(Qt::TextAlignmentRole).toInt() & Qt::AlignRight);

        QCOMPARE(model.rowAccessibleName(row), QStringLiteral("Поставка велосипедов"));
        QCOMPARE(model.headerData(row, Qt::Vertical, Qt::AccessibleTextRole).toString(),
                 QStringLiteral("Поставка велосипедов"));
        const int title = model.columnOf(QStringLiteral("title"));
        QVERIFY(model.headerData(title, Qt::Horizontal, Qt::AccessibleTextRole).toString().contains(
            QStringLiteral("можно сортировать")));
    }

    void tableCellsAreAccessible()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordListView view(&source);
        view.resize(900, 400);
        view.show();
        view.load();
        QTRY_COMPARE(view.model()->state(), State::Ready);

        QAccessibleInterface *table = QAccessible::queryAccessibleInterface(view.table());
        QVERIFY(table && table->tableInterface());
        QCOMPARE(table->text(QAccessible::Name), QStringLiteral("Записи"));
        QAccessibleInterface *first = table->tableInterface()->cellAt(0, view.model()->columnOf(QStringLiteral("title")));
        QVERIFY(first);
        QCOMPARE(first->text(QAccessible::Name),
                 QStringLiteral("Название: ") + view.model()->rowAccessibleName(0));
        QCOMPARE(view.searchField()->accessibleName(), QStringLiteral("Поиск по списку"));
        QCOMPARE(view.columnsButton()->accessibleName(), QStringLiteral("Колонки списка"));
    }

    void loadsMoreByCursorWithoutDuplicates()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListModel model(&source);
        model.load();
        source.answerSchema();
        QCOMPARE(source.pages.size(), 1);
        QVERIFY(source.pages.at(0).cursor.isEmpty());
        source.answerPage(0, {titled(schema, QStringLiteral("1"), QStringLiteral("Один")),
                              titled(schema, QStringLiteral("2"), QStringLiteral("Два"))},
                          QStringLiteral("c1"));
        QCOMPARE(model.state(), State::Ready);
        QCOMPARE(ids(model), (QStringList{QStringLiteral("1"), QStringLiteral("2")}));
        QVERIFY(model.canFetchMore(QModelIndex()));

        model.fetchMore(QModelIndex());
        QCOMPARE(source.pages.size(), 2);
        QCOMPARE(source.pages.at(1).cursor, QStringLiteral("c1"));
        QVERIFY(model.loadingMore());
        QVERIFY(!model.canFetchMore(QModelIndex()));
        model.fetchMore(QModelIndex()); // a second scroll to the end while the page is on its way
        QCOMPARE(source.pages.size(), 2);

        // Record 2 moved to the next page on the portal: it is updated, not added twice.
        source.answerPage(1, {titled(schema, QStringLiteral("2"), QStringLiteral("Два (изм.)")),
                              titled(schema, QStringLiteral("3"), QStringLiteral("Три")),
                              titled(schema, QStringLiteral("3"), QStringLiteral("Три"))},
                          QStringLiteral("c2"));
        QCOMPARE(ids(model), (QStringList{QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3")}));
        QCOMPARE(model.recordAt(1).value(QStringLiteral("title")).toText(), QStringLiteral("Два (изм.)"));

        model.fetchMore(QModelIndex());
        QCOMPARE(source.pages.at(2).cursor, QStringLiteral("c2"));
        source.answerPage(2, {titled(schema, QStringLiteral("4"), QStringLiteral("Четыре"))});
        QCOMPARE(model.rowCount(), 4);
        QVERIFY(!model.hasMore());
        QVERIFY(!model.canFetchMore(QModelIndex()));
    }

    void memorySourcePagesFillTheList()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 2);
        source.seed(demoRecords(schema));
        RecordListModel model(&source);
        model.load();
        QTRY_COMPARE(model.rowCount(), 2);
        QTRY_COMPARE(model.state(), State::Ready);
        while (model.canFetchMore(QModelIndex())) {
            model.fetchMore(QModelIndex());
            QTRY_VERIFY(!model.loadingMore());
        }
        QCOMPARE(ids(model), (QStringList{QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3"),
                                          QStringLiteral("4"), QStringLiteral("5")}));
    }

    void dropsStaleAnswers()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListModel model(&source);
        model.load();
        source.answerSchema();
        model.setSearch(QStringLiteral("вело"));
        QCOMPARE(source.pages.size(), 2);
        QVERIFY(source.cancelled.contains(source.pages.at(0).request));

        // The answer to the first query arrives anyway (a source that ignores cancel): dropped.
        source.rawPage(0, {titled(schema, QStringLiteral("1"), QStringLiteral("Один")),
                           titled(schema, QStringLiteral("2"), QStringLiteral("Два"))});
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(model.state(), State::Loading);
        source.answerPage(1, {titled(schema, QStringLiteral("7"), QStringLiteral("Велосипед"))});
        QCOMPARE(ids(model), QStringList{QStringLiteral("7")});

        // A next-page answer to an older query is dropped too.
        source.rawPage(0, {titled(schema, QStringLiteral("9"), QStringLiteral("Девять"))});
        QCOMPARE(ids(model), QStringList{QStringLiteral("7")});
        QCOMPARE(model.state(), State::Ready);
    }

    void resetForgetsTheAccount()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListModel model(&source);
        model.load();
        source.answerSchema();
        source.answerPage(0, {titled(schema, QStringLiteral("1"), QStringLiteral("Один"))}, QStringLiteral("c1"));
        model.fetchMore(QModelIndex());
        QCOMPARE(source.pages.size(), 2);

        model.reset();
        QCOMPARE(model.state(), State::Idle);
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(model.columnCount(), 0);
        QVERIFY(!model.hasSchema());
        source.rawPage(1, {titled(schema, QStringLiteral("2"), QStringLiteral("Два"))});
        QCOMPARE(model.rowCount(), 0);
        source.answerPage(1, {titled(schema, QStringLiteral("2"), QStringLiteral("Два"))});
        QCOMPARE(model.rowCount(), 0);

        model.load();
        QCOMPARE(source.schemaRequests.size(), 2);
        source.answerSchema();
        QCOMPARE(source.pages.size(), 3);
        source.answerPage(2, {titled(schema, QStringLiteral("5"), QStringLiteral("Пять"))});
        QCOMPARE(ids(model), QStringList{QStringLiteral("5")});
    }

    void sortAndSearchBecomeTheQuery()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListModel model(&source);
        model.load();
        source.answerSchema();
        source.answerPage(0, {titled(schema, QStringLiteral("1"), QStringLiteral("Один"))}, QStringLiteral("c1"));

        model.sort(model.columnOf(QStringLiteral("amount")), Qt::DescendingOrder);
        QCOMPARE(source.pages.size(), 2);
        QCOMPARE(source.pages.last().query.sortField, QStringLiteral("amount"));
        QVERIFY(source.pages.last().query.descending);
        QVERIFY(source.pages.last().cursor.isEmpty());

        model.sort(model.columnOf(QStringLiteral("paid")), Qt::AscendingOrder); // not sortable
        QCOMPARE(source.pages.size(), 2);

        model.setSearch(QStringLiteral("  вело "));
        QCOMPARE(source.pages.size(), 3);
        QCOMPARE(source.pages.last().query.search, QStringLiteral("вело"));
        QCOMPARE(source.pages.last().query.sortField, QStringLiteral("amount"));
        model.setSearch(QStringLiteral("вело"));
        QCOMPARE(source.pages.size(), 3);

        // The next page keeps the query it continues.
        source.answerPage(2, {titled(schema, QStringLiteral("1"), QStringLiteral("Один"))}, QStringLiteral("c9"));
        model.fetchMore(QModelIndex());
        QCOMPARE(source.pages.last().cursor, QStringLiteral("c9"));
        QCOMPARE(source.pages.last().query, model.query());
    }

    void filtersBecomeTheQuery()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListView view(&source);
        RecordListModel &model = *view.model();
        model.load();
        source.answerSchema();
        source.answerPage(0, {titled(schema, QStringLiteral("1"), QStringLiteral("Один"))});

        const QVector<FieldFilter> filters{
            {QStringLiteral("owner"), FieldValue::reference(FieldType::User, QStringLiteral("10"))}};
        model.setFilters(filters);
        QCOMPARE(source.pages.size(), 2);
        QCOMPARE(source.pages.last().query.filters, filters);
        QVERIFY(source.pages.last().cursor.isEmpty());
        model.setFilters(filters); // the same filters ask nothing
        QCOMPARE(source.pages.size(), 2);

        // Nothing under the filters is «nothing found», not an empty list.
        source.answerPage(1, {});
        QCOMPARE(model.state(), State::Empty);
        QCOMPARE(view.stateLabel()->text(), QStringLiteral("Ничего не найдено"));

        model.setFilters({});
        QCOMPARE(source.pages.size(), 3);
        QVERIFY(source.pages.last().query.filters.isEmpty());

        // An account switch forgets the filters with the rest of the query.
        model.setFilters(filters);
        model.reset();
        QVERIFY(model.query().filters.isEmpty());
    }

    void changedCellsKeepTheColumnWidths()
    {
        // Only a section that asks (RecordListView::refitColumns) refits after the rows came: a change
        // of cells in any other list leaves the widths as they are.
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListView view(&source);
        RecordListModel &model = *view.model();
        bool longCaption = false;
        view.setCellDecorator([&longCaption](const Record &, const FieldDescriptor &, FieldCell &cell) {
            if (longCaption)
                cell.caption = QStringLiteral("Очень длинная подпись под каждой ячейкой списка записей");
        });
        model.load();
        source.answerSchema();
        source.answerPage(0, {titled(schema, QStringLiteral("1"), QStringLiteral("Один"))});
        QHeaderView *header = view.table()->horizontalHeader();
        QVector<int> widths;
        for (int column = 0; column < header->count(); ++column)
            widths.append(header->sectionSize(column));
        QVERIFY(!widths.isEmpty());
        longCaption = true;
        model.refreshCells();
        for (int column = 0; column < header->count(); ++column)
            QCOMPARE(header->sectionSize(column), widths.at(column));
        view.refitColumns(); // the section's explicit ask
        QVERIFY(header->sectionSize(header->count() - 1) > widths.last());
    }

    void sectionAndUserFiltersCombine()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListView view(&source);
        RecordListModel &model = *view.model();
        model.load();
        source.answerSchema();
        source.answerPage(0, {titled(schema, QStringLiteral("1"), QStringLiteral("Один"))});

        const FieldFilter section{QStringLiteral("owner"), FieldValue::reference(FieldType::User, QStringLiteral("10"))};
        const FieldFilter user{QStringLiteral("owner"), FieldValue::reference(FieldType::User, QStringLiteral("11"))};
        QVERIFY(model.setFilters({section}));
        QVERIFY(model.setFilters({user}, RecordListModel::FilterLayer::User));
        QCOMPARE(source.pages.last().query.filters, (QVector<FieldFilter>{section, user}));
        QVERIFY(model.setFilters({}));
        QCOMPARE(source.pages.last().query.filters, (QVector<FieldFilter>{user}));
        model.reset();
        QVERIFY(model.query().filters.isEmpty());
    }

    void emptyFilteredPageOffersOneMorePageAClick()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListView view(&source);
        RecordListModel &model = *view.model();
        model.load();
        source.answerSchema();

        // A source that filters pages itself: nothing on this page, but the list goes on.
        source.answerPage(0, {}, QStringLiteral("c50"));
        QCOMPARE(model.state(), State::Ready);
        QVERIFY(model.hasMore());
        QVERIFY(model.stalled());
        QVERIFY(!view.moreButton()->isHidden());
        QCOMPARE(view.stateLabel()->text(), QStringLiteral("Пока ничего не найдено"));
        QCOMPARE(source.pages.size(), 1); // nothing is read on by itself

        view.moreButton()->click();
        QCOMPARE(source.pages.size(), 2);
        QCOMPARE(source.pages.last().cursor, QStringLiteral("c50"));
        QVERIFY(view.moreButton()->isHidden()); // while the page is on its way
        view.moreButton()->click();
        QCOMPARE(source.pages.size(), 2);

        source.answerPage(1, {}, QStringLiteral("c100")); // again nothing new
        QVERIFY(model.stalled());
        QVERIFY(!view.moreButton()->isHidden());
        view.moreButton()->click();
        QCOMPARE(source.pages.size(), 3);
        QCOMPARE(source.pages.last().cursor, QStringLiteral("c100"));

        source.answerPage(2, {titled(schema, QStringLiteral("5"), QStringLiteral("Пять"))}, QStringLiteral("c150"));
        QCOMPARE(ids(model), QStringList{QStringLiteral("5")});
        QVERIFY(!model.stalled()); // rows came: scrolling asks for the next page as usual
        QVERIFY(view.moreButton()->isHidden());

        // The last page: an empty list is the end, not «nothing yet».
        model.setSearch(QStringLiteral("нет такого"));
        source.answerPage(3, {});
        QCOMPARE(model.state(), State::Empty);
        QVERIFY(!model.stalled());
        QVERIFY(view.moreButton()->isHidden());
    }

    void viewHeaderAndSearchLineAskTheSource()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListView view(&source);
        view.resize(900, 400);
        view.show();
        view.load();
        source.answerSchema();
        source.answerPage(0, {titled(schema, QStringLiteral("1"), QStringLiteral("Один"))});

        const int title = view.model()->columnOf(QStringLiteral("title"));
        view.table()->horizontalHeader()->setSortIndicator(title, Qt::AscendingOrder);
        QCOMPARE(source.pages.size(), 2);
        QCOMPARE(source.pages.last().query.sortField, QStringLiteral("title"));
        QVERIFY(!source.pages.last().query.descending);

        const int paid = view.model()->columnOf(QStringLiteral("paid"));
        view.table()->horizontalHeader()->setSortIndicator(paid, Qt::AscendingOrder);
        QCOMPARE(source.pages.size(), 2);
        QCOMPARE(view.table()->horizontalHeader()->sortIndicatorSection(), title);

        view.searchField()->setFocus();
        typeText(view.searchField(), QStringLiteral("вело"));
        QCOMPARE(source.pages.size(), 2); // typing alone does not ask
        QTest::keyClick(view.searchField(), Qt::Key_Return);
        QCOMPARE(source.pages.size(), 3);
        QCOMPARE(source.pages.last().query.search, QStringLiteral("вело"));
        QTest::keyClick(view.searchField(), Qt::Key_Escape);
        QVERIFY(view.searchField()->text().isEmpty());
        QCOMPARE(source.pages.size(), 4);
        QVERIFY(source.pages.last().query.search.isEmpty());
    }

    void typingSearchesAfterThePauseAndEnterAtOnce()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListView view(&source);
        view.resize(900, 400);
        view.show();
        view.load();
        source.answerSchema();
        source.answerPage(0, {titled(schema, QStringLiteral("1"), QStringLiteral("Один"))});
        const int before = source.pages.size();

        view.searchField()->setFocus();
        typeText(view.searchField(), QStringLiteral("вело"));
        QCOMPARE(source.pages.size(), before); // not yet: the pause has not passed
        QTRY_COMPARE_WITH_TIMEOUT(source.pages.size(), before + 1, 2000);
        QCOMPARE(source.pages.last().query.search, QStringLiteral("вело"));

        typeText(view.searchField(), QStringLiteral("с"));
        QTest::keyClick(view.searchField(), Qt::Key_Return);
        QCOMPARE(source.pages.size(), before + 2); // Enter does not wait
        QCOMPARE(source.pages.last().query.search, QStringLiteral("велос"));
        QTest::qWait(bx::tunables::kSearchDebounceMs + 200);
        QCOMPARE(source.pages.size(), before + 2); // the stopped timer asks nothing more
    }

    void showsLoadingEmptyAndError()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListView view(&source);
        view.resize(900, 400);
        view.show();
        view.load();
        QCOMPARE(view.model()->state(), State::Loading);
        QCOMPARE(view.stateLabel()->text(), QStringLiteral("Загрузка…"));
        QVERIFY(view.table()->isHidden());
        QVERIFY(view.retryButton()->isHidden());

        source.answerSchema();
        source.answerPage(0, {});
        QCOMPARE(view.model()->state(), State::Empty);
        QCOMPARE(view.stateLabel()->text(), QStringLiteral("Записей нет"));
        view.model()->setSearch(QStringLiteral("нет такого"));
        source.answerPage(1, {});
        QCOMPARE(view.stateLabel()->text(), QStringLiteral("Ничего не найдено по «нет такого»"));

        view.model()->setSearch(QString());
        source.failPage(2, RecordSourceErrorKind::Transport);
        QCOMPARE(view.model()->state(), State::Failed);
        QCOMPARE(view.stateLabel()->text(), QStringLiteral("Нет связи с порталом"));
        QVERIFY(!view.retryButton()->isHidden());
        QTest::mouseClick(view.retryButton(), Qt::LeftButton);
        QCOMPARE(source.pages.size(), 4);
        QCOMPARE(view.model()->state(), State::Loading);
        source.answerPage(3, {titled(schema, QStringLiteral("1"), QStringLiteral("Один"))}, QStringLiteral("c1"));
        QCOMPARE(view.model()->state(), State::Ready);
        QVERIFY(view.stateLabel()->isHidden());
        QVERIFY(!view.table()->isHidden());
        QVERIFY(view.retryButton()->isHidden());

        // A failed next page keeps the rows and retries that page.
        view.model()->fetchMore(QModelIndex());
        QCOMPARE(source.pages.size(), 5);
        source.failPage(4, RecordSourceErrorKind::Portal, QStringLiteral("Ошибка портала"));
        QCOMPARE(view.stateLabel()->text(), QStringLiteral("Ошибка портала"));
        QCOMPARE(view.model()->rowCount(), 1);
        QVERIFY(!view.table()->isHidden());
        view.retryButton()->click();
        QCOMPARE(source.pages.size(), 6);
        QCOMPARE(source.pages.last().cursor, QStringLiteral("c1"));
    }

    void emptyResultKeepsTheToolbarAndOffersAReset()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListView view(&source);
        view.resize(900, 500);
        view.show();
        view.load();
        source.answerSchema();
        source.answerPage(0, {titled(schema, QStringLiteral("1"), QStringLiteral("Один")),
                              titled(schema, QStringLiteral("2"), QStringLiteral("Два"))});
        QVERIFY(view.resetButton()->isHidden());

        view.searchField()->setText(QStringLiteral("нет такого"));
        QTest::keyClick(view.searchField(), Qt::Key_Return);
        source.answerPage(1, {});
        QCOMPARE(view.model()->state(), State::Empty);
        QCOMPARE(view.stateLabel()->text(), QStringLiteral("Ничего не найдено по «нет такого»"));
        QVERIFY(!view.resetButton()->isHidden());
        QCOMPARE(view.resetButton()->text(), QStringLiteral("Сбросить поиск"));
        // The search line and the filter button stay on top; the state sits in the area below them.
        QVERIFY(!view.filterBar()->addButton()->isHidden());
        const int searchY = view.searchField()->mapTo(&view, QPoint()).y();
        const int addY = view.filterBar()->addButton()->mapTo(&view, QPoint()).y();
        const int stateY = view.stateLabel()->mapTo(&view, QPoint()).y();
        QVERIFY(searchY < 60);
        QVERIFY(qAbs(addY - searchY) < view.searchField()->height());
        QVERIFY(stateY > addY + view.filterBar()->addButton()->height());

        // A filter is cleared with the search.
        FilterCondition condition;
        condition.field = QStringLiteral("title");
        condition.op = FilterOp::Contains;
        condition.value = FieldValue::text(QStringLiteral("яяя"), FieldType::String);
        view.filterBar()->addCondition(condition);
        source.answerPage(2, {});
        QCOMPARE(view.resetButton()->text(), QStringLiteral("Сбросить поиск и фильтры"));

        QTest::mouseClick(view.resetButton(), Qt::LeftButton);
        QVERIFY(view.searchField()->text().isEmpty());
        QVERIFY(view.filterBar()->conditions().isEmpty());
        QVERIFY(view.model()->query().search.isEmpty());
        QVERIFY(view.model()->query().filters.isEmpty());
        source.answerPage(source.pages.size() - 1, {titled(schema, QStringLiteral("1"), QStringLiteral("Один"))});
        QVERIFY(!view.table()->isHidden());
        QVERIFY(view.resetButton()->isHidden());
        QCOMPARE(view.model()->rowCount(), 1);
    }

    void columnsFitTheirContentAndTheFirstOneTakesTheRest()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListView view(&source);
        view.setCulture(moscowCulture());
        view.resize(1280, 420);
        view.show();
        view.load();
        source.answerSchema();
        view.model()->setVisibleColumns({QStringLiteral("title"), QStringLiteral("stage"), QStringLiteral("amount"),
                                         QStringLiteral("paid")});
        source.answerPage(0, demoRecords(schema));
        QApplication::processEvents();
        QHeaderView *header = view.table()->horizontalHeader();
        const int count = header->count();
        QVERIFY(count > 2);
        int total = 0;
        for (int column = 0; column < count; ++column) {
            QVERIFY2(header->sectionSize(column) >= header->sectionSizeHint(column),
                     qPrintable(QStringLiteral("header %1 clipped").arg(column)));
            QVERIFY2(header->sectionSize(column) >= view.fittedWidth(column),
                     qPrintable(QStringLiteral("cells %1 clipped").arg(column)));
            total += header->sectionSize(column);
        }
        // Not 100 px each, and the free width goes to the first column, not the last.
        QCOMPARE(total, view.table()->viewport()->width());
        const int last = count - 1;
        QCOMPARE(header->sectionSize(last), view.fittedWidth(last));
        QVERIFY(header->sectionSize(0) > view.fittedWidth(0));
    }

    void aWidthSetOutsideTheFitIsTheUsersAndSurvivesTheNextFit()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListView view(&source);
        view.setCulture(moscowCulture());
        view.resize(1280, 420);
        view.show();
        view.load();
        source.answerSchema();
        view.model()->setVisibleColumns({QStringLiteral("title"), QStringLiteral("stage"), QStringLiteral("amount"),
                                         QStringLiteral("paid")});
        source.answerPage(0, demoRecords(schema));
        QApplication::processEvents();
        QHeaderView *header = view.table()->horizontalHeader();
        const int width = view.fittedWidth(1) + 137;
        header->resizeSection(1, width); // no mouse: not the fit's own resize, so it is the user's
        QFont font = view.table()->font();
        font.setPointSizeF(font.pointSizeF() + 3); // a font change refits the columns
        view.table()->setFont(font);
        QApplication::processEvents();
        QCOMPARE(header->sectionSize(1), width);
    }

    void booleanCellsAreAMarkNotAWord()
    {
        const EntitySchema schema = demoRecordSchema();
        const FieldDescriptor *paid = schema.field(QStringLiteral("paid"));
        QVERIFY(paid);
        const FieldCell yes = FieldCellRenderer::render(*paid, FieldValue::boolean(true), moscowCulture());
        const FieldCell no = FieldCellRenderer::render(*paid, FieldValue::boolean(false), moscowCulture());
        QVERIFY(yes.check);
        QVERIFY(!no.check);
        QVERIFY(yes.flag && no.flag);
        QCOMPARE(yes.text, QStringLiteral("Да")); // still the text of the tooltip and the screen reader
        QVERIFY(yes.accessibleName.endsWith(QStringLiteral("Да")));
        QVERIFY(no.accessibleName.endsWith(QStringLiteral("Нет")));

        // The painter draws the accent mark for «Да», a pale dash for «Нет», nothing for an empty value.
        FieldCellPainter painter;
        auto paint = [&painter](const FieldCell &cell) {
            class OneCell final : public QAbstractListModel {
            public:
                explicit OneCell(const FieldCell &c) : cell(c) {}
                int rowCount(const QModelIndex &) const override { return 1; }
                QVariant data(const QModelIndex &, int role) const override
                {
                    return role == FieldCellRole ? QVariant::fromValue(cell) : QVariant();
                }
                FieldCell cell;
            } model(cell);
            QImage image(200, 34, QImage::Format_ARGB32);
            image.fill(Qt::white);
            QPainter canvas(&image);
            QStyleOptionViewItem option;
            option.rect = image.rect();
            option.font = QApplication::font();
            option.fontMetrics = QFontMetrics(option.font);
            painter.paint(&canvas, option, model.index(0));
            canvas.end();
            int drawn = 0; // anything but the cell ground, above the row's bottom rule
            for (int y = 0; y < image.height() - 2; ++y)
                for (int x = 0; x < image.width(); ++x)
                    if (image.pixelColor(x, y) != theme::palette().surface)
                        ++drawn;
            return drawn;
        };
        QVERIFY(paint(yes) > 0);
        QVERIFY2(paint(no) > 0, "«Нет» is a pale dash, not a blank cell");
        QVERIFY(paint(no) < paint(yes) * 2);
        const FieldCell empty = FieldCellRenderer::render(*paid, FieldValue(), moscowCulture());
        QCOMPARE(paint(empty), 0); // an empty value stays blank
    }

    void enterOpensTheRecord()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordListView view(&source);
        view.resize(900, 400);
        view.show();
        QApplication::setActiveWindow(&view);
        QVERIFY(QTest::qWaitForWindowActive(&view));
        view.load();
        source.answerSchema();
        source.answerPage(0, {titled(schema, QStringLiteral("1"), QStringLiteral("Один")),
                              titled(schema, QStringLiteral("2"), QStringLiteral("Два"))});
        QSignalSpy opened(&view, &RecordListView::recordActivated);
        view.searchField()->setFocus();
        QTest::keyClick(view.searchField(), Qt::Key_Down);
        QVERIFY(view.table()->hasFocus());
        QCOMPARE(view.table()->currentIndex().row(), 0);
        QTest::keyClick(view.table(), Qt::Key_Down);
        QTest::keyClick(view.table(), Qt::Key_Return);
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.at(0).at(0).toString(), QStringLiteral("2"));
    }

    void columnChoiceIsSavedPerAccountAndSchema()
    {
        const EntitySchema schema = demoRecordSchema();
        {
            MemoryRecordSource source(schema, 0);
            source.seed(demoRecords(schema));
            RecordListView view(&source);
            view.setAccountScope(QStringLiteral("portal-a"));
            QTRY_COMPARE(view.model()->state(), State::Ready);
            QVERIFY(view.model()->visibleColumns().contains(QStringLiteral("paid")));
            view.setColumnVisible(QStringLiteral("paid"), false);
            view.setColumnVisible(QStringLiteral("description"), true);
            QVERIFY(!view.model()->visibleColumns().contains(QStringLiteral("paid")));
            QCOMPARE(view.model()->visibleColumns().last(), QStringLiteral("description"));
        }
        {
            MemoryRecordSource source(schema, 0);
            source.seed(demoRecords(schema));
            RecordListView view(&source);
            view.setAccountScope(QStringLiteral("portal-a"));
            QTRY_COMPARE(view.model()->state(), State::Ready);
            QVERIFY(!view.model()->visibleColumns().contains(QStringLiteral("paid")));
            QVERIFY(view.model()->visibleColumns().contains(QStringLiteral("description")));

            view.setAccountScope(QStringLiteral("portal-b"));
            QTRY_COMPARE(view.model()->state(), State::Ready);
            QVERIFY(view.model()->visibleColumns().contains(QStringLiteral("paid")));
            QVERIFY(!view.model()->visibleColumns().contains(QStringLiteral("description")));
        }
    }

    void lastColumnStays()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordListView view(&source);
        view.setAccountScope(QStringLiteral("portal-last"));
        QTRY_COMPARE(view.model()->state(), State::Ready);
        for (const QString &code : view.model()->visibleColumns())
            view.setColumnVisible(code, false);
        QCOMPARE(view.model()->columnCount(), 1);
    }

    // With BX_SHOT_DIR set, saves a PNG of the demo list (offscreen) for visual review.
    void screenshot()
    {
        const auto dir = qEnvironmentVariable("BX_SHOT_DIR");
        if (dir.isEmpty())
            QSKIP("BX_SHOT_DIR is not set");
        QDir().mkpath(dir);
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordListView view(&source);
        view.setCulture(moscowCulture());
        view.resize(1280, 420);
        view.show();
        view.setAccountScope(QStringLiteral("portal-shot"));
        QTRY_COMPARE(view.model()->state(), State::Ready);
        QTest::qWait(100);
        QVERIFY(view.grab().save(QStringLiteral("%1/record_list.png").arg(dir)));
    }

private:
    QTemporaryDir m_settings;
};

QTEST_MAIN(UiRecordListTest)
#include "tst_ui_record_list.moc"
