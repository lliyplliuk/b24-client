#include "cloud_fixture.h"

#include <QSignalSpy>
#include <QTest>

using namespace bx;
using namespace cloud_test;

// The project board's wire beyond the common paths of tst_cloud_projects: what is refused before the
// portal (ids that are not numbers, an empty search, a stage colour that is not RRGGBB), board and stage
// answers in another shape, stage edits the board no longer allows, and the stage list of a project in
// its order. Stubs are hand-written after the shapes the client reads; ids are made up.

namespace {

const QString kTaskList = QStringLiteral("tasks.task.list");
const QString kStages = QStringLiteral("tasks.v2.Group.Stage.list");
const QString kApplyFilter = QStringLiteral("applyFilter");

bool startBackend(CloudBackend &backend)
{
    QSignalSpy connected(&backend, &Backend::connectionChanged);
    backend.start();
    while (connected.isEmpty() || !connected.last().first().toBool()) {
        if (!connected.wait())
            return false;
    }
    return true;
}

QString lastReason(const QSignalSpy &failed)
{
    return failed.isEmpty() ? QString() : failed.last().at(1).toString();
}

QString lastOperation(const QSignalSpy &failed)
{
    return failed.isEmpty() ? QString() : failed.last().at(0).toString();
}

} // namespace

class TestCloudBoardWire : public CloudTestCase {
    Q_OBJECT

private slots:
    void refusedBeforeThePortal();
    void searchKeepsOnlyTasksOfTheProject();
    void stageListInItsOrder();
    void answersInAnotherShape();
    void stageEditsTheBoardNoLongerAllows();
};

void TestCloudBoardWire::refusedBeforeThePortal()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    QSignalSpy failed(&backend, &Backend::failed);
    QSignalSpy found(&backend, &Backend::projectTasksFound);
    const auto before = fixture.requests.size();

    backend.searchProjectTasks(QStringLiteral("abc"), QStringLiteral("x"));
    QCOMPARE(lastReason(failed), QStringLiteral("Некорректный номер проекта"));
    backend.searchProjectTasks(QStringLiteral("17"), QStringLiteral("   "));
    QCOMPARE(found.size(), 1);
    QVERIFY(found.first().at(2).value<QVector<Task>>().isEmpty());
    backend.requestProjectBoard(QStringLiteral("abc"));
    QCOMPARE(lastOperation(failed), operationKey(OperationKind::Board, QStringLiteral("abc")));
    backend.requestProjectStages(QStringLiteral("abc"));
    QCOMPARE(lastOperation(failed), operationKey(OperationKind::ProjectStages, QStringLiteral("abc")));
    backend.requestProjectTimeline(QStringLiteral("abc"));
    QCOMPARE(lastOperation(failed), operationKey(OperationKind::Timeline, QStringLiteral("abc")));
    backend.moveTask(QStringLiteral("17"), QStringLiteral("x"), QStringLiteral("50"));
    QCOMPARE(lastReason(failed), QStringLiteral("Проверьте проект, задачу и стадию"));
    backend.saveStage(QStringLiteral("17"), QStringLiteral("50"), QStringLiteral("Стадия"), {}, QStringLiteral("blue"));
    QCOMPARE(lastReason(failed), QStringLiteral("Укажите цвет стадии в формате RRGGBB"));
    backend.saveStage(QStringLiteral("17"), QStringLiteral("50"), QStringLiteral("Стадия"), QStringLiteral("50"));
    QCOMPARE(lastReason(failed), QStringLiteral("Проверьте название и положение стадии"));
    backend.deleteStage(QStringLiteral("17"), QStringLiteral("x"));
    QCOMPARE(lastReason(failed), QStringLiteral("Проверьте проект и стадию"));
    QCOMPARE(fixture.requests.size(), before);
}

void TestCloudBoardWire::searchKeepsOnlyTasksOfTheProject()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kTaskList, ajaxResult(R"({"tasks":[
        {"id":"42","title":"По номеру","group":{"id":"17"},"stageId":"60"},
        {"id":"43","title":"Другая","group":{"id":"17"}},
        {"id":"x","title":"Без номера","groupId":"17"},
        {"id":"44","title":"Чужая","groupId":"18"}]})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    QSignalSpy found(&backend, &Backend::projectTasksFound);

    backend.searchProjectTasks(QStringLiteral("17"), QStringLiteral("№42"));
    QTRY_COMPARE(found.size(), 1);
    const auto byNumber = found.first().at(2).value<QVector<Task>>();
    QCOMPARE(byNumber.size(), 1);
    QCOMPARE(byNumber.first().id, QStringLiteral("42"));
    QVERIFY(!byNumber.first().stageName.isEmpty());
    QCOMPARE(fixture.requestsFor(kTaskList).last().field(QStringLiteral("filter[ID]")), QStringLiteral("42"));

    // A title with LIKE characters is escaped.
    backend.searchProjectTasks(QStringLiteral("17"), QStringLiteral("50%_\\"));
    QTRY_COMPARE(found.size(), 2);
    QCOMPARE(fixture.requestsFor(kTaskList).last().field(QStringLiteral("filter[TITLE]")), QStringLiteral("%50\\%\\_\\\\%"));
    QCOMPARE(found.last().at(2).value<QVector<Task>>().size(), 2);
}

void TestCloudBoardWire::stageListInItsOrder()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kStages, ajaxResult(R"([{"id":70,"title":"Завершение","sort":300},
        {"id":60,"name":"Проверка","sort":100,"color":"00ADF2"},
        {"id":60,"title":"Повтор","sort":50},{"id":80,"title":"Чужая","groupId":18},
        {"id":"x","title":"Без номера"},{"id":90,"title":""}])"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    QSignalSpy stages(&backend, &Backend::projectStagesLoaded);
    QSignalSpy failed(&backend, &Backend::failed);

    backend.requestProjectStages(QStringLiteral("17"));
    QTRY_COMPARE(stages.size(), 1);
    const auto list = stages.first().at(1).value<QVector<Stage>>();
    QCOMPARE(list.size(), 2);
    QCOMPARE(list.at(0).name, QStringLiteral("Проверка"));
    QCOMPARE(list.at(1).name, QStringLiteral("Завершение"));

    fixture.route(kStages, ajaxResult(R"({"stages":[]})"));
    backend.requestProjectStages(QStringLiteral("17"));
    QTRY_VERIFY(!failed.isEmpty());
    QCOMPARE(lastOperation(failed), operationKey(OperationKind::ProjectStages, QStringLiteral("17")));
}

void TestCloudBoardWire::answersInAnotherShape()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    fixture.route(kApplyFilter, ajaxResult(R"({"columns":{},"items":[]})"));
    fixture.route(kTaskList, ajaxResult(R"({"tasks":{}})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    QSignalSpy failed(&backend, &Backend::failed);
    QSignalSpy boards(&backend, &Backend::boardLoaded);

    backend.requestProjectBoard(QStringLiteral("17"));
    QTRY_VERIFY(!failed.isEmpty());
    QCOMPARE(lastOperation(failed), operationKey(OperationKind::Board, QStringLiteral("17")));
    QVERIFY(boards.isEmpty());

    backend.requestProjectTimeline(QStringLiteral("17"));
    QTRY_COMPARE(lastOperation(failed), operationKey(OperationKind::Timeline, QStringLiteral("17")));
    backend.deleteStage(QStringLiteral("17"), QStringLiteral("50"));
    QTRY_COMPARE(lastOperation(failed), operationKey(OperationKind::BoardEdit, QStringLiteral("17")));
    failed.clear();
    backend.saveStage(QStringLiteral("17"), QStringLiteral("50"), QStringLiteral("Стадия"), {});
    QTRY_COMPARE(failed.size(), 1);
}

void TestCloudBoardWire::stageEditsTheBoardNoLongerAllows()
{
    CloudFixture fixture;
    QVERIFY(fixture.start());
    // Column 50 has a task listed, 60 is empty, 70 has no name.
    fixture.route(kApplyFilter, ajaxResult(R"({"columns":[{"id":50,"name":"Разбор","total":1},
        {"id":"60","name":"Рецензия","total":0},{"id":"70","total":0}],
        "items":[{"id":"42","columnId":50,"data":{"name":"Задача"}}]})"));
    fixture.route(kTaskList, ajaxResult(R"({"tasks":[{"id":"43"}]})"));
    CloudBackend backend(fixture.session(), true);
    QVERIFY(startBackend(backend));
    QSignalSpy failed(&backend, &Backend::failed);

    backend.saveStage(QStringLiteral("17"), QStringLiteral("99"), QStringLiteral("Исчезнувшая"), {});
    QTRY_COMPARE(lastReason(failed), QStringLiteral("Стадия больше не доступна на этой доске"));
    backend.saveStage(QStringLiteral("17"), QString(), QStringLiteral("Новая"), QStringLiteral("99"));
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(lastReason(failed), QStringLiteral("Стадия больше не доступна на этой доске"));
    // Only a colour for a stage without a name: nothing to keep as its name.
    backend.saveStage(QStringLiteral("17"), QStringLiteral("70"), QString(), {}, QStringLiteral("00adf2"));
    QTRY_COMPARE(failed.size(), 3);

    backend.deleteStage(QStringLiteral("17"), QStringLiteral("50"));
    QTRY_COMPARE(failed.size(), 4);
    QCOMPARE(lastReason(failed), QStringLiteral("Портал не подтвердил, что стадию можно удалить без переноса задач"));
    // The board shows the stage empty, the task list by stage does not.
    backend.deleteStage(QStringLiteral("17"), QStringLiteral("60"));
    QTRY_COMPARE(failed.size(), 5);
    QCOMPARE(lastReason(failed), QStringLiteral("На этой стадии ещё есть задачи"));
}

QTEST_MAIN(TestCloudBoardWire)
#include "tst_cloud_board_wire.moc"
