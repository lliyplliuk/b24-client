#pragma once

// Scenario tests: the real MainWindow over the real CloudBackend, the portal played by
// CloudFixture with a small stateful chat world (two group chats, their messages, read
// cursors). A scenario acts through the UI like a user and checks what the user sees and
// what reaches the portal. Network, pull and portal answers are local stubs only.

#include "cloud_fixture.h"
#include "pilot_fixture.h"
#include "workspace_sections.h"
#include "app/unread_attention.h"
#include "cloud/cloud_backend.h"
#include "ui/chat_panel.h"
#include "ui/chat_view_bar.h"
#include "ui/row_painter.h"
#include "ui/section_rail_painter.h"
#include "ui/workspace_row_style.h"

#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSystemTrayIcon>
#include <QTimer>

#include <memory>

namespace functional {

using namespace bx;

struct WorldMessage {
    qint64 id = 0;
    int author = 0;
    QString text;
    qint64 replyId = 0;
    QJsonArray files;      // file ids attached to the message
    QJsonObject forward;   // forwarded-from metadata
};

struct WorldChat {
    int id = 0;
    QString name;
    QVector<WorldMessage> messages;
    qint64 readThrough = 0; // the current user's read cursor
    bool muted = false;     // the notifications of the chat are off
    int viewers = 0;        // the portal counts the viewers of the last message of the chat
};

// The portal side of the scenarios. Me = user 11, colleague = user 22.
class ChatWorld {
public:
    static constexpr int me = 11;
    static constexpr int colleague = 22;

    cloud_test::CloudFixture fixture;
    QMap<int, WorldChat> chats;
    QHash<QString, QJsonObject> files; // file id -> portal file row
    QHash<QString, QByteArray> downloads; // path -> bytes
    qint64 nextId = 900;
    QList<QPair<int, QStringList>> reads; // chat id, ids reported read
    QStringList reactions;
    bool failForward = false;

    ChatWorld()
    {
        chats.insert(91, {91, QStringLiteral("Команда"), {}, 0, false});
        chats.insert(92, {92, QStringLiteral("Поддержка"), {}, 0, false});
        for (int i = 0; i < 30; ++i)
            chats[91].messages.append({701 + i, i % 3 ? colleague : me, QStringLiteral("Сообщение %1").arg(i)});
        chats[91].readThrough = chats[91].messages.last().id;
        chats[92].messages.append({801, colleague, QStringLiteral("Вопрос поддержки")});
        chats[92].readThrough = 801;
        install();
    }

    WorldMessage &add(int chat, int author, const QString &text)
    {
        auto &messages = chats[chat].messages;
        messages.append({++nextId, author, text});
        if (author == me)
            chats[chat].readThrough = nextId;
        return messages.last();
    }

    int unread(int chat) const
    {
        int count = 0;
        for (const auto &message : chats.value(chat).messages)
            count += message.author != me && message.id > chats.value(chat).readThrough;
        return count;
    }

    // The colleagues read the last message of the chat: the portal counts the viewers of it and
    // names the first one, and the pull tells the client about the read.
    void readByColleague(int chat, int count = 1)
    {
        auto &state = chats[chat];
        state.viewers = count;
        const auto id = state.messages.last().id;
        fixture.pushIm(QStringLiteral("read%1").arg(id), QStringLiteral("readMessageOpponent"),
                       {{QStringLiteral("chatId"), chat}, {QStringLiteral("dialogId"), QStringLiteral("chat%1").arg(chat)},
                        {QStringLiteral("userId"), colleague}, {QStringLiteral("viewedMessages"), QJsonArray{id}}});
    }

    // A colleague writes: the message exists on the portal and arrives over pull.
    qint64 receive(int chat, const QString &text)
    {
        const auto &message = add(chat, colleague, text);
        const QJsonObject row{{QStringLiteral("id"), message.id}, {QStringLiteral("authorId"), colleague},
                              {QStringLiteral("chatId"), chat}, {QStringLiteral("text"), text},
                              {QStringLiteral("date"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                              {QStringLiteral("params"), QJsonObject{{QStringLiteral("NOTIFY"), "Y"}}}};
        fixture.pushIm(QStringLiteral("m%1").arg(message.id), QStringLiteral("messageChat"),
                       {{QStringLiteral("chatId"), chat}, {QStringLiteral("dialogId"), QStringLiteral("chat%1").arg(chat)},
                        {QStringLiteral("notify"), true}, {QStringLiteral("message"), row},
                        {QStringLiteral("counter"), unread(chat)},
                        {QStringLiteral("chat"), QJsonObject{{QString::number(chat), QJsonObject{
                            {QStringLiteral("id"), chat}, {QStringLiteral("name"), chats.value(chat).name},
                            {QStringLiteral("type"), QStringLiteral("chat")}}}}},
                        {QStringLiteral("users"), QJsonObject{{QString::number(colleague), QJsonObject{
                            {QStringLiteral("id"), colleague}, {QStringLiteral("name"), QStringLiteral("Мария")}}}}}});
        return message.id;
    }

    QJsonObject messageRow(int chat, const WorldMessage &message) const
    {
        QJsonObject row{{QStringLiteral("id"), message.id}, {QStringLiteral("chatId"), chat},
                        {QStringLiteral("authorId"), message.author}, {QStringLiteral("text"), message.text},
                        {QStringLiteral("date"), QDateTime(QDate(2026, 11, 30), QTime(9, 0)).addSecs(message.id)
                             .toUTC().toString(Qt::ISODate)},
                        {QStringLiteral("unread"), message.author != me && message.id > chats.value(chat).readThrough}};
        if (message.replyId)
            row.insert(QStringLiteral("replyId"), message.replyId);
        if (!message.files.isEmpty())
            row.insert(QStringLiteral("files"), message.files);
        if (!message.forward.isEmpty())
            row.insert(QStringLiteral("forward"), message.forward);
        return row;
    }

    QJsonArray users() const
    {
        return {QJsonObject{{QStringLiteral("id"), me}, {QStringLiteral("name"), QStringLiteral("Анна")}},
                QJsonObject{{QStringLiteral("id"), colleague}, {QStringLiteral("name"), QStringLiteral("Мария")}}};
    }

    static QByteArray json(const QJsonObject &object)
    {
        return cloud_test::ajaxResult(QJsonDocument(object).toJson(QJsonDocument::Compact));
    }

    static int chatOf(const QString &dialog)
    {
        return dialog.startsWith(QLatin1String("chat")) ? dialog.mid(4).toInt() : 0;
    }

    const WorldMessage *find(qint64 id, int *chatOut = nullptr) const
    {
        for (const auto &chat : chats) {
            for (const auto &message : chat.messages) {
                if (message.id == id) {
                    if (chatOut)
                        *chatOut = chat.id;
                    return &message;
                }
            }
        }
        return nullptr;
    }

    void install()
    {
        using cloud_test::Request;
        fixture.route(QStringLiteral("im.v2.Recent.load"), [this](const Request &request) {
            if (request.field(QStringLiteral("filter[recentSection]")) == QLatin1String("tasksTask"))
                return json({{QStringLiteral("userId"), me}, {QStringLiteral("recentItems"), QJsonArray{}},
                             {QStringLiteral("chats"), QJsonArray{}}});
            QJsonArray items;
            QJsonArray rows;
            QJsonArray messages;
            QList<const WorldChat *> ordered;
            for (const auto &chat : chats)
                ordered.append(&chat);
            std::sort(ordered.begin(), ordered.end(), [](const WorldChat *a, const WorldChat *b) {
                return a->messages.last().id > b->messages.last().id;
            });
            for (const auto *chat : ordered) {
                const auto dialog = QStringLiteral("chat%1").arg(chat->id);
                const auto &last = chat->messages.last();
                items.append(QJsonObject{{QStringLiteral("dialogId"), dialog}, {QStringLiteral("chatId"), chat->id},
                                         {QStringLiteral("messageId"), last.id}, {QStringLiteral("counter"), unread(chat->id)}});
                rows.append(QJsonObject{{QStringLiteral("id"), chat->id}, {QStringLiteral("dialogId"), dialog},
                                        {QStringLiteral("type"), QStringLiteral("chat")}, {QStringLiteral("name"), chat->name},
                                        {QStringLiteral("lastId"), chat->readThrough},
                                        {QStringLiteral("isMuted"), chat->muted}});
                messages.append(messageRow(chat->id, last));
            }
            return json({{QStringLiteral("userId"), me}, {QStringLiteral("recentItems"), items},
                         {QStringLiteral("chats"), rows}, {QStringLiteral("messages"), messages},
                         {QStringLiteral("users"), users()}});
        });
        fixture.route(QStringLiteral("im.v2.Counter.get"), [this](const Request &) {
            QJsonArray counters;
            for (const auto &chat : chats)
                counters.append(QJsonObject{{QStringLiteral("chatId"), chat.id}, {QStringLiteral("counter"), unread(chat.id)},
                                            {QStringLiteral("recentSections"), QJsonArray{QStringLiteral("default")}}});
            return json({{QStringLiteral("userCounters"), counters}});
        });
        fixture.route(QStringLiteral("im.v2.Chat.load"), [this](const Request &request) {
            const auto dialog = request.field(QStringLiteral("dialogId"));
            const int id = chatOf(dialog);
            if (!chats.contains(id))
                return QByteArray(R"({"status":"error","errors":[{"code":"ACCESS_DENIED"}]})");
            const auto &chat = chats[id];
            QJsonArray messages;
            const auto limit = request.field(QStringLiteral("messageLimit")).toInt();
            const auto first = std::max<qsizetype>(0, chat.messages.size() - (limit > 0 ? limit : 25));
            QJsonArray additional;
            for (auto i = first; i < chat.messages.size(); ++i) {
                messages.append(messageRow(id, chat.messages.at(i)));
                if (const auto reply = chat.messages.at(i).replyId) {
                    int source = 0;
                    if (const auto *quoted = find(reply, &source))
                        additional.append(messageRow(source, *quoted));
                }
            }
            QJsonArray fileRows;
            for (const auto &file : files)
                fileRows.append(file);
            QJsonObject chatRow{{QStringLiteral("id"), id}, {QStringLiteral("dialogId"), dialog},
                                {QStringLiteral("name"), chat.name}, {QStringLiteral("type"), QStringLiteral("chat")},
                                {QStringLiteral("role"), QStringLiteral("member")},
                                {QStringLiteral("lastId"), chat.readThrough}, {QStringLiteral("counter"), unread(id)}};
            if (chat.viewers > 0) {
                // The portal describes the viewers of the last message of the chat.
                chatRow.insert(QStringLiteral("lastMessageViews"),
                               QJsonObject{{QStringLiteral("messageId"), chat.messages.last().id},
                                           {QStringLiteral("countOfViewers"), chat.viewers},
                                           {QStringLiteral("firstViewers"),
                                            QJsonArray{QJsonObject{{QStringLiteral("userId"), colleague},
                                                                  {QStringLiteral("userName"), QStringLiteral("Мария")}}}}});
            }
            return json({{QStringLiteral("chatId"), id},
                         {QStringLiteral("chat"), chatRow},
                         {QStringLiteral("messages"), messages}, {QStringLiteral("additionalMessages"), additional},
                         {QStringLiteral("files"), fileRows}, {QStringLiteral("users"), users()},
                         {QStringLiteral("hasPrevPage"), first > 0}});
        });
        const auto page = [this](const Request &request) {
            const int id = request.field(QStringLiteral("chatId")).toInt();
            const auto before = request.field(QStringLiteral("filter[lastId]")).toLongLong();
            QJsonArray messages;
            const auto &chat = chats[id];
            for (auto i = chat.messages.size() - 1; i >= 0 && messages.size() < 25; --i) {
                if (!before || chat.messages.at(i).id < before)
                    messages.prepend(messageRow(id, chat.messages.at(i)));
            }
            return json({{QStringLiteral("chatId"), id}, {QStringLiteral("messages"), messages},
                         {QStringLiteral("users"), users()}, {QStringLiteral("hasNextPage"), false}});
        };
        fixture.route(QStringLiteral("im.v2.Chat.Message.list"), page);
        fixture.route(QStringLiteral("im.v2.Chat.Message.tail"), page);
        fixture.route(QStringLiteral("im.v2.Chat.Message.read"), [this](const Request &request) {
            const int id = request.field(QStringLiteral("chatId")).toInt();
            QStringList ids;
            for (int i = 0;; ++i) {
                const auto value = request.field(QStringLiteral("ids[%1]").arg(i));
                if (value.isEmpty())
                    break;
                ids.append(value);
                chats[id].readThrough = std::max(chats[id].readThrough, value.toLongLong());
            }
            reads.append({id, ids});
            return json({{QStringLiteral("chatId"), id}, {QStringLiteral("lastId"), chats[id].readThrough},
                         {QStringLiteral("counter"), unread(id)}});
        });
        fixture.route(QStringLiteral("im.v2.Anchor.read"), cloud_test::ajaxResult("true"));
        // The list of the viewers of a message: the colleague who read it.
        fixture.route(QStringLiteral("/rest/im.v2.Chat.Message.tailViewers.json"),
                      [this](const Request &request) {
            const auto id = request.field(QStringLiteral("id"));
            const QJsonObject result{
                {"views", QJsonArray{QJsonObject{{"id", 1}, {"messageId", id.toLongLong()},
                                                 {"userId", colleague}}}},
                {"users", QJsonArray{QJsonObject{{"id", colleague}, {"name", "Мария"}}}}};
            return QByteArray("{\"result\":") + QJsonDocument(result).toJson(QJsonDocument::Compact) + "}";
        });
        fixture.route(QStringLiteral("/rest/im.chat.mute.json"), [this](const Request &request) {
            const int id = chatOf(request.field(QStringLiteral("DIALOG_ID")));
            if (!chats.contains(id))
                return QByteArray(R"({"result":false})");
            // The documented parameter of im.chat.mute is MUTE: Y mutes, N unmutes. ACTION comes from
            // the review and is accepted as a fallback with the same value.
            const auto direction = request.field(QStringLiteral("MUTE"));
            const auto fallback = request.field(QStringLiteral("ACTION"));
            chats[id].muted = (direction.isEmpty() ? fallback : direction) == QLatin1String("Y");
            return QByteArray(R"({"result":true})");
        });
        fixture.route(QStringLiteral("im.v2.Chat.Message.send"), [this](const Request &request) {
            const auto body = QJsonDocument::fromJson(request.body).object();
            if (body.contains(QStringLiteral("fields"))) { // forward: JSON body
                const auto dialog = body.value(QStringLiteral("dialogId")).toString();
                const auto forward = body.value(QStringLiteral("fields")).toObject()
                                         .value(QStringLiteral("forwardIds")).toObject();
                if (forward.isEmpty() || !chats.contains(chatOf(dialog)))
                    return QByteArray(R"({"status":"error","errors":[{"code":"BAD_REQUEST"}]})");
                const auto uuid = forward.constBegin().key();
                if (failForward)
                    return json({{QStringLiteral("failureMap"), QJsonObject{{uuid, QStringLiteral("denied")}}}});
                const auto *source = find(forward.constBegin().value().toInteger());
                auto &copy = add(chatOf(dialog), me, source ? source->text : QString());
                copy.forward = QJsonObject{{QStringLiteral("id"), QString::number(forward.constBegin().value().toInteger())},
                                           {QStringLiteral("userId"), source ? source->author : 0}};
                return json({{QStringLiteral("uuidMap"), QJsonObject{{uuid, copy.id}}}});
            }
            const int id = chatOf(request.field(QStringLiteral("dialogId")));
            if (!chats.contains(id))
                return QByteArray(R"({"status":"error","errors":[{"code":"ACCESS_DENIED"}]})");
            auto &message = add(id, me, request.field(QStringLiteral("fields[message]")));
            message.replyId = request.field(QStringLiteral("fields[replyId]")).toLongLong();
            return json({{QStringLiteral("id"), message.id}});
        });
        fixture.route(QStringLiteral("im.v2.Chat.Message.update"), [this](const Request &request) {
            const auto id = request.field(QStringLiteral("id")).toLongLong();
            for (auto &chat : chats) {
                for (auto &message : chat.messages) {
                    if (message.id == id && message.author == me) {
                        message.text = request.field(QStringLiteral("fields[message]"));
                        return cloud_test::ajaxResult("[]");
                    }
                }
            }
            return cloud_test::ajaxResult("false");
        });
        fixture.route(QStringLiteral("im.v2.Chat.Message.delete"), [this](const Request &request) {
            // The portal binds the message by `id`; without it the action is refused with HTTP 200.
            const auto id = request.field(QStringLiteral("id")).toLongLong();
            if (!id)
                return QByteArray(R"({"status":"error","errors":[{"code":"PARAMETER_NOT_FOUND","message":"Не указан параметр id"}]})");
            for (auto &chat : chats) {
                for (qsizetype i = 0; i < chat.messages.size(); ++i) {
                    if (chat.messages.at(i).id == id) {
                        chat.messages.removeAt(i);
                        return cloud_test::ajaxResult("[]");
                    }
                }
            }
            return cloud_test::ajaxResult("false");
        });
        fixture.route(QStringLiteral("im.v2.Chat.Message.Reaction.add"), [this](const Request &request) {
            reactions.append(request.field(QStringLiteral("messageId")) + QLatin1Char(':')
                             + request.field(QStringLiteral("reaction")));
            return cloud_test::ajaxResult("[]");
        });
    }
};

// Wires the window to the backend the way main.cpp does and drives window activity.
class Workspace {
public:
    explicit Workspace(ChatWorld &world) : world(world)
    {
        backend = std::make_unique<CloudBackend>(world.fixture.session(), true);
        window = std::make_unique<MainWindow>(backend.get(), bx::test::workspaceSections());
        QObject::connect(window.get(), &MainWindow::historyClosed, backend.get(), &CloudBackend::clearOpenHistory);
        window->resize(1000, 640);
        attention = std::make_unique<desktop::UnreadAttention>(*backend, tray, QIcon());
        attention->setWindow(window.get());
        attention->setPopupOwner(backend.get());
    }
    ~Workspace()
    {
        attention.reset();
        window.reset();
        backend->stop();
    }

    bool start()
    {
        QSignalSpy online(backend.get(), &Backend::connectionChanged);
        window->show();
        QApplication::setActiveWindow(window.get());
        activity(true);
        backend->start();
        return !online.isEmpty() || online.wait(5000);
    }

    // main.cpp: updateWorkspaceActivity
    void activity(bool visible)
    {
        backend->setWorkspaceVisible(visible);
        backend->setForeground(visible);
    }

    QListWidget *history() const { return bx::test::findAccessible<QListWidget>(window.get(), QStringLiteral("Сообщения чата")); }
    QListWidget *chatList() const { return bx::test::findAccessible<QListWidget>(window.get(), QStringLiteral("Недавние чаты")); }
    QListWidget *rail() const { return window->findChild<QListWidget *>(QStringLiteral("sections")); }
    QPlainTextEdit *input() const { return bx::test::findAccessible<QPlainTextEdit>(window.get(), QStringLiteral("Текст сообщения")); }
    QLabel *title() const { return bx::test::findAccessible<QLabel>(window.get(), QStringLiteral("Открытый чат")); }

    QListWidgetItem *chatRow(const QString &dialog) const
    {
        auto *list = chatList();
        for (int row = 0; list && row < list->count(); ++row) {
            if (list->item(row)->data(workspace::Id).toString() == dialog)
                return list->item(row);
        }
        return nullptr;
    }
    int chatCount(const QString &dialog) const
    {
        const auto *row = chatRow(dialog);
        return row ? row->data(workspace::Count).toInt() : -1;
    }
    qint64 railCount() const
    {
        auto *sections = rail();
        return sections && sections->count() ? sections->item(0)->data(ui::SectionUnreadCount).toLongLong() : -1;
    }
    QStringList shownIds() const
    {
        QStringList ids;
        auto *list = history();
        for (int row = 0; list && row < list->count(); ++row) {
            const auto id = list->item(row)->data(workspace::ReceiptMessageId).toString();
            if (!id.isEmpty())
                ids.append(id);
        }
        return ids;
    }
    QListWidgetItem *messageRow(qint64 id) const
    {
        auto *list = history();
        for (int row = 0; list && row < list->count(); ++row) {
            if (list->item(row)->data(workspace::ReceiptMessageId).toString() == QString::number(id))
                return list->item(row);
        }
        return nullptr;
    }
    bool atBottom() const
    {
        auto *bar = history()->verticalScrollBar();
        return bar->value() == bar->maximum();
    }

    void openChat(const QString &dialog)
    {
        auto *list = chatList();
        auto *row = chatRow(dialog);
        QVERIFY(list && row);
        list->scrollToItem(row);
        QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualItemRect(row).center());
    }

    void deliverRead() { bx::test::deliverPendingTimer(*window, QStringLiteral("visibleChatReadTimer")); }

    // The visible read of the open chat is delivered by hand: the automatic read that
    // follows an incoming message would hide the bug under test.
    void holdVisibleRead()
    {
        if (!m_readGuard) {
            m_readGuard = new QTimer(window.get());
            m_readGuard->setInterval(5);
            QObject::connect(m_readGuard, &QTimer::timeout, window.get(), [this] {
                auto *timer = readTimer();
                if (timer && timer->isActive())
                    timer->stop();
            });
        }
        m_readGuard->start();
        if (auto *timer = readTimer())
            timer->stop();
    }

    // The visible read is delivered by the real timer again.
    void releaseVisibleRead()
    {
        if (m_readGuard)
            m_readGuard->stop();
    }

    // Delivers the visible read now, as the focus of the window does.
    void deliverVisibleRead()
    {
        auto *timer = readTimer();
        QVERIFY(timer);
        timer->start();
        bx::test::deliverPendingTimer(*window, QStringLiteral("visibleChatReadTimer"));
    }

    QTimer *readTimer() const { return window->findChild<QTimer *>(QStringLiteral("visibleChatReadTimer")); }

    // The panel of the open chat: the notifications open a chat through it.
    ChatPanel *panel() const { return window->findChild<ChatPanel *>(); }

    // The separator above the first unread message of the feed.
    bool hasUnreadDivider() const
    {
        auto *list = history();
        for (int row = 0; list && row < list->count(); ++row) {
            if (list->item(row)->data(workspace::UnreadDivider).toBool())
                return true;
        }
        return false;
    }

    // The line under the last message of the feed, as it is drawn: «✓✓ Просмотрено: …».
    QString viewersLine() const
    {
        auto *list = history();
        if (!list || list->count() == 0)
            return {};
        const auto *delegate = static_cast<const workspace::RowPainter *>(list->itemDelegate());
        const auto index = list->model()->index(list->count() - 1, 0);
        const auto row = list->visualItemRect(list->item(list->count() - 1));
        const auto line = delegate->viewedByLine(index, row);
        return line.plain + line.more;
    }

    // Scrolls the feed up: the newest messages leave the screen.
    void scrollHistoryUp()
    {
        auto *list = history();
        QVERIFY(list);
        list->scrollToTop();
    }

    QMenu *messageMenu(qint64 id)
    {
        auto *list = history();
        auto *row = messageRow(id);
        if (!row)
            return nullptr;
        list->scrollToItem(row);
        list->setCurrentItem(row);
        const auto point = list->visualItemRect(row).center();
        QContextMenuEvent event(QContextMenuEvent::Keyboard, point, list->viewport()->mapToGlobal(point));
        QApplication::sendEvent(list->viewport(), &event);
        return bx::test::visibleMessageMenu();
    }

    static QAction *action(QMenu *menu, const QString &label)
    {
        for (auto *candidate : menu->actions()) {
            if (candidate->text() == label)
                return candidate;
        }
        return nullptr;
    }

    ChatWorld &world;
    std::unique_ptr<CloudBackend> backend;
    std::unique_ptr<MainWindow> window;
    QSystemTrayIcon tray;
    std::unique_ptr<desktop::UnreadAttention> attention;
    QTimer *m_readGuard = nullptr;
};

} // namespace functional
