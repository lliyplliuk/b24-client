#include "ui/task_card_controller.h"
#include "ui/task_card_dialog.h"

#include "pilot_fixture.h"

#include <QTreeWidget>

using namespace bx;
using namespace bx::test;

// Reads and writes of an open task card that fail: each failure lands where the user looks for it (the
// card's state line, the checklist, the subtasks, the links, the history) and only for the task it is
// about; failures of another task leave the card alone.

namespace {

ui::TaskCardDialog *openCard(MainWindow &window, const QString &taskId)
{
    window.openTaskCard(taskId);
    return static_cast<ui::TaskCardDialog *>(window.findChild<QDialog *>(QStringLiteral("taskCardDialog")));
}

QString cardStatus(ui::TaskCardDialog *card)
{
    auto *label = findAccessible<QLabel>(card, QStringLiteral("Состояние карточки"));
    return label ? label->text() : QString();
}

QStringList listTexts(ui::TaskCardDialog *card, const QString &name)
{
    QStringList texts;
    if (auto *list = findAccessible<QListWidget>(card, name)) {
        for (int row = 0; row < list->count(); ++row)
            texts.append(list->item(row)->text());
    }
    return texts;
}

} // namespace

class UiTaskCardFailuresTest : public PilotFixture {
    Q_OBJECT

private slots:
    void relationReadsFailInTheirOwnPlace();
    void failuresOfAnotherTaskLeaveTheCardAlone();
    void stagesAndHistoryFailures();
};

void UiTaskCardFailuresTest::relationReadsFailInTheirOwnPlace()
{
    std::unique_ptr<FixtureBackend> backend(makeFixture());
    MainWindow window(backend.get(), bx::test::workspaceSections());
    window.resize(960, 650);
    window.show();
    auto *card = openCard(window, QStringLiteral("501"));
    QVERIFY(card && card->isVisible());

    emit backend->failed(operationKey(OperationKind::Checklist, QStringLiteral("501")), QStringLiteral("Чек-листы закрыты"));
    auto *tree = card->findChild<QTreeWidget *>(QStringLiteral("taskChecklist"));
    QVERIFY(tree);
    QCOMPARE(cardStatus(card), QStringLiteral("Чек-листы закрыты"));

    emit backend->failed(operationKey(OperationKind::Subtasks, QStringLiteral("501")), QStringLiteral("Подзадачи закрыты"));
    QVERIFY(listTexts(card, QStringLiteral("Подзадачи")).join(QLatin1Char('\n')).contains(QStringLiteral("Подзадачи недоступны")));
    emit backend->failed(operationKey(OperationKind::GanttLinks, QStringLiteral("501")), QStringLiteral("Связи закрыты"));
    QVERIFY(listTexts(card, QStringLiteral("Зависимости Ганта")).join(QLatin1Char('\n')).contains(QStringLiteral("Связи недоступны")));
    QCOMPARE(cardStatus(card), QStringLiteral("Связи закрыты"));

    card->relations()->setChecklistPending(true);
    emit backend->failed(operationKey(OperationKind::ChecklistWrite, QStringLiteral("501")), QStringLiteral("Пункт не сохранён"));
    QVERIFY(!card->relations()->checklistPending());
    QCOMPARE(cardStatus(card), QStringLiteral("Пункт не сохранён"));

    emit backend->failed(operationKey(OperationKind::TaskHistory, QStringLiteral("501")), QStringLiteral("История закрыта"));
    QVERIFY(listTexts(card, QStringLiteral("История изменений задачи")).join(QLatin1Char('\n')).contains(QStringLiteral("История недоступна")));

    // A failed people search and an older page of the task chat do not break the card.
    emit backend->failed(operationKey(OperationKind::SearchPeople, QStringLiteral("people-1")), QStringLiteral("Поиск недоступен"));
    emit backend->failed(operationKey(OperationKind::OlderChat, QStringLiteral("501"), QStringLiteral("1"), QStringLiteral("task")),
                         QStringLiteral("Старые сообщения недоступны"));
    emit backend->failed(operationKey(OperationKind::MessageEdit, QStringLiteral("chat-x"), QStringLiteral("9")),
                         QStringLiteral("Не изменено"));
    QVERIFY(card->isVisible());
}

void UiTaskCardFailuresTest::failuresOfAnotherTaskLeaveTheCardAlone()
{
    std::unique_ptr<FixtureBackend> backend(makeFixture());
    MainWindow window(backend.get(), bx::test::workspaceSections());
    window.show();
    auto *card = openCard(window, QStringLiteral("501"));
    QVERIFY(card);
    const auto before = cardStatus(card);
    for (const auto kind : {OperationKind::Checklist, OperationKind::Subtasks, OperationKind::GanttLinks,
                            OperationKind::TaskHistory, OperationKind::CreateSubtask, OperationKind::CreateTask,
                            OperationKind::UpdateTask, OperationKind::DeleteTask})
        emit backend->failed(operationKey(kind, QStringLiteral("999")), QStringLiteral("Не про эту задачу"));
    QCOMPARE(cardStatus(card), before);
}

void UiTaskCardFailuresTest::stagesAndHistoryFailures()
{
    std::unique_ptr<FixtureBackend> backend(makeFixture());
    MainWindow window(backend.get(), bx::test::workspaceSections());
    window.show();
    auto *card = openCard(window, QStringLiteral("501"));
    QVERIFY(card);
    // Stages of a project the card did not ask for change nothing; the task chat search of another task neither.
    const auto before = cardStatus(card);
    emit backend->failed(operationKey(OperationKind::ProjectStages, QStringLiteral("777")), QStringLiteral("Стадии закрыты"));
    emit backend->failed(operationKey(OperationKind::SearchTaskChat, QStringLiteral("999")), QStringLiteral("Поиск закрыт"));
    emit backend->failed(operationKey(OperationKind::MessageContext, QStringLiteral("chat-x"), QStringLiteral("5")),
                         QStringLiteral("Контекст закрыт"));
    QCOMPARE(cardStatus(card), before);
}

QTEST_MAIN(UiTaskCardFailuresTest)
#include "tst_ui_task_card_failures.moc"
