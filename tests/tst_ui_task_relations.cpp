#include "ui/task_relations_panel.h"
#include "ui/workspace_style.h"

#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

using namespace bx;
using namespace bx::ui;

// The relations part of the task card on its own: checklists with groups and items, the new item form,
// toggling an item (only through the owner), subtasks and Gantt links that open on a click, and the
// history that loads when it is first shown. What the user sees in each list, and what the card asks for.

namespace {

QStringList rows(QListWidget *list)
{
    QStringList texts;
    for (int row = 0; row < list->count(); ++row) {
        const auto *item = list->item(row);
        const auto text = item->data(Qt::AccessibleTextRole).toString();
        texts.append(text.isEmpty() ? item->text() : text);
    }
    return texts;
}

QListWidget *listNamed(TaskRelationsPanel &panel, const QString &name)
{
    for (auto *list : panel.findChildren<QListWidget *>()) {
        if (list->accessibleName() == name)
            return list;
    }
    return nullptr;
}

QPushButton *buttonNamed(TaskRelationsPanel &panel, const QString &text)
{
    for (auto *button : panel.findChildren<QPushButton *>()) {
        if (button->text() == text)
            return button;
    }
    return nullptr;
}

QVector<TaskChecklistItem> checklist()
{
    return {{QStringLiteral("g1"), {}, QStringLiteral("Подготовка"), false, false},
            {QStringLiteral("g2"), {}, QStringLiteral("Проверка"), false, false},
            {QStringLiteral("i1"), QStringLiteral("g1"), QStringLiteral("Собрать данные"), true, true},
            {QStringLiteral("i2"), QStringLiteral("g2"), QStringLiteral("Сверить отчёт"), false, true},
            {QStringLiteral("i3"), QStringLiteral("g9"), QStringLiteral("Без группы"), false, false}};
}

} // namespace

class TestUiTaskRelations : public QObject {
    Q_OBJECT

private slots:
    void checklistGroupsItemsAndNewItem();
    void togglingGoesThroughTheOwner();
    void subtasksAndLinksOpenOnAClick();
    void historyLoadsWhenFirstShown();
    void failuresAreShownInPlace();
};

void TestUiTaskRelations::checklistGroupsItemsAndNewItem()
{
    TaskRelationsPanel panel(nullptr);
    panel.show();
    QStringList added;
    panel.onAdd = [&](const QString &group, const QString &title) { added.append(group + QLatin1Char('/') + title); };
    auto *tree = panel.findChild<QTreeWidget *>(QStringLiteral("taskChecklist"));
    auto *group = panel.findChild<QComboBox *>();
    auto *title = panel.findChild<QLineEdit *>();
    auto *add = buttonNamed(panel, QStringLiteral("Добавить"));
    QVERIFY(tree && group && title && add);

    panel.setWritable(true);
    QVERIFY(!title->isEnabled()); // not loaded yet
    panel.setChecklist(checklist());
    QCOMPARE(tree->topLevelItemCount(), 3); // two groups and the item of an unknown group
    QCOMPARE(tree->topLevelItem(0)->child(0)->checkState(0), Qt::Checked);
    QVERIFY(!(tree->topLevelItem(2)->flags() & Qt::ItemIsUserCheckable));
    QCOMPARE(group->count(), 3); // the two checklists and «Новый чек-лист»
    QCOMPARE(group->itemText(2), QStringLiteral("Новый чек-лист"));
    QVERIFY(title->isEnabled());
    QVERIFY(!add->isEnabled()); // no title yet

    group->setCurrentIndex(1);
    title->setText(QStringLiteral("  Подписать акт "));
    QVERIFY(add->isEnabled());
    QTest::keyClick(title, Qt::Key_Return);
    QCOMPARE(added, QStringList{QStringLiteral("g2/Подписать акт")});
    QVERIFY(panel.checklistPending());
    QVERIFY(!title->isEnabled());
    QTest::keyClick(title, Qt::Key_Return); // pending: nothing more
    QCOMPARE(added.size(), 1);

    // The portal confirmed: the title is cleared; the next read keeps the chosen group.
    panel.confirmChecklistChange();
    QVERIFY(title->text().isEmpty());
    panel.setChecklist(checklist());
    QCOMPARE(group->currentData().toString(), QStringLiteral("g2"));
    QVERIFY(!panel.checklistPending());

    panel.setChecklist({});
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Пунктов пока нет"));
}

void TestUiTaskRelations::togglingGoesThroughTheOwner()
{
    TaskRelationsPanel panel(nullptr);
    panel.show();
    QList<QPair<QString, bool>> toggled;
    panel.onToggle = [&](const QString &id, bool complete) { toggled.append({id, complete}); };
    auto *tree = panel.findChild<QTreeWidget *>(QStringLiteral("taskChecklist"));
    panel.setChecklist(checklist());

    // Read-only: the box goes back and nothing is asked.
    auto *item = tree->topLevelItem(1)->child(0);
    item->setCheckState(0, Qt::Checked);
    QCOMPARE(item->checkState(0), Qt::Unchecked);
    QVERIFY(toggled.isEmpty());

    panel.setWritable(true);
    item->setCheckState(0, Qt::Checked);
    // The box shows the portal's state until the change is confirmed by a new read.
    QCOMPARE(item->checkState(0), Qt::Unchecked);
    QCOMPARE(toggled.size(), 1);
    QCOMPARE(toggled.first().first, QStringLiteral("i2"));
    QVERIFY(toggled.first().second);
    QVERIFY(panel.checklistPending());
    item->setCheckState(0, Qt::Checked); // while pending: refused
    QCOMPARE(toggled.size(), 1);
    panel.setChecklistPending(false);

    // A group row and an unchanged state ask nothing.
    tree->topLevelItem(0)->setText(0, QStringLiteral("Подготовка!"));
    tree->topLevelItem(0)->child(0)->setText(0, QStringLiteral("Собрать данные!"));
    QCOMPARE(toggled.size(), 1);
}

void TestUiTaskRelations::subtasksAndLinksOpenOnAClick()
{
    TaskRelationsPanel panel(nullptr);
    panel.resize(400, 900);
    panel.show();
    QStringList opened;
    int created = 0;
    panel.onOpenChild = [&](const QString &id) { opened.append(id); };
    panel.onCreateChild = [&] { ++created; };
    auto *children = listNamed(panel, QStringLiteral("Подзадачи"));
    auto *links = listNamed(panel, QStringLiteral("Зависимости Ганта"));
    QVERIFY(children && links);

    Task child;
    child.id = QStringLiteral("57");
    child.name = QStringLiteral("Подготовить стенд");
    child.status = QStringLiteral("Выполняется");
    panel.setSubtasks({child});
    QCOMPARE(children->count(), 1);
    panel.setDependencies({{QStringLiteral("58"), QStringLiteral("Согласовать"), QStringLiteral("finish_start"), true},
                           {QStringLiteral("59"), QString(), QStringLiteral("start_start"), false},
                           {QStringLiteral("60"), QStringLiteral("Странный тип"), QStringLiteral("odd"), false},
                           {QStringLiteral("61"), QStringLiteral("Непонятные концы"), QStringLiteral("a_b"), false}});
    QCOMPARE(links->count(), 4);
    const auto texts = rows(links);
    QVERIFY(texts.at(0).contains(QStringLiteral("Предшественник · окончание–начало")));
    QVERIFY(texts.at(1).contains(QStringLiteral("Задача №59")));
    QVERIFY(texts.at(1).contains(QStringLiteral("Последователь · начало–начало")));

    const auto activate = [](QListWidget *list) {
        list->setFocus();
        list->setCurrentRow(0);
        QTest::keyClick(list, Qt::Key_Return);
    };
    activate(children);
    activate(links);
    QCOMPARE(opened, (QStringList{QStringLiteral("57"), QStringLiteral("58")}));

    auto *newChild = buttonNamed(panel, QStringLiteral("Новая подзадача"));
    QVERIFY(!newChild->isEnabled());
    panel.setWritable(true);
    newChild->click();
    QCOMPARE(created, 1);

    panel.setSubtasks({});
    panel.setDependencies({});
    activate(children);
    activate(links);
    QCOMPARE(opened.size(), 2); // the empty rows open nothing
}

void TestUiTaskRelations::historyLoadsWhenFirstShown()
{
    TaskRelationsPanel panel(nullptr);
    panel.show();
    int requested = 0;
    panel.onHistory = [&] { ++requested; };
    auto *button = buttonNamed(panel, QStringLiteral("История задачи"));
    auto *history = listNamed(panel, QStringLiteral("История изменений задачи"));
    QVERIFY(button && history);
    QVERIFY(!history->isVisible());

    button->click();
    QVERIFY(history->isVisible());
    QCOMPARE(requested, 1);
    button->click();
    button->click(); // still loading: not asked again
    QCOMPARE(requested, 1);

    panel.setHistory({{QStringLiteral("1"), QStringLiteral("Название"), QStringLiteral("Анна"),
                       QDateTime(QDate(2026, 11, 20), QTime(13, 5), Qt::UTC), QStringLiteral("Было → Стало")},
                      {QStringLiteral("2"), QStringLiteral("Создана"), QString(), QDateTime::currentDateTimeUtc(),
                       QStringLiteral("Без автора")},
                      {QStringLiteral("3"), QStringLiteral("Срок"), QStringLiteral("Борис"), QDateTime::currentDateTimeUtc(), {}}},
                     true);
    const auto texts = rows(history);
    QCOMPARE(texts.size(), 4);
    QVERIFY(texts.at(0).contains(QStringLiteral("Анна · Было → Стало")));
    QVERIFY(texts.last().contains(QStringLiteral("Показаны последние записи")));

    // Shown again after a read: read again.
    button->click();
    button->click();
    QCOMPARE(requested, 2);
    panel.setHistory({}, false);
    QVERIFY(rows(history).first().contains(QStringLiteral("Записей пока нет")));
}

void TestUiTaskRelations::failuresAreShownInPlace()
{
    TaskRelationsPanel panel(nullptr);
    panel.show();
    auto *tree = panel.findChild<QTreeWidget *>(QStringLiteral("taskChecklist"));
    panel.checklistReadFailed();
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Чек-листы недоступны"));
    // After a successful read a failed re-read keeps the list.
    panel.setChecklist(checklist());
    panel.checklistReadFailed();
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Подготовка"));

    panel.subtasksReadFailed();
    QVERIFY(rows(listNamed(panel, QStringLiteral("Подзадачи"))).first().contains(QStringLiteral("Подзадачи недоступны")));
    panel.dependenciesReadFailed();
    QVERIFY(rows(listNamed(panel, QStringLiteral("Зависимости Ганта"))).first().contains(QStringLiteral("Связи недоступны")));
    panel.historyFailed();
    QVERIFY(rows(listNamed(panel, QStringLiteral("История изменений задачи"))).first().contains(QStringLiteral("История недоступна")));
}

QTEST_MAIN(TestUiTaskRelations)
#include "tst_ui_task_relations.moc"
