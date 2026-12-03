#include "pilot_fixture.h"
#include "ui/message_files.h"
#include "ui/history_list.h"
#include "ui/special_message_painter.h"

using namespace bx;
using namespace bx::test;

class UiSpecialMessagesTest : public PilotFixture {
    Q_OBJECT
private slots:
    void pollResultsAndBrowserFallback()
    {
        QListWidget list;
        list.resize(375, 600);
        auto *rows = workspace::configureRows(&list, workspace::Row::Message);
        Message message;
        message.id = QStringLiteral("42");
        message.poll.emplace();
        message.poll->question = QStringLiteral("Где провести встречу?");
        message.text = message.poll->question;
        message.poll->anonymous = true;
        message.poll->options = {{QStringLiteral("В офисе"), 3, 75.0, QStringLiteral("1")},
                                 {QStringLiteral("Удалённо"), 1, 25.0, QStringLiteral("2")}};
        message.browserUrl = QUrl(QStringLiteral("https://example.test/online/?IM_DIALOG=chat2&IM_MESSAGE=42"));
        QLabel state;
        ui::presentMessages(&list, &state, {message});
        list.show();
        const auto *item = list.item(0);
        const auto accessible = item->data(Qt::AccessibleTextRole).toString();
        QCOMPARE(accessible.count(message.poll->question), 1);
        QVERIFY(item->data(workspace::Detail).toString().isEmpty());
        for (const auto &part : {message.poll->question, QStringLiteral("Анонимный"), QStringLiteral("В офисе"),
                                 QStringLiteral("75%"), QStringLiteral("3"), QStringLiteral("Проголосовать в браузере")})
            QVERIFY2(accessible.contains(part), qPrintable(accessible));
        const auto index = list.model()->index(0, 0);
        const auto area = list.visualRect(index);
        const auto poll = workspace::SpecialMessagePainter{*rows};
        const auto link = poll.browserActionRect(index, area);
        QVERIFY(area.contains(link) && !link.isEmpty());
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "recordBrowser");
        QTest::mouseClick(list.viewport(), Qt::LeftButton, Qt::NoModifier, link.center());
        QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
        QCOMPARE(browserTarget, message.browserUrl);
    }

    void voteActivatesOnlyTheClickedOption()
    {
        QListWidget list;
        list.resize(380, 500);
        auto *rows = workspace::configureRows(&list, workspace::Row::Message);
        QStringList voted;
        rows->setPollVoteHandler([&](const QModelIndex &index, const QString &question, const QString &answer) {
            voted << index.data(workspace::Id).toString() << question << answer;
        });
        Message message;
        message.id = QStringLiteral("12");
        message.poll.emplace();
        message.poll->question = QStringLiteral("Цвет?");
        message.poll->questionId = QStringLiteral("7");
        message.poll->canVote = true;
        message.poll->options = {{QStringLiteral("Красный"), -1, -1, QStringLiteral("1")},
                                 {QStringLiteral("Зелёный"), -1, -1, QStringLiteral("4")}};
        QLabel state;
        ui::presentMessages(&list, &state, {message});
        list.show();
        const auto index = list.model()->index(0, 0);
        const auto area = list.visualRect(index);
        const auto option = workspace::SpecialMessagePainter{*rows}.optionRect(index, area, 1);
        QVERIFY(area.contains(option) && !option.isEmpty());
        QTest::mouseClick(list.viewport(), Qt::LeftButton, Qt::NoModifier, option.center());
        QCOMPARE(voted, QStringList({message.id, message.poll->questionId, message.poll->options[1].id}));
    }

    void hydrationSurvivesRedrawInReadOnlyWindow()
    {
        class PollBackend final : public FixtureBackend {
        public:
            int reads = 0;
            int votes = 0;
            void requestMessagePoll(const QString &) override { ++reads; }
            void voteInMessage(const QString &, const QString &, const QString &) override { ++votes; }
        } backend;
        ui::MessageFiles files(&backend, [](bool) {}, [](QWidget *, const QString &) {},
                               [](QWidget *, const ui::StatusMessage &) {}, true);
        ui::HistoryList list(nullptr);
        list.resize(350, 500);
        auto *rows = workspace::configureRows(&list, workspace::Row::Message);
        files.bindMessageFiles(&list);
        Message msg;
        msg.id = QStringLiteral("23");
        msg.poll.emplace();
        msg.browserUrl = QUrl(QStringLiteral("https://example.test/online/"));
        QLabel state;
        list.showHistory(QStringLiteral("chat2"), &state, {msg});
        QCOMPARE(backend.reads, 1);

        auto poll = *msg.poll;
        poll.question = QStringLiteral("День?");
        poll.questionId = QStringLiteral("1");
        poll.options = {{QStringLiteral("Сегодня"), 2, 100, QStringLiteral("4")}};
        poll.canVote = true;
        poll.needsDetails = false;
        emit backend.messagePollUpdated(msg.id, poll);
        list.confirmMessageEdit(msg.id, QStringLiteral("Комментарий"));
        list.show();
        const auto index = list.model()->index(0, 0);
        const auto presented = index.data(workspace::SpecialMessagePainter::Poll).value<MessagePoll>();
        QCOMPARE(presented.question, poll.question);
        QVERIFY(!presented.canVote);
        QVERIFY(!presented.needsDetails);
        QCOMPARE(backend.reads, 1);
        const auto option = workspace::SpecialMessagePainter{*rows}.optionRect(index, list.visualRect(index), 0);
        QTest::mouseClick(list.viewport(), Qt::LeftButton, Qt::NoModifier, option.center());
        QCOMPARE(backend.votes, 0);

        // A failed refresh keeps known data, and a local redraw must not start another read.
        list.showHistory(QStringLiteral("chat2"), &state, {msg});
        QCOMPARE(backend.reads, 2);
        emit backend.messagePollUnavailable(msg.id);
        list.confirmMessageEdit(msg.id, QStringLiteral("Новый комментарий"));
        const auto settled = list.model()->index(0, 0);
        QVERIFY(!settled.data(workspace::SpecialMessagePainter::Poll).value<MessagePoll>().needsDetails);
        QVERIFY(settled.data(Qt::AccessibleTextRole).toString().contains(QStringLiteral("Проголосовать в браузере")));
        QCOMPARE(backend.reads, 2);
    }

    void completedPollOffersNoVotingAction_data()
    {
        QTest::addColumn<bool>("voted");
        QTest::newRow("closed") << false;
        QTest::newRow("voted") << true;
    }

    void completedPollOffersNoVotingAction()
    {
        QFETCH(bool, voted);
        QListWidget list;
        auto *rows = workspace::configureRows(&list, workspace::Row::Message);
        Message message;
        message.id = QStringLiteral("77");
        message.browserUrl = QUrl(QStringLiteral("https://example.test/online/?IM_DIALOG=chat2&IM_MESSAGE=77"));
        message.poll.emplace();
        message.poll->question = QStringLiteral("Где?");
        message.poll->closed = !voted;
        message.poll->voted = voted;
        message.poll->options = {{QStringLiteral("В офисе"), 2, 100, QStringLiteral("3")}};
        QLabel state;
        ui::presentMessages(&list, &state, {message});
        list.show();
        const auto index = list.model()->index(0, 0);
        const auto label = index.data(Qt::AccessibleTextRole).toString();
        QVERIFY(label.contains(voted ? QStringLiteral("Вы проголосовали") : QStringLiteral("Опрос завершён")));
        QVERIFY(!label.contains(QStringLiteral("Проголосовать в браузере")));
        QVERIFY(workspace::SpecialMessagePainter{*rows}.browserActionRect(index, list.visualRect(index)).isEmpty());
    }

    void unknownHasBrowserAction()
    {
        QListWidget list;
        list.resize(380, 400);
        auto *rows = workspace::configureRows(&list, workspace::Row::Message);
        Message message;
        message.id = QStringLiteral("99");
        message.unsupportedContent = true;
        message.browserUrl = QUrl(QStringLiteral("https://example.test/online/?IM_DIALOG=chat2&IM_MESSAGE=99"));
        QLabel state;
        ui::presentMessages(&list, &state, {message});
        list.show();
        const auto label = list.item(0)->data(Qt::AccessibleTextRole).toString();
        QVERIFY2(!label.contains(QStringLiteral("не поддерживается")), qPrintable(label));
        QVERIFY2(label.contains(QStringLiteral("Открыть в браузере")), qPrintable(label));
        const auto index = list.model()->index(0, 0);
        const auto area = list.visualRect(index);
        const auto link = workspace::SpecialMessagePainter{*rows}.browserActionRect(index, area);
        QVERIFY(!link.isEmpty());
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "recordBrowser");
        QTest::mouseClick(list.viewport(), Qt::LeftButton, Qt::NoModifier, link.center());
        QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
        QCOMPARE(browserTarget, message.browserUrl);
    }

    void emptyMessageWithoutBrowserUrlStaysPlain()
    {
        QListWidget list;
        list.resize(380, 400);
        auto *rows = workspace::configureRows(&list, workspace::Row::Message);
        Message message;
        message.id = QStringLiteral("96");
        message.author = QStringLiteral("Иван");
        message.unsupportedContent = true;
        QLabel state;
        ui::presentMessages(&list, &state, {message});
        list.show();
        const auto *item = list.item(0);
        QVERIFY(item);
        const auto label = item->data(Qt::AccessibleTextRole).toString();
        QVERIFY2(!label.contains(QStringLiteral("не поддерживается")), qPrintable(label));
        QVERIFY2(!label.contains(QStringLiteral("Открыть в браузере")), qPrintable(label));
        const auto index = list.model()->index(0, 0);
        const auto area = list.visualRect(index);
        const auto painter = workspace::SpecialMessagePainter{*rows};
        QVERIFY(painter.browserActionRect(index, area).isEmpty());
        QVERIFY(!painter.hasCard(index));
    }

    void unsupportedContentWithTextShowsNoPlaque()
    {
        QListWidget list;
        list.resize(380, 400);
        auto *rows = workspace::configureRows(&list, workspace::Row::Message);
        Message message;
        message.id = QStringLiteral("98");
        message.text = QStringLiteral("Обычное сообщение");
        message.unsupportedContent = true;
        QLabel state;
        ui::presentMessages(&list, &state, {message});
        list.show();
        const auto label = list.item(0)->data(Qt::AccessibleTextRole).toString();
        QVERIFY2(!label.contains(QStringLiteral("не поддерживается")), qPrintable(label));
        QVERIFY(label.contains(message.text));
        const auto index = list.model()->index(0, 0);
        const auto area = list.visualRect(index);
        QVERIFY(workspace::SpecialMessagePainter{*rows}.browserActionRect(index, area).isEmpty());
        QVERIFY(!workspace::SpecialMessagePainter{*rows}.hasCard(index));

        // The row is as tall as a plain text message of the same kind.
        QListWidget plain;
        plain.resize(380, 400);
        workspace::configureRows(&plain, workspace::Row::Message);
        Message ordinary = message;
        ordinary.unsupportedContent = false;
        QLabel plainState;
        ui::presentMessages(&plain, &plainState, {ordinary});
        plain.show();
        QCOMPARE(list.model()->index(0, 0).data(Qt::SizeHintRole).toSize(),
                 plain.model()->index(0, 0).data(Qt::SizeHintRole).toSize());
    }

    void stickerPaintsLargeImageOnTransparentBackground()
    {
        QListWidget list;
        list.resize(550, 400);
        auto *rows = workspace::configureRows(&list, workspace::Row::Message);
        QPixmap sticker(64, 64);
        sticker.fill(Qt::transparent);
        QPainter brush(&sticker);
        brush.fillRect(16, 16, 32, 32, Qt::magenta);
        brush.end();
        Message message;
        message.id = QStringLiteral("4");
        message.stickerUrl = QUrl(QStringLiteral("https://example.test/sticker.png"));
        MessageFile file;
        file.isImage = file.isSticker = true;
        file.previewUrl = message.stickerUrl;
        message.files = {file};
        rows->setMessagePreviewSource([&](const QUrl &url) { return url == file.previewUrl ? &sticker : nullptr; });
        QLabel state;
        ui::presentMessages(&list, &state, {message});
        list.show();
        const auto pixels = list.viewport()->grab().toImage();
        QRect ink;
        const auto area = list.visualItemRect(list.item(0)).intersected(pixels.rect());
        for (int y = area.top(); y <= area.bottom(); ++y)
            for (int x = area.left(); x <= area.right(); ++x)
                if (pixels.pixelColor(x, y) == QColor(Qt::magenta))
                    ink |= QRect(x, y, 1, 1);
        QVERIFY(ink.width() > sticker.width());
        QCOMPARE(pixels.pixelColor(ink.left() - 8, ink.center().y()), pixels.pixelColor(area.right() - 1, ink.center().y()));
    }

    void circularVideoUsesTheVideoHandlerAndPoster()
    {
        QListWidget list;
        list.resize(550, 450);
        auto *rows = workspace::configureRows(&list, workspace::Row::Message);
        QPixmap poster(80, 60);
        poster.fill(Qt::magenta);
        rows->setVideoPreviewSource([&](const MessageFile &) { return &poster; });
        QString opened;
        rows->setMessageVideoHandler([&](const QModelIndex &, const MessageFile &file) { opened = file.id; });
        Message message;
        message.id = QStringLiteral("14");
        MessageFile file;
        file.id = QStringLiteral("15");
        file.isVideo = file.isVideoNote = true;
        file.downloadUrl = QUrl(QStringLiteral("https://example.test/video.mp4"));
        message.files = {file};
        QLabel state;
        ui::presentMessages(&list, &state, {message});
        list.show();
        const auto pixels = list.viewport()->grab().toImage();
        QRect colored;
        const auto area = list.visualItemRect(list.item(0)).intersected(pixels.rect());
        for (int y = area.top(); y <= area.bottom(); ++y)
            for (int x = area.left(); x <= area.right(); ++x)
                if (pixels.pixelColor(x, y) == QColor(Qt::magenta))
                    colored |= QRect(x, y, 1, 1);
        QVERIFY(colored.isValid());
        QVERIFY(pixels.pixelColor(colored.topLeft() + QPoint(2, 2)) != QColor(Qt::magenta));
        QTest::mouseClick(list.viewport(), Qt::LeftButton, Qt::NoModifier, colored.center());
        QCOMPARE(opened, file.id);
    }

    void voiceIsPlayableFromTheRow()
    {
        QListWidget list;
        auto *rows = workspace::configureRows(&list, workspace::Row::Message);
        QString opened;
        bool pending = false;
        rows->setMessageVideoHandler([&](const QModelIndex &, const MessageFile &file) { opened = file.id; });
        rows->setPreviewPendingSource([&](const MessageFile &file) { return file.isVoice && pending; });
        Message message;
        message.id = QStringLiteral("10");
        message.outgoing = true;
        MessageFile file;
        file.id = QStringLiteral("11");
        file.name = QStringLiteral("voice.ogg");
        file.downloadUrl = QUrl(QStringLiteral("https://example.test/voice"));
        file.isVoice = true;
        file.durationSeconds = 65;
        message.files = {file};
        QLabel state;
        ui::presentMessages(&list, &state, {message});
        QVERIFY(list.item(0)->data(Qt::AccessibleTextRole).toString().contains(QStringLiteral("1:05")));
        QVERIFY(rows->activateMedia(list.model()->index(0, 0)));
        QCOMPARE(opened, file.id);
        list.show();
        const auto index = list.model()->index(0, 0);
        const auto area = list.visualRect(index);
        const auto idle = list.viewport()->grab().toImage();
        QPoint play;
        for (int y = area.top() + 3; y <= area.bottom() - 3 && play.isNull(); ++y)
            for (int x = area.left() + 3; x <= area.right() - 3; ++x)
                if (idle.pixelColor(x, y) == workspace::Accent && idle.pixelColor(x + 3, y) == workspace::Accent
                    && idle.pixelColor(x, y + 3) == workspace::Accent) {
                    play = QPoint(x, y);
                    break;
                }
        QVERIFY(!play.isNull());
        opened.clear();
        QTest::mouseClick(list.viewport(), Qt::LeftButton, Qt::NoModifier, play);
        QCOMPARE(opened, file.id);
        pending = true;
        QVERIFY(rows->hasVisibleLoadingPreview(index, area, area));
        QVERIFY(list.viewport()->grab().toImage() != idle);
    }
private:
    Q_INVOKABLE void recordBrowser(const QUrl &url) { browserTarget = url; }
    QUrl browserTarget;
};

QTEST_MAIN(UiSpecialMessagesTest)
#include "tst_ui_special_messages.moc"
