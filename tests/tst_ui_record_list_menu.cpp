#include "core/universal/demo_records.h"
#include "core/universal/memory_record_source.h"
#include "ui/universal/record_list_model.h"
#include "ui/universal/record_list_view.h"

#include <QApplication>
#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QSettings>
#include <QTemporaryDir>
#include <QTableView>
#include <QTest>
#include <QTimer>
#include <QToolButton>

using namespace bx;
using namespace bx::ui;

// The columns menu of a record list (the «Колонки списка» button and a right click on the header): a
// check per column, the last visible column cannot be hidden, «Сортировка» with every sortable field,
// «Без сортировки» and «По убыванию». The search shortcut puts the cursor into the search line.

namespace {

QAction *actionNamed(QMenu *menu, const QString &text)
{
    for (auto *action : menu->actions()) {
        if (action->text() == text)
            return action;
    }
    return nullptr;
}

QMenu *openColumnsMenu(RecordListView &view)
{
    auto *menu = view.columnsButton()->menu();
    menu->popup(view.mapToGlobal(QPoint(10, 10)));
    return menu;
}

} // namespace

class TestUiRecordListMenu : public QObject {
    Q_OBJECT

private slots:
    // The list keeps its columns in the user's settings: these tests keep theirs in a temporary place.
    void initTestCase()
    {
        QVERIFY(m_settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_settings.path());
    }
    void columnsMenuShowsAndHidesColumns();
    void sortMenuOrdersTheList();
    void headerRightClickOpensTheSameMenu();
    void findShortcutFocusesTheSearch();

private:
    QTemporaryDir m_settings;
};

void TestUiRecordListMenu::columnsMenuShowsAndHidesColumns()
{
    const EntitySchema schema = demoRecordSchema();
    MemoryRecordSource source(schema, 0);
    source.seed(demoRecords(schema));
    RecordListView view(&source);
    view.resize(900, 400);
    view.show();
    view.load();
    QTRY_COMPARE(view.model()->state(), RecordListModel::State::Ready);

    auto *menu = openColumnsMenu(view);
    const auto visible = view.model()->visibleColumns();
    QVERIFY(visible.size() > 1);
    const auto *first = schema.field(visible.first());
    auto *toggle = actionNamed(menu, first->displayTitle());
    QVERIFY(toggle && toggle->isChecked());
    toggle->setChecked(false);
    QVERIFY(!view.model()->visibleColumns().contains(first->code));
    menu->close();

    // Hide all but one: that one cannot be unchecked.
    for (const auto &code : view.model()->visibleColumns().mid(1))
        view.setColumnVisible(code, false);
    menu = openColumnsMenu(view);
    const auto last = view.model()->visibleColumns();
    QCOMPARE(last.size(), 1);
    QVERIFY(!actionNamed(menu, schema.field(last.first())->displayTitle())->isEnabled());
    menu->close();
}

void TestUiRecordListMenu::sortMenuOrdersTheList()
{
    const EntitySchema schema = demoRecordSchema();
    MemoryRecordSource source(schema, 0);
    source.seed(demoRecords(schema));
    RecordListView view(&source);
    view.resize(900, 400);
    view.show();
    view.load();
    QTRY_COMPARE(view.model()->state(), RecordListModel::State::Ready);

    auto *menu = openColumnsMenu(view);
    auto *order = actionNamed(menu, QStringLiteral("Сортировка"))->menu();
    QVERIFY(order);
    QVERIFY(actionNamed(order, QStringLiteral("Без сортировки"))->isChecked());
    QVERIFY(!actionNamed(order, QStringLiteral("По убыванию"))->isEnabled());
    QAction *field = nullptr;
    for (auto *action : order->actions()) {
        if (action->isCheckable() && !action->isChecked() && action->text() != QStringLiteral("По убыванию")) {
            field = action;
            break;
        }
    }
    QVERIFY(field);
    field->trigger();
    QVERIFY(!view.model()->query().sortField.isEmpty());
    menu->close();

    menu = openColumnsMenu(view);
    order = actionNamed(menu, QStringLiteral("Сортировка"))->menu();
    auto *descending = actionNamed(order, QStringLiteral("По убыванию"));
    QVERIFY(descending->isEnabled());
    descending->setChecked(true);
    QVERIFY(view.model()->query().descending);
    actionNamed(order, QStringLiteral("Без сортировки"))->trigger();
    QVERIFY(view.model()->query().sortField.isEmpty());
    menu->close();
}

void TestUiRecordListMenu::headerRightClickOpensTheSameMenu()
{
    const EntitySchema schema = demoRecordSchema();
    MemoryRecordSource source(schema, 0);
    source.seed(demoRecords(schema));
    RecordListView view(&source);
    view.resize(900, 400);
    view.show();
    view.load();
    QTRY_COMPARE(view.model()->state(), RecordListModel::State::Ready);
    bool shown = false;
    QTimer::singleShot(0, &view, [&] {
        auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        shown = popup == view.columnsButton()->menu();
        if (popup)
            popup->close();
    });
    auto *header = view.table()->horizontalHeader();
    emit header->customContextMenuRequested(QPoint(10, 5));
    QVERIFY(shown);
}

void TestUiRecordListMenu::findShortcutFocusesTheSearch()
{
    const EntitySchema schema = demoRecordSchema();
    MemoryRecordSource source(schema, 0);
    RecordListView view(&source);
    view.show();
    QApplication::setActiveWindow(&view);
    view.table()->setFocus();
    view.searchField()->setText(QStringLiteral("договор"));
    QTest::keySequence(&view, QKeySequence::Find);
    QTRY_VERIFY(view.searchField()->hasFocus());
    QCOMPARE(view.searchField()->selectedText(), QStringLiteral("договор"));
}

QTEST_MAIN(TestUiRecordListMenu)
#include "tst_ui_record_list_menu.moc"
