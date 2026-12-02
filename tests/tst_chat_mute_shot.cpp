#include "pilot_fixture.h"
#include "ui/workspace_row_style.h"

using namespace bx;
using namespace bx::test;

// The screenshot of the chat list with a muted chat (offscreen): the crossed bell next to the
// name and the grey unread badge. Skipped unless BX_SHOT_FILE names the file to write.
class ChatMuteShotTest : public PilotFixture {
    Q_OBJECT

private slots:
    void grabsTheListWithAMutedChat()
    {
        const auto path = qEnvironmentVariable("BX_SHOT_FILE");
        if (path.isEmpty())
            QSKIP("BX_SHOT_FILE is not set");
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->demoMode = false;
        backend->chats = {{QStringLiteral("chat91"), QStringLiteral("Команда продаж")},
                           {QStringLiteral("chat92"), QStringLiteral("Поддержка")},
                           {QStringLiteral("chat93"), QStringLiteral("Дизайн и маркетинг")}};
        backend->chats[0].unread = 2;
        backend->chats[1].unread = 4;
        backend->chats[1].muted = true;
        backend->chats[2].lastMessage = QStringLiteral("Макет готов");
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(1100, 700);
        window.show();
        QApplication::setActiveWindow(&window);
        emit backend->connectionChanged(true);
        auto *rows = findAccessible<QListWidget>(&window, QStringLiteral("Недавние чаты"));
        QTRY_VERIFY(rows && rows->count() > 2);
        QTest::qWait(400);
        QVERIFY(window.grab().save(path));
    }
};

QTEST_MAIN(ChatMuteShotTest)
#include "tst_chat_mute_shot.moc"
