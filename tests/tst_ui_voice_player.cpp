#include "pilot_fixture.h"
#include "ui/message_files.h"

using namespace bx;
using namespace bx::test;

class VoicePlayerTest : public QObject {
    Q_OBJECT

private slots:
    void playsRecordedDemoVoice()
    {
        DemoBackend backend;
        QSignalSpy history(&backend, &Backend::chatMessagesLoaded);
        backend.requestChatMessages(QStringLiteral("c-2"));
        QTRY_COMPARE(history.size(), 1);
        QWidget window;
        LocalFileOpener player;
        ui::MessageFiles files(&backend, [](bool) {}, [](QWidget *, const QString &) {},
                               [](QWidget *, const ui::StatusMessage &) {});
        const auto messages = history.first().at(1).value<QVector<Message>>();
        for (const auto &message : messages)
            for (const auto &file : message.files)
                if (file.isVoice)
                    files.playMessageVoice(file, &window, [] { return true; });
        QCOMPARE(player.opened.size(), 1);
        QVERIFY(QFileInfo::exists(player.opened.first().toLocalFile()));
    }

    void resolvesVoiceAfterHistoryRefresh_data()
    {
        QTest::addColumn<bool>("keepVoice");
        QTest::newRow("same-message") << true;
        QTest::newRow("another-message") << false;
    }

    void resolvesVoiceAfterHistoryRefresh()
    {
        QFETCH(bool, keepVoice);
        FixtureBackend backend;
        backend.holdMessageFileDownload = true;
        ui::MessageFiles files(&backend, [](bool) {}, [](QWidget *, const QString &) {},
                               [](QWidget *, const ui::StatusMessage &) {});
        QListWidget list;
        auto *rows = workspace::configureRows(&list, workspace::Row::Message);
        files.bindMessageFiles(&list);
        Message message;
        message.id = QStringLiteral("21");
        MessageFile voice;
        voice.id = QStringLiteral("42");
        voice.isVoice = true;
        voice.downloadUrl = backend.portalOrigin().resolved(QUrl(QStringLiteral("/voice")));
        message.files = {voice};
        QLabel state;
        ui::presentMessages(&list, &state, {message});
        list.show();
        LocalFileOpener player;
        QVERIFY(rows->activateMedia(list.model()->index(0, 0)));
        if (!keepVoice)
            message.id = QStringLiteral("22");
        ui::presentMessages(&list, &state, {message});
        QFile local(backend.downloadedPath);
        QVERIFY(local.open(QIODevice::WriteOnly));
        local.write(QByteArray::fromHex(
            "524946462600000057415645666d74201000000001000100401f0000803e00000200100064617461020000000000"));
        local.close();
        emit backend.messageFileDownloaded(voice.downloadUrl, backend.downloadedPath);
        QCOMPARE(player.opened.size(), keepVoice ? 1 : 0);
    }

    void opensOnlyCurrentDownloadedAudio_data()
    {
        QTest::addColumn<bool>("audio");
        QTest::addColumn<bool>("current");
        QTest::addColumn<bool>("switchAccount");
        QTest::newRow("audio") << true << true << false;
        QTest::newRow("unrecognized-data") << false << true << false;
        QTest::newRow("row-gone") << true << false << false;
        QTest::newRow("account-switched") << true << true << true;
    }

    void opensOnlyCurrentDownloadedAudio()
    {
        QFETCH(bool, audio);
        QFETCH(bool, current);
        QFETCH(bool, switchAccount);
        FixtureBackend backend;
        backend.holdMessageFileDownload = true;
        QString status;
        ui::MessageFiles files(&backend, [](bool) {}, [](QWidget *, const QString &) {},
                               [&](QWidget *, const ui::StatusMessage &message) { status = message.text; });
        LocalFileOpener player;
        QWidget window;
        MessageFile file;
        file.name = QStringLiteral("remote-name.desktop");
        file.downloadUrl = backend.portalOrigin().resolved(QUrl(QStringLiteral("/voice")));
        file.isVoice = true;
        files.playMessageVoice(file, &window, [&] { return current; });
        QCOMPARE(backend.downloadedUrl, file.downloadUrl);
        QFile local(backend.downloadedPath);
        QVERIFY(local.open(QIODevice::WriteOnly));
        const QByteArray wav = QByteArray::fromHex(
            "524946462600000057415645666d74201000000001000100401f0000803e00000200100064617461020000000000");
        local.write(audio ? wav : QByteArrayLiteral("[Desktop Entry]"));
        local.close();
        if (switchAccount)
            emit backend.accountScopeChanged();
        emit backend.messageFileDownloaded(file.downloadUrl, backend.downloadedPath);
        QCOMPARE(player.opened.size(), (audio && current && !switchAccount) ? 1 : 0);
        if (!player.opened.isEmpty()) {
            const auto path = player.opened.first().toLocalFile();
            QVERIFY(path.endsWith(QStringLiteral(".wav")));
            QVERIFY(QFileInfo::exists(path));
        }
        if (!audio)
            QVERIFY(!status.isEmpty());
    }
};

QTEST_MAIN(VoicePlayerTest)
#include "tst_ui_voice_player.moc"
