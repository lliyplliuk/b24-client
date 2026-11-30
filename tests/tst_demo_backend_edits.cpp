#include "core/demo_backend.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace bx;

// The demo's own data answers like a portal: every edit of a task, a stage, a chat or a project either
// changes what the next read shows or is refused with a reason under the operation key the view tracks.
// Demo data: projects p-1 (stages s-1…s-3, tasks t-1…t-3) and p-2 (the same stages, empty); people 1–3.

namespace {

Task boardTask(DemoBackend &backend, const QString &projectId, const QString &taskId)
{
    QSignalSpy loaded(&backend, &Backend::boardLoaded);
    backend.requestProjectBoard(projectId);
    if (!loaded.wait())
        return {};
    for (const auto &stage : loaded.first().at(1).value<QVector<Stage>>()) {
        for (const auto &task : stage.tasks) {
            if (task.id == taskId)
                return task;
        }
    }
    return {};
}

QString lastFailure(QSignalSpy &failed)
{
    return failed.isEmpty() ? QString() : failed.last().at(1).toString();
}

} // namespace

class TestDemoBackendEdits : public QObject {
    Q_OBJECT

private slots:
    void taskRequisitesAndStatuses();
    void taskMovesBetweenProjectsAndStages();
    void taskEditRefusals();
    void subtaskAndTaskCreationRefusals();
    void stagesAndMovesOnTheBoard();
    void searchesAndPins();
    void readsOfMissingThings();
    void uploadsAndAttachments();
};

void TestDemoBackendEdits::taskRequisitesAndStatuses()
{
    DemoBackend backend;
    QSignalSpy updated(&backend, &Backend::taskUpdated);
    QSignalSpy failed(&backend, &Backend::failed);
    const QString task = QStringLiteral("t-1");

    TaskEdit edit;
    edit.deadline = QStringLiteral("2026-12-31");
    edit.creatorId = QStringLiteral("2");
    edit.assigneeId = QStringLiteral("3");
    edit.observerIds = QStringList{QStringLiteral("1"), QStringLiteral("2")};
    edit.statusAction = TaskStatusAction::Start;
    backend.updateTask(task, edit);
    QTRY_COMPARE(updated.size(), 1);
    auto shown = boardTask(backend, QStringLiteral("p-1"), task);
    QCOMPARE(shown.due, QStringLiteral("2026-12-31"));
    QCOMPARE(shown.createdBy, QStringLiteral("Ирина Соколова"));
    QCOMPARE(shown.assignee, QStringLiteral("Тимлид"));
    QCOMPARE(shown.observers, (QStringList{QStringLiteral("Алексей Морозов"), QStringLiteral("Ирина Соколова")}));
    QCOMPARE(shown.status, QStringLiteral("Выполняется"));
    QVERIFY(shown.statusActions.contains(TaskStatusAction::Pause));

    // Each status the task offers, and back.
    int expected = 1;
    for (const auto &[action, status] : {std::pair{TaskStatusAction::Complete, QStringLiteral("Завершена")},
                                         std::pair{TaskStatusAction::Renew, QStringLiteral("Ждёт выполнения")},
                                         std::pair{TaskStatusAction::Defer, QStringLiteral("Отложена")}}) {
        TaskEdit change;
        change.statusAction = action;
        backend.updateTask(task, change);
        ++expected;
        QTRY_COMPARE(updated.size(), expected);
        shown = boardTask(backend, QStringLiteral("p-1"), task);
        QCOMPARE(shown.status, status);
    }
    QVERIFY(failed.isEmpty());
    QVERIFY(shown.statusActions == QVector<TaskStatusAction>{TaskStatusAction::Renew});
}

void TestDemoBackendEdits::taskMovesBetweenProjectsAndStages()
{
    DemoBackend backend;
    QSignalSpy updated(&backend, &Backend::taskUpdated);
    QSignalSpy failed(&backend, &Backend::failed);

    // To another stage of the same project.
    TaskEdit stage;
    stage.stageId = QStringLiteral("s-3");
    backend.updateTask(QStringLiteral("t-1"), stage);
    QTRY_COMPARE(updated.size(), 1);
    QCOMPARE(boardTask(backend, QStringLiteral("p-1"), QStringLiteral("t-1")).stageName, QStringLiteral("Готово"));

    // To the first stage of another project.
    TaskEdit project;
    project.projectId = QStringLiteral("p-2");
    backend.updateTask(QStringLiteral("t-1"), project);
    QTRY_COMPARE(updated.size(), 2);
    const auto moved = boardTask(backend, QStringLiteral("p-2"), QStringLiteral("t-1"));
    QCOMPARE(moved.project, QStringLiteral("Портал поддержки"));
    QCOMPARE(moved.stageId, QStringLiteral("s-1"));
    QVERIFY(boardTask(backend, QStringLiteral("p-1"), QStringLiteral("t-1")).id.isEmpty());

    // A project or stage that does not exist.
    TaskEdit nowhere;
    nowhere.projectId = QStringLiteral("p-9");
    backend.updateTask(QStringLiteral("t-1"), nowhere);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(lastFailure(failed), QStringLiteral("Проект не найден"));
    TaskEdit noStage;
    noStage.stageId = QStringLiteral("s-9");
    backend.updateTask(QStringLiteral("t-1"), noStage);
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(lastFailure(failed), QStringLiteral("Стадия не найдена"));
    QCOMPARE(failed.last().at(0).toString(), operationKey(OperationKind::UpdateTask, QStringLiteral("t-1")));
}

void TestDemoBackendEdits::taskEditRefusals()
{
    DemoBackend backend;
    QSignalSpy failed(&backend, &Backend::failed);

    TaskEdit blank;
    blank.title = QStringLiteral("   ");
    backend.updateTask(QStringLiteral("t-1"), blank);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(lastFailure(failed), QStringLiteral("Проверьте задачу и её название"));

    TaskEdit stranger;
    stranger.assigneeId = QStringLiteral("99");
    backend.updateTask(QStringLiteral("t-1"), stranger);
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(lastFailure(failed), QStringLiteral("Реквизит задачи недоступен"));

    TaskEdit renew;
    renew.statusAction = TaskStatusAction::Renew; // a pending task cannot be renewed
    backend.updateTask(QStringLiteral("t-1"), renew);
    QTRY_COMPARE(failed.size(), 3);
    QCOMPARE(lastFailure(failed), QStringLiteral("Реквизит задачи недоступен"));

    TaskEdit observer;
    observer.observerIds = QStringList{QStringLiteral("99")};
    backend.updateTask(QStringLiteral("t-1"), observer);
    QTRY_COMPARE(failed.size(), 4);
    QCOMPARE(lastFailure(failed), QStringLiteral("Наблюдатель не найден"));
}

void TestDemoBackendEdits::subtaskAndTaskCreationRefusals()
{
    DemoBackend backend;
    QSignalSpy failed(&backend, &Backend::failed);
    TaskEdit draft;
    draft.title = QStringLiteral("Подзадача");

    backend.createSubtask(QString(), QStringLiteral("p-1"), draft);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(lastFailure(failed), QStringLiteral("Родительская задача не найдена"));
    backend.createSubtask(QStringLiteral("t-404"), QStringLiteral("p-1"), draft);
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(lastFailure(failed), QStringLiteral("Родительская задача не найдена"));

    TaskEdit untitled;
    backend.createTask(QStringLiteral("p-1"), untitled);
    QTRY_COMPARE(failed.size(), 3);
    QCOMPARE(lastFailure(failed), QStringLiteral("Проверьте проект и название задачи"));

    auto wrongStage = draft;
    wrongStage.stageId = QStringLiteral("s-9");
    backend.createTask(QStringLiteral("p-1"), wrongStage);
    QTRY_COMPARE(failed.size(), 4);
    QCOMPARE(lastFailure(failed), QStringLiteral("Стадия не найдена"));

    auto stranger = draft;
    stranger.assigneeId = QStringLiteral("99");
    backend.createTask(QStringLiteral("p-1"), stranger);
    QTRY_COMPARE(failed.size(), 5);
    QCOMPARE(lastFailure(failed), QStringLiteral("Участник задачи не найден"));

    backend.createProject(QStringLiteral("  "));
    QTRY_COMPARE(failed.size(), 6);
    QCOMPARE(lastFailure(failed), QStringLiteral("Введите название проекта"));
}

void TestDemoBackendEdits::stagesAndMovesOnTheBoard()
{
    DemoBackend backend;
    QSignalSpy board(&backend, &Backend::boardUpdated);
    QSignalSpy stages(&backend, &Backend::projectStagesLoaded);
    QSignalSpy failed(&backend, &Backend::failed);
    const QString project = QStringLiteral("p-1");

    backend.requestProjectStages(project);
    QTRY_COMPARE(stages.size(), 1);
    QCOMPARE(stages.first().at(1).value<QVector<Stage>>().size(), 3);

    backend.moveTask(project, QStringLiteral("t-1"), QStringLiteral("s-2"));
    QTRY_COMPARE(board.size(), 1);
    QCOMPARE(boardTask(backend, project, QStringLiteral("t-1")).stageId, QStringLiteral("s-2"));
    backend.moveTask(project, QStringLiteral("t-1"), QStringLiteral("s-2")); // already there
    QTRY_COMPARE(board.size(), 2);
    backend.moveTask(project, QStringLiteral("t-404"), QStringLiteral("s-2"));
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(lastFailure(failed), QStringLiteral("Задача или стадия не найдена"));

    backend.saveStage(project, QStringLiteral("s-3"), QStringLiteral("Сделано"), QStringLiteral("0"), QStringLiteral("zz"));
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(lastFailure(failed), QStringLiteral("Укажите цвет стадии в формате RRGGBB"));
    backend.saveStage(project, QStringLiteral("s-3"), QString(), QString());
    QTRY_COMPARE(failed.size(), 3);
    QCOMPARE(lastFailure(failed), QStringLiteral("Проверьте проект и название стадии"));
    backend.saveStage(project, QStringLiteral("s-9"), QStringLiteral("Нет"), QString());
    QTRY_COMPARE(failed.size(), 4);
    QCOMPARE(lastFailure(failed), QStringLiteral("Стадия не найдена"));

    // Renaming renames the stage of its tasks; "0" moves it first.
    backend.saveStage(project, QStringLiteral("s-3"), QStringLiteral("Сделано"), QStringLiteral("0"));
    QTRY_COMPARE(board.size(), 3);
    QCOMPARE(boardTask(backend, project, QStringLiteral("t-3")).stageName, QStringLiteral("Сделано"));
    backend.requestProjectStages(project);
    QTRY_COMPARE(stages.size(), 2);
    QCOMPARE(stages.last().at(1).value<QVector<Stage>>().first().id, QStringLiteral("s-3"));

    // A stage with tasks or the last stage stays.
    backend.deleteStage(project, QStringLiteral("s-3"));
    QTRY_COMPARE(failed.size(), 5);
    backend.deleteStage(QStringLiteral("p-2"), QStringLiteral("s-3"));
    QTRY_COMPARE(board.size(), 4);
}

void TestDemoBackendEdits::searchesAndPins()
{
    DemoBackend backend;
    QSignalSpy chats(&backend, &Backend::chatsFound);
    QSignalSpy taskChats(&backend, &Backend::taskChatsFound);
    QSignalSpy chatPins(&backend, &Backend::chatPinChanged);
    QSignalSpy projectPins(&backend, &Backend::projectPinChanged);
    QSignalSpy tasks(&backend, &Backend::projectTasksFound);
    QSignalSpy failed(&backend, &Backend::failed);

    backend.searchChats(QStringLiteral(" продаж "));
    QTRY_COMPARE(chats.size(), 1);
    QCOMPARE(chats.first().at(1).value<QVector<Chat>>().size(), 1);
    backend.searchTaskChats(QStringLiteral("стенд"));
    QTRY_COMPARE(taskChats.size(), 1);

    backend.setChatPinned(QStringLiteral("c-2"), true);
    QTRY_COMPARE(chatPins.size(), 1);
    QVERIFY(chatPins.first().at(1).toBool());
    backend.setChatPinned(QStringLiteral("c-404"), true);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(lastFailure(failed), QStringLiteral("Чат не найден"));
    backend.setProjectPinned(QStringLiteral("p-2"), true);
    QTRY_COMPARE(projectPins.size(), 1);
    backend.setProjectPinned(QStringLiteral("p-404"), true);
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(lastFailure(failed), QStringLiteral("Проект не найден"));

    backend.searchProjectTasks(QStringLiteral("p-1"), QStringLiteral("#t-2"));
    QTRY_COMPARE(tasks.size(), 1);
    QCOMPARE(tasks.last().at(2).value<QVector<Task>>().size(), 1);
    backend.searchProjectTasks(QStringLiteral("p-1"), QStringLiteral("стенд"));
    QTRY_COMPARE(tasks.size(), 2);
    QCOMPARE(tasks.last().at(2).value<QVector<Task>>().first().id, QStringLiteral("t-2"));
    backend.searchProjectTasks(QStringLiteral("p-1"), QStringLiteral("  "));
    QTRY_COMPARE(tasks.size(), 3);
    QVERIFY(tasks.last().at(2).value<QVector<Task>>().isEmpty());
    backend.searchProjectTasks(QStringLiteral("p-404"), QStringLiteral("x"));
    QTRY_COMPARE(failed.size(), 3);
}

void TestDemoBackendEdits::readsOfMissingThings()
{
    DemoBackend backend;
    QSignalSpy failed(&backend, &Backend::failed);
    QSignalSpy groups(&backend, &Backend::groupChatCreated);

    backend.requestProjectBoard(QStringLiteral("p-404"));
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.last().at(0).toString(), operationKey(OperationKind::Board, QStringLiteral("p-404")));
    backend.requestProjectTimeline(QStringLiteral("p-404"));
    QTRY_COMPARE(failed.size(), 2);
    backend.requestTaskMessages(QStringLiteral("t-404"));
    QTRY_COMPARE(failed.size(), 3);
    QCOMPARE(lastFailure(failed), QStringLiteral("Чат задачи не найден"));
    backend.searchMessages(QStringLiteral("c-404"), QStringLiteral("x"), false);
    QTRY_COMPARE(failed.size(), 4);
    QCOMPARE(lastFailure(failed), QStringLiteral("Чат не найден"));

    backend.createGroupChat(QStringLiteral("Один"), {QStringLiteral("2"), QStringLiteral("2")});
    QTRY_COMPARE(failed.size(), 5);
    QCOMPARE(lastFailure(failed), QStringLiteral("Выберите нескольких сотрудников"));
    // A group without a title is named after its members.
    backend.createGroupChat(QString(), {QStringLiteral("2"), QStringLiteral("3")});
    QTRY_COMPARE(groups.size(), 1);

    Person me;
    bool answered = false;
    backend.requestCurrentPerson([&](Person person) {
        me = person;
        answered = true;
    });
    QTRY_VERIFY(answered);
    QCOMPARE(me.name, QStringLiteral("Алексей Морозов"));
}

void TestDemoBackendEdits::uploadsAndAttachments()
{
    DemoBackend backend;
    QSignalSpy uploaded(&backend, &Backend::fileUploaded);
    QSignalSpy failed(&backend, &Backend::failed);
    QTemporaryDir directory;
    const auto path = directory.filePath(QStringLiteral("photo.png"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("png");
    file.close();

    backend.uploadChatImage(QStringLiteral("c-1"), path, false, QString(30000, QLatin1Char('a')));
    QCOMPARE(failed.size(), 1);
    QCOMPARE(lastFailure(failed), QStringLiteral("Подпись к изображению может содержать не больше 20 000 символов"));
    backend.uploadChatImage(QStringLiteral("c-1"), path, false, QStringLiteral("Подпись"));
    QTRY_COMPARE(uploaded.size(), 1);
    backend.uploadChatFile(QStringLiteral("t-1"), directory.filePath(QStringLiteral("missing")), true);
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(lastFailure(failed), QStringLiteral("Файл или чат недоступен"));
    backend.attachTaskFile(QStringLiteral("t-404"), path);
    QTRY_COMPARE(failed.size(), 3);
    QCOMPARE(lastFailure(failed), QStringLiteral("Файл или задача недоступны"));
    backend.attachTaskFile(QStringLiteral("t-1"), path);
    QTRY_COMPARE(uploaded.size(), 2);
    QCOMPARE(boardTask(backend, QStringLiteral("p-1"), QStringLiteral("t-1")).attachments.last(), QStringLiteral("photo.png"));
}

QTEST_MAIN(TestDemoBackendEdits)
#include "tst_demo_backend_edits.moc"
