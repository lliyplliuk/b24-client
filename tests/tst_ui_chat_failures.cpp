#include "pilot_fixture.h"

using namespace bx;
using namespace bx::test;

// Failures of the chats section where the user is looking: a chat search the portal refused empties the
// results and says why in the window's status; a refused pin of a chat the user did not ask to pin, or a
// failed history search nobody waits for, changes nothing.

namespace {

QString statusText(MainWindow &window)
{
    auto *label = findAccessible<QLabel>(&window, QStringLiteral("Состояние"));
    return label && label->isVisible() ? label->text() : QString();
}

} // namespace

class UiChatFailuresTest : public PilotFixture {
    Q_OBJECT

private slots:
    void refusedChatSearchEmptiesTheResults();
    void failuresNobodyWaitsForChangeNothing();
};

void UiChatFailuresTest::refusedChatSearchEmptiesTheResults()
{
    std::unique_ptr<FixtureBackend> backend(makeFixture());
    MainWindow window(backend.get(), bx::test::workspaceSections());
    window.resize(960, 650);
    window.show();
    QApplication::setActiveWindow(&window);
    auto *search = findAccessible<QLineEdit>(&window, QStringLiteral("Поиск чатов"));
    QVERIFY(search);
    search->setFocus();
    search->setText(QStringLiteral("смета"));
    QTest::keyClick(search, Qt::Key_Return);
    QTRY_COMPARE(backend->searchedChats, QStringLiteral("смета"));
    emit backend->failed(operationKey(OperationKind::SearchChats, QStringLiteral("смета")), QStringLiteral("Поиск недоступен"));
    QTRY_COMPARE(statusText(window), QStringLiteral("Поиск недоступен"));
    auto *chats = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
    QVERIFY(chats);
    for (int row = 0; row < chats->count(); ++row)
        QVERIFY(chats->item(row)->data(workspace::Id).toString().isEmpty());
}

void UiChatFailuresTest::failuresNobodyWaitsForChangeNothing()
{
    std::unique_ptr<FixtureBackend> backend(makeFixture());
    MainWindow window(backend.get(), bx::test::workspaceSections());
    window.resize(960, 650);
    window.show();
    const auto before = statusText(window);
    emit backend->failed(operationKey(OperationKind::ChatPin, QStringLiteral("chat91")), QStringLiteral("Не закреплено"));
    emit backend->failed(operationKey(OperationKind::SearchChat, QStringLiteral("chat91")), QStringLiteral("Поиск закрыт"));
    emit backend->failed(operationKey(OperationKind::SearchChats, QStringLiteral("другое")), QStringLiteral("Поиск закрыт"));
    QCOMPARE(statusText(window), before);
}

QTEST_MAIN(UiChatFailuresTest)
#include "tst_ui_chat_failures.moc"
