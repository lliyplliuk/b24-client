#include "pilot_fixture.h"
#include "core/tunables.h"
#include "ui/message_files.h"
#include "ui/status_line.h"

#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QTemporaryDir>

using namespace bx;
using namespace bx::test;

namespace {

// The interval of the auto hiding of a result message, shortened for the tests: the real one
// is the five seconds of the owner.
constexpr int kTestAutoHideMs = 40;

} // namespace

class StatusLineTest : public PilotFixture {
    Q_OBJECT

private slots:
    void cleanup()
    {
        ui::setStatusNoticeAutoHideMs(bx::tunables::kStatusNoticeAutoHideMs);
    }

    // The status line shows plain text: the tags of a tooltip are not visible in it.
    void theStatusLineShowsPlainText()
    {
        ui::setStatusNoticeAutoHideMs(kTestAutoHideMs);
        QLabel line;
        ui::setStatusNotice(&line, QStringLiteral("Файл сохранён: смета.xlsx"));
        QCOMPARE(line.text(), QStringLiteral("Файл сохранён: смета.xlsx"));
        QVERIFY(!line.text().contains(QLatin1String("<qt>")));
        QVERIFY(!line.text().contains(QLatin1Char('<')));
    }

    // A saved file is a result: the status line shows the plain text and hides it by itself.
    void theSavedFileNoticeHidesItself()
    {
        ui::setStatusNoticeAutoHideMs(kTestAutoHideMs);
        FixtureBackend backend;
        backend.holdMessageFileDownload = true;
        QLabel line;
        ui::MessageFiles files(&backend, [](bool) {}, [](QWidget *, const QString &) {},
            [&line](QWidget *, const ui::StatusMessage &message) { ui::applyStatus(&line, message); });
        QWidget window;
        window.show();
        QTemporaryDir destination;
        QVERIFY(destination.isValid());
        const auto path = destination.filePath(QStringLiteral("Смета.xlsx"));
        MessageFile file;
        file.name = QStringLiteral("Смета.xlsx");
        file.downloadUrl = backend.portalOrigin().resolved(QUrl(QStringLiteral("/files/1")));
        files.saveMessageFile(file, &window);
        auto *dialog = window.findChild<QFileDialog *>(QStringLiteral("messageFileSaveDialog"));
        QVERIFY(dialog);
        dialog->selectFile(path);
        QVERIFY(QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection));
        QCOMPARE(backend.downloadedPath, path);

        QFile saved(path);
        QVERIFY(saved.open(QIODevice::WriteOnly));
        QCOMPARE(saved.write("fixture"), 7);
        saved.close();
        emit backend.messageFileDownloaded(file.downloadUrl, path);

        QCOMPARE(line.text(), QStringLiteral("Файл сохранён: Смета.xlsx"));
        QVERIFY(!line.text().contains(QLatin1String("<qt>")));
        QVERIFY(!line.isHidden());
        QTRY_VERIFY_WITH_TIMEOUT(line.isHidden(), 5000);
        QVERIFY(line.text().isEmpty());
    }

    // An error is not a result: it stays on the screen while it is true.
    void theErrorStaysOnTheScreen()
    {
        ui::setStatusNoticeAutoHideMs(kTestAutoHideMs);
        QLabel line;
        ui::setStatusLabel(&line, QStringLiteral("Не удалось сохранить файл"));
        QVERIFY(!line.isHidden());
        QTest::qWait(kTestAutoHideMs * 3);
        QVERIFY(!line.isHidden());
        QCOMPARE(line.text(), QStringLiteral("Не удалось сохранить файл"));
    }

    // A message that came later is not hidden by the timer of the previous one.
    void aNewerMessageSurvivesTheTimerOfThePreviousOne()
    {
        ui::setStatusNoticeAutoHideMs(kTestAutoHideMs);
        QLabel line;
        ui::setStatusNotice(&line, QStringLiteral("Файл сохранён: смета.xlsx"));
        QVERIFY(!line.isHidden());
        ui::setStatusLabel(&line, QStringLiteral("Загружаем файл…"), true);
        QTest::qWait(kTestAutoHideMs * 3);
        QVERIFY(!line.isHidden());
        QCOMPARE(line.text(), QStringLiteral("Загружаем файл…"));
    }

    // An error after a result is not hidden: the timer of the result is cancelled.
    void anErrorAfterAResultStaysOnTheScreen()
    {
        ui::setStatusNoticeAutoHideMs(kTestAutoHideMs);
        QLabel line;
        ui::setStatusNotice(&line, QStringLiteral("Файл сохранён: смета.xlsx"));
        ui::setStatusLabel(&line, QStringLiteral("Не удалось сохранить файл"));
        QTest::qWait(kTestAutoHideMs * 3);
        QVERIFY(!line.isHidden());
        QCOMPARE(line.text(), QStringLiteral("Не удалось сохранить файл"));
    }

    // The timer of the first result is cancelled: the second result, that came later, is still
    // on the screen when the interval of the first one has passed, and hides itself afterwards.
    void theTimerOfTheFirstResultIsCancelled()
    {
        const int interval = 200;
        ui::setStatusNoticeAutoHideMs(interval);
        QLabel line;
        QElapsedTimer clock;
        clock.start();
        ui::setStatusNotice(&line, QStringLiteral("Первое сообщение"));
        while (clock.elapsed() < interval / 2)
            QTest::qWait(5);
        // The second result comes with a delay: it has its own timer.
        ui::setStatusNotice(&line, QStringLiteral("Второе сообщение"));
        while (clock.elapsed() < interval + interval / 10)
            QTest::qWait(5);
        // The interval of the first message has passed: the second one is still on the screen.
        QVERIFY(!line.isHidden());
        QCOMPARE(line.text(), QStringLiteral("Второе сообщение"));
        // And it hides itself by its own timer.
        QTRY_VERIFY_WITH_TIMEOUT(line.isHidden(), 5000);
        QVERIFY(line.text().isEmpty());
    }

    // The result of a successful action of the chat hides itself.
    void theResultOfAChatActionHidesItself()
    {
        ui::setStatusNoticeAutoHideMs(kTestAutoHideMs);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        auto *status = findAccessible<QLabel>(&window, QStringLiteral("Состояние"));
        QVERIFY(status);
        emit backend->chatActionSucceeded(QStringLiteral("c-1"), QStringLiteral("Сообщение переслано"));
        QCOMPARE(status->text(), QStringLiteral("Сообщение переслано"));
        QVERIFY(!status->isHidden());
        QTRY_VERIFY_WITH_TIMEOUT(status->isHidden(), 5000);
    }

    // The status line of the task card hides a result as well.
    void theTaskCardHidesAResult()
    {
        ui::setStatusNoticeAutoHideMs(kTestAutoHideMs);
        QWidget parent;
        Task task;
        task.id = QStringLiteral("501");
        task.name = QStringLiteral("Починить кран");
        ui::TaskCardDialog card(task, QString(), &parent);
        card.show();
        auto *status = findAccessible<QLabel>(&card, QStringLiteral("Состояние карточки"));
        QVERIFY(status);
        card.setStatus(QStringLiteral("Файл сохранён: смета.xlsx"), false, true);
        QCOMPARE(status->text(), QStringLiteral("Файл сохранён: смета.xlsx"));
        QVERIFY(!status->isHidden());
        QTRY_VERIFY_WITH_TIMEOUT(status->isHidden(), 5000);
    }

    // The window status line shows the plain text of a saved file and hides it by itself.
    void theWindowStatusLineShowsTheSavedFile()
    {
        ui::setStatusNoticeAutoHideMs(kTestAutoHideMs);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        backend->holdMessageFileDownload = true;
        const QUrl url(QStringLiteral("https://example.bitrix24.ru/company/personal/file/download/1/"));
        Message fileMessage;
        fileMessage.id = QStringLiteral("file");
        fileMessage.outgoing = true;
        fileMessage.files = {{QStringLiteral("1"), QStringLiteral("Смета.xlsx"), 36152, url}};
        backend->messages = {fileMessage};
        backend->taskMessages = backend->messages;
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(960, 650);
        window.show();
        auto *history = findAccessible<QListWidget>(&window, QStringLiteral("Сообщения чата"));
        QVERIFY(history);
        QTRY_COMPARE(history->count(), 1);
        auto *status = findAccessible<QLabel>(&window, QStringLiteral("Состояние"));
        QVERIFY(status);

        const auto row = history->visualItemRect(history->item(0));
        QTest::mouseClick(history->viewport(), Qt::LeftButton, Qt::NoModifier,
                          QPoint(row.left() + 130, row.bottom() - 20));
        QTRY_VERIFY(window.findChild<QFileDialog *>(QStringLiteral("messageFileSaveDialog")));
        auto *dialog = window.findChild<QFileDialog *>(QStringLiteral("messageFileSaveDialog"));
        QTemporaryDir destination;
        QVERIFY(destination.isValid());
        const auto path = destination.filePath(QStringLiteral("confirmed.xlsx"));
        dialog->selectFile(path);
        QVERIFY(QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection));
        QTRY_COMPARE(backend->downloadedPath, path);
        QFile saved(path);
        QVERIFY(saved.open(QIODevice::WriteOnly));
        QCOMPARE(saved.write("fixture"), 7);
        saved.close();
        emit backend->messageFileDownloaded(url, path);

        QCOMPARE(status->text(), QStringLiteral("Файл сохранён: confirmed.xlsx"));
        QVERIFY(!status->text().contains(QLatin1String("<qt>")));
        QTRY_VERIFY_WITH_TIMEOUT(status->isHidden(), 5000);
    }
};

QTEST_MAIN(StatusLineTest)

#include "tst_ui_status_line.moc"
