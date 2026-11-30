#include "ui/chat_panel.h"
#include "ui/workspace_directory.h"
#include "ui/reaction_catalog.h"
#include "ui/message_files.h"
#include "ui/workspace_message_previews.h"
#include "core/operations.h"
#include "ui/task_dialogs.h"
#include "ui/reaction_palette.h"
#include "ui/message_menu_window.h"

#include "ui/workspace_presentation.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>
#include <array>
#include <memory>
#include <utility>
#include <QComboBox>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPersistentModelIndex>
#include <QRegularExpression>
#include <QSet>
#include <QUrlQuery>

namespace bx {

namespace {
bool editableMessage(const QModelIndex &message)
{
    return message.isValid() && !message.data(workspace::ReceiptMessageId).toString().isEmpty()
        && message.data(workspace::Outgoing).toBool() && !message.data(workspace::SystemMessage).toBool();
}
} // namespace

QWidget *ChatPanel::messageActionOwner(const QAbstractItemModel *model, const QString &dialog)
{
    auto *card = m_workspace.card();
    if (!model || dialog.isEmpty())
        return nullptr;
    if (card && card->isVisible() && card->taskChatDialogId() == dialog && card->messageList()->model() == model)
        return card;
    if ((!card || !card->isVisible()) && m_active && m_currentChatId == dialog
        && m_chatMessages->isVisible() && m_chatMessages->model() == model)
        return window();
    return nullptr;
}

bool ChatPanel::beginMessageEdit(const QPersistentModelIndex &message, const QString &dialog)
{
    if (!writable() || m_backend->isDemo() || m_backend->portalOrigin().host().isEmpty() || !editableMessage(message))
        return false;
    auto *owner = messageActionOwner(message.model(), dialog);
    if (!owner)
        return false;
    auto *card = m_workspace.card();
    const bool cardHistory = owner == card;
    auto *composer = cardHistory ? card->composer() : m_chatComposer;
    if (!composer || composer->input()->isReadOnly() || m_workspace.uploadPending()
        || (cardHistory ? m_workspace.taskSendPending() : m_chatSendController.pending()))
        return false;
    const auto id = message.data(workspace::ReceiptMessageId).toString();
    const auto resolve = messageActionTarget(message, dialog);
    composer->beginMessageEdit(dialog, id, message.data(workspace::RawMessageBody).toString(),
                              [this, resolve, dialog, id](const QString &text) {
        if (writable() && editableMessage(resolve()))
            m_backend->changeMessage(dialog, id, MessageAction::Edit, text);
    });
    return true;
}

bool ChatPanel::editLatestMessage(const ui::HistoryList *history, const QString &dialog)
{
    if (!history->showingLiveHistory())
        return false;
    for (int row = history->count() - 1; row >= 0; --row) {
        const auto message = history->model()->index(row, 0);
        if (editableMessage(message))
            return beginMessageEdit(message, dialog);
    }
    return false;
}

std::function<QPersistentModelIndex()> ChatPanel::messageActionTarget(const QPersistentModelIndex &message,
                                                                      const QString &dialog)
{
    const QPointer<QAbstractItemModel> model(const_cast<QAbstractItemModel *>(message.model()));
    const auto id = message.data(workspace::ReceiptMessageId).toString();
    return [this, model, dialog, message, id, account = m_backend->settingsScope()] {
        if (account != m_backend->settingsScope() || !messageActionOwner(model, dialog))
            return QPersistentModelIndex{};
        return message.isValid() && message.data(workspace::ReceiptMessageId).toString() == id
            ? message : ui::messageIndex(model, id);
    };
}

void ChatPanel::recordConfirmedReaction(const QString &dialog, const QString &id, const QString &code)
{
    if (m_reactionAccountScope == m_backend->settingsScope()
        && m_pendingReactionAdds.remove(Backend::reactionOperationKey(dialog, id, code)))
        incrementReactionFrequency(code);
}

void ChatPanel::actOnMessageReaction(const QPersistentModelIndex &message, const QString &dialog, const QString &code,
                                      const QPoint &anchor, QWidget *parent)
{
    const auto id = message.data(workspace::ReceiptMessageId).toString();
    if (!writable() || m_backend->isDemo() || !message.isValid() || id.isEmpty() || dialog.isEmpty()
        || message.data(workspace::SystemMessage).toBool())
        return;
    const auto own = message.data(workspace::OwnMessageReactions).toStringList();
    if (!code.isEmpty()) {
        const bool remove = own.contains(code);
        const auto account = m_backend->settingsScope();
        if (account != m_reactionAccountScope) {
            m_pendingReactionAdds.clear();
            m_reactionAccountScope = account;
        }
        if (!remove && !account.isEmpty() && ui::findReaction(code)) {
            const auto key = Backend::reactionOperationKey(dialog, id, code);
            constexpr qsizetype maxPendingReactions = 32;
            if (!m_pendingReactionAdds.contains(key) && m_pendingReactionAdds.size() >= maxPendingReactions)
                m_pendingReactionAdds.erase(m_pendingReactionAdds.begin());
            m_pendingReactionAdds.insert(key);
        }
        m_backend->changeMessage(dialog, id, remove ? MessageAction::RemoveReaction : MessageAction::React, code);
        return;
    }
    auto *owner = messageActionOwner(message.model(), dialog);
    if (!owner || (parent && owner != parent))
        return;
    auto *card = m_workspace.card();
    auto *history = owner == card ? card->messageList() : m_chatMessages;
    auto *palette = new ui::ReactionPalette(own, ui::rankedReactionChoices(reactionFrequency()), history);
    connect(palette, &QMenu::aboutToHide, palette, &QObject::deleteLater);
    connect(m_backend, &Backend::accountScopeChanged, palette, &QMenu::close);
    const auto resolve = messageActionTarget(message, dialog);
    connect(message.model(), &QAbstractItemModel::modelReset, palette, [palette, resolve] {
        QTimer::singleShot(0, palette, [palette, resolve] { if (!resolve().isValid()) palette->close(); });
    });
    palette->setOnChosen([this, resolve, dialog](const QString &selected) {
        actOnMessageReaction(resolve(), dialog, selected, {}, nullptr);
    });
    ui::showMessageMenuWindow(*palette, QRect(anchor, QSize(1, 1)));
}

void ChatPanel::addMessageActions(QMenu &menu, const QPersistentModelIndex &message,
                                   const QString &dialog, bool taskChat, const QString &href)
{
    const auto resolve = messageActionTarget(message, dialog);
    connect(m_backend, &Backend::accountScopeChanged, &menu, &QMenu::close);
    QVector<QUrl> links;
    const auto candidates = href.isEmpty() ? message.data(workspace::MessageLinks).toStringList() : QStringList{href};
    for (const auto &candidate : candidates) {
        const auto url = m_workspace.messageLinkDestination(candidate);
        if (!url.isEmpty() && !links.contains(url))
            links.append(url);
    }
    const auto copyLink = [this, resolve](QMenu *parent, const QString &label, const QUrl &url) {
        connect(parent->addAction(label), &QAction::triggered, this,
                [this, resolve, url] {
            const auto links = resolve().data(workspace::MessageLinks).toStringList();
            if (std::any_of(links.cbegin(), links.cend(), [this, &url](const QString &href) {
                return m_workspace.messageLinkDestination(href) == url;
            }))
                QGuiApplication::clipboard()->setText(url.toString(QUrl::FullyEncoded));
        });
    };
    if (links.size() == 1) {
        copyLink(&menu, QStringLiteral("Скопировать ссылку"), links.first());
    } else if (links.size() > 1) {
        auto *choices = menu.addMenu(QStringLiteral("Скопировать ссылку"));
        for (const auto &url : std::as_const(links)) {
            const auto label = url.toDisplayString().left(160).replace(QLatin1Char('&'), QStringLiteral("&&"));
            copyLink(choices, label, url);
        }
    }
    const auto id = message.data(workspace::ReceiptMessageId).toString();
    if (auto *owner = messageActionOwner(message.model(), dialog)) {
        auto *card = m_workspace.card();
        auto *list = owner == card ? card->messageList() : m_chatMessages;
        const auto *painter = static_cast<const workspace::RowPainter *>(list->itemDelegate());
        const auto photos = painter->photoOriginals(message);
        if (!photos.isEmpty()) {
            const auto label = QStringLiteral("Скачать оригинал");
            auto *choices = photos.size() > 1 ? menu.addMenu(label) : &menu;
            for (const auto &file : photos) {
                auto *download = choices->addAction(photos.size() == 1 ? label
                    : QString(file.name).replace(QLatin1Char('&'), QStringLiteral("&&")));
                connect(download, &QAction::triggered, this, [this, resolve, dialog, file] {
                    const auto current = resolve();
                    if (auto *parent = messageActionOwner(current.model(), dialog);
                        parent && workspace::RowPainter::hasOriginal(current, file))
                        m_workspace.files->saveMessageFile(file, parent);
                });
            }
        }
    }
    const auto portal = m_backend->portalOrigin();
    if (id.isEmpty() || dialog.isEmpty() || portal.host().isEmpty() || message.data(workspace::SystemMessage).toBool())
        return;

    connect(menu.addAction(QStringLiteral("Скопировать ссылку на сообщение")), &QAction::triggered, this,
            [portal, dialog, id, taskChat, resolve] {
        if (!resolve().isValid())
            return;
        auto link = portal;
        link.setPath(QStringLiteral("/online/"));
        QUrlQuery query;
        query.addQueryItem(taskChat ? QStringLiteral("IM_TASK") : QStringLiteral("IM_DIALOG"), dialog);
        query.addQueryItem(QStringLiteral("IM_MESSAGE"), id);
        link.setQuery(query);
        QGuiApplication::clipboard()->setText(link.toString(QUrl::FullyEncoded));
    });
    if (!m_backend->isDemo()) {
        connect(menu.addAction(QStringLiteral("Медиа, файлы и ссылки чата")), &QAction::triggered, this,
                [this, dialog, resolve] {
            if (auto *parent = messageActionOwner(resolve().model(), dialog))
                showChatAssets(dialog, parent);
        });
    }
    m_workspace.previews->addPublicLinkPreviewActions(menu, message, resolve);
    if (!writable() || m_backend->isDemo())
        return;

    const auto invoke = [this, dialog, id, resolve](MessageAction action, const QString &value = {}) {
        const auto current = resolve();
        if (writable() && current.isValid() && !current.data(workspace::SystemMessage).toBool())
            m_backend->changeMessage(dialog, id, action, value);
    };
    auto *reactions = menu.addMenu(QStringLiteral("Реакция"));
    const auto own = message.data(workspace::OwnMessageReactions).toStringList();
    const auto counts = message.data(workspace::MessageReactionCounts).toMap();
    const auto choices = ui::rankedReactionChoices(reactionFrequency());
    constexpr qsizetype quickReactionCount = 4;
    for (qsizetype i = 0; i < qMin(quickReactionCount, choices.size()); ++i) {
        const auto *reaction = choices.at(i);
        const auto code = QString::fromLatin1(reaction->code);
        const auto count = counts.value(code).toInt();
        const auto label = QString::fromUtf8(reaction->emoji) + QLatin1Char(' ') + QString::fromUtf8(reaction->caption);
        auto *action = reactions->addAction(count ? QStringLiteral("%1 (%2)").arg(label).arg(count) : label);
        action->setCheckable(true);
        action->setChecked(own.contains(code));
        connect(action, &QAction::triggered, this, [this, resolve, dialog, code] {
            actOnMessageReaction(resolve(), dialog, code, {}, nullptr);
        });
    }
    connect(reactions->addAction(QStringLiteral("Все реакции…")), &QAction::triggered, this,
            [this, resolve, dialog, reactions] {
        const auto anchor = reactions->pos();
        QTimer::singleShot(0, this, [this, resolve, dialog, anchor] {
            const auto message = resolve();
            if (auto *parent = messageActionOwner(message.model(), dialog))
                actOnMessageReaction(message, dialog, {}, anchor, parent);
        });
    });
    for (const auto &code : own) {
        if (!ui::findReaction(code)) {
            connect(reactions->addAction(QStringLiteral("Снять реакцию %1").arg(code)), &QAction::triggered,
                    this, [invoke, code] { invoke(MessageAction::RemoveReaction, code); });
        }
    }

    connect(menu.addAction(QStringLiteral("Переслать…")), &QAction::triggered, this, [this, resolve, dialog, id] {
        if (!writable() || !resolve().isValid())
            return;
        QStringList recipients;
        QHash<QString, QString> recipientIds;
        QSet<QString> seen;
        for (const auto &directory : m_chatDirectories) {
            for (const auto &chat : directory.recent + directory.found) {
                if (chat.id.isEmpty() || seen.contains(chat.id) || (chat.dismissed && !m_showDismissedChats))
                    continue;
                seen.insert(chat.id);
                const auto name = QStringLiteral("%1 · %2").arg(chat.title, chat.id);
                recipients.append(name);
                recipientIds.insert(name, chat.id);
            }
        }
        // open(), not getItem(): a dialog with its own event loop inside the menu activation let the menu,
        // which deletes itself once hidden, be deleted while QMenu was still on the stack (crash on return).
        auto *prompt = new QInputDialog(window());
        prompt->setAttribute(Qt::WA_DeleteOnClose);
        prompt->setObjectName(QStringLiteral("forwardMessageDialog"));
        prompt->setWindowTitle(QStringLiteral("Переслать сообщение"));
        prompt->setLabelText(QStringLiteral("Получатель или ID диалога"));
        prompt->setComboBoxEditable(true);
        prompt->setComboBoxItems(recipients);
        prompt->setTextValue(recipients.value(0));
        prompt->setOkButtonText(QStringLiteral("Переслать"));
        prompt->setCancelButtonText(QStringLiteral("Отмена"));
        connect(m_backend, &Backend::accountScopeChanged, prompt, &QDialog::reject);
        connect(prompt, &QInputDialog::textValueSelected, this,
                [this, resolve, dialog, id, recipientIds](const QString &value) {
            const auto choice = value.trimmed();
            if (!choice.isEmpty() && writable() && resolve().isValid())
                m_backend->forwardMessage(dialog, id, recipientIds.value(choice, choice));
        });
        prompt->open();
        // The suggested recipient is a choice to confirm, not text to overwrite: keep it unselected.
        if (auto *field = prompt->findChild<QComboBox *>(); field && field->lineEdit()) {
            field->lineEdit()->deselect();
            field->lineEdit()->end(false);
        }
    });

    if (!message.data(workspace::SystemMessage).toBool()) {
        connect(menu.addAction(QStringLiteral("Создать задачу из сообщения…")), &QAction::triggered, this,
                [this, resolve, dialog, id] {
            const auto message = resolve();
            if (!writable() || !m_workspace.sessionReady() || !message.isValid())
                return;
            auto *parent = messageActionOwner(message.model(), dialog);
            const auto name = QStringLiteral("createTaskFromMessageConfirm");
            if (!parent || parent->findChild<QMessageBox *>(name))
                return;
            auto preview = message.data(workspace::Detail).toString().simplified();
            if (preview.size() > 500)
                preview = preview.left(500) + QChar(0x2026);
            if (preview.isEmpty()) {
                const auto files = message.data(workspace::MessageFiles).value<QVector<MessageFile>>();
                preview = files.isEmpty() ? QStringLiteral("Сообщение №%1").arg(id)
                                          : files.first().name.simplified().left(500);
            }
            const auto author = message.data(workspace::MessageAuthor).toString().simplified().left(120);
            auto *confirm = new QMessageBox(parent);
            confirm->setObjectName(name);
            confirm->setAttribute(Qt::WA_DeleteOnClose);
            confirm->setWindowTitle(QStringLiteral("Задача из сообщения"));
            confirm->setTextFormat(Qt::PlainText);
            confirm->setText(author.isEmpty() ? preview : author + QLatin1Char('\n') + preview);
            confirm->setInformativeText(QStringLiteral("В этом чате появится запись со ссылкой на задачу."));
            auto *create = confirm->addButton(QStringLiteral("Создать задачу"), QMessageBox::AcceptRole);
            create->setAccessibleName(create->text());
            auto *cancel = confirm->addButton(QStringLiteral("Отмена"), QMessageBox::RejectRole);
            confirm->setDefaultButton(cancel);
            confirm->setEscapeButton(cancel);
            connect(m_backend, &Backend::accountScopeChanged, confirm, &QDialog::reject);
            connect(create, &QPushButton::clicked, confirm,
                    [this, parent, resolve, dialog, id] {
                const auto message = resolve();
                if (writable() && m_workspace.sessionReady() && messageActionOwner(message.model(), dialog) == parent &&
                    message.isValid() &&
                    message.data(workspace::ReceiptMessageId).toString() == id &&
                    !message.data(workspace::SystemMessage).toBool())
                    m_backend->changeMessage(dialog, id, MessageAction::CreateTask);
            });
            confirm->open();
        });
    }

    auto *pins = menu.addMenu(QStringLiteral("Закрепление"));
    connect(pins->addAction(QStringLiteral("Закрепить")), &QAction::triggered,
            this, [invoke] { invoke(MessageAction::Pin); });
    connect(pins->addAction(QStringLiteral("Открепить")), &QAction::triggered,
            this, [invoke] { invoke(MessageAction::Unpin); });
    auto *favorites = menu.addMenu(QStringLiteral("Избранное"));
    connect(favorites->addAction(QStringLiteral("Добавить в избранное")), &QAction::triggered,
            this, [invoke] { invoke(MessageAction::Favorite); });
    connect(favorites->addAction(QStringLiteral("Убрать из избранного")), &QAction::triggered,
            this, [invoke] { invoke(MessageAction::Unfavorite); });

    if (!editableMessage(message))
        return;
    connect(menu.addAction(QStringLiteral("Редактировать…")), &QAction::triggered,
            this, [this, resolve, dialog] { beginMessageEdit(resolve(), dialog); });
    connect(menu.addAction(QStringLiteral("Удалить…")), &QAction::triggered, this, [this, resolve, dialog, id] {
        const auto currentOwner = [this, resolve, dialog, id]() -> QWidget * {
            const auto message = resolve();
            if (!writable() || !m_workspace.sessionReady()
                || !message.isValid() || message.data(workspace::ReceiptMessageId).toString() != id
                || !message.data(workspace::Outgoing).toBool() || message.data(workspace::SystemMessage).toBool())
                return nullptr;
            return messageActionOwner(message.model(), dialog);
        };
        QTimer::singleShot(0, this, [this, currentOwner, dialog, id] {
            auto *owner = currentOwner();
            const auto name = QStringLiteral("messageDeleteConfirmation");
            if (!owner || owner->findChild<QMessageBox *>(name))
                return;
            auto *confirm = new QMessageBox(QMessageBox::Warning, QStringLiteral("Удалить сообщение"),
                QStringLiteral("Удалить это сообщение?"), QMessageBox::Yes | QMessageBox::Cancel, owner);
            confirm->setObjectName(name);
            confirm->setAttribute(Qt::WA_DeleteOnClose);
            confirm->setDefaultButton(QMessageBox::Cancel);
            confirm->setEscapeButton(QMessageBox::Cancel);
            confirm->button(QMessageBox::Yes)->setText(QStringLiteral("Удалить"));
            connect(m_backend, &Backend::accountScopeChanged, confirm, &QDialog::reject);
            connect(confirm, &QMessageBox::finished, this,
                    [this, owner = QPointer<QWidget>(owner), currentOwner, dialog, id](int result) {
                if (result == QMessageBox::Yes && owner && currentOwner() == owner)
                    m_backend->changeMessage(dialog, id, MessageAction::Delete);
            });
            confirm->open();
        });
    });
}

void ChatPanel::showChatAssets(const QString &scope, QWidget *parent)
{
    if (scope.isEmpty() || m_backend->isDemo())
        return;
    if (m_chatAssetsDialog) {
        if (m_chatAssetsDialog->property("dialog").toString() == scope) {
            m_chatAssetsDialog->raise();
            m_chatAssetsDialog->activateWindow();
            return;
        }
        m_chatAssetsDialog->close();
    }

    auto *dialog = new QDialog(parent);
    m_chatAssetsDialog = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(m_backend, &Backend::accountScopeChanged, dialog, &QDialog::reject);
    dialog->setProperty("dialog", scope);
    dialog->setWindowTitle(QStringLiteral("Вложения чата"));
    dialog->resize(620, 440);
    auto *layout = new QVBoxLayout(dialog);
    auto *tabs = new QTabWidget(dialog);
    tabs->setAccessibleName(QStringLiteral("Вложения чата"));
    layout->addWidget(tabs);

    struct Page {
        QListWidget *list = nullptr;
        QLabel *status = nullptr;
        QPushButton *more = nullptr;
        QVector<ChatAsset> rows;
        QSet<QString> seen;
        QString cursor;
        bool loaded = false;
        bool pending = false;
    };
    const auto pages = std::make_shared<std::array<Page, 3>>();
    constexpr qsizetype maxRows = 200;
    const auto labels = std::array{QStringLiteral("Медиа"), QStringLiteral("Файлы"), QStringLiteral("Ссылки")};
    const auto fetch = [this, pages, scope](int index) {
        auto &page = pages->at(size_t(index));
        if (page.pending || (page.loaded && page.cursor.isEmpty()))
            return;
        page.pending = true;
        page.more->setEnabled(false);
        page.status->setText(QStringLiteral("Загрузка…"));
        ui::setLoadingIndicator(page.status, true);
        m_backend->requestChatAssets(scope, ChatAssetKind(index), page.cursor);
    };
    for (int i = 0; i < int(labels.size()); ++i) {
        auto &page = pages->at(size_t(i));
        auto *tab = new QWidget(tabs);
        auto *content = new QVBoxLayout(tab);
        page.list = new QListWidget(tab);
        page.list->setAccessibleName(labels[size_t(i)]);
        content->addWidget(page.list, 1);
        page.status = new QLabel(tab);
        content->addWidget(page.status);
        page.more = new QPushButton(QStringLiteral("Загрузить ещё"), tab);
        content->addWidget(page.more, 0, Qt::AlignRight);
        page.more->hide();
        connect(page.more, &QPushButton::clicked, dialog, [fetch, i] { fetch(i); });
        connect(page.list, &QListWidget::itemActivated, dialog, [this, pages, dialog, i](const QListWidgetItem *item) {
            const auto &page = pages->at(size_t(i));
            const auto row = page.list->row(item);
            if (row < 0 || row >= page.rows.size())
                return;
            const auto &asset = page.rows.at(row);
            if (!asset.link.isEmpty())
                emit linkRequested(asset.link.toString(QUrl::FullyEncoded));
            else if (asset.file.isVideo && workspace::RowPainter::downloadable(asset.file)) {
                m_workspace.files->playMessageVideo(asset.file, dialog, [owner = QPointer<QDialog>(dialog)] {
                    return owner && owner->isVisible();
                });
            } else if (asset.file.isImage && (!asset.file.previewUrl.isEmpty() || !asset.file.downloadUrl.isEmpty())) {
                QVector<MessageFile> loaded;
                if (i == int(ChatAssetKind::Media)) {
                    for (const auto &candidate : page.rows)
                        if (candidate.link.isEmpty())
                            loaded.append(candidate.file);
                }
                m_workspace.files->openMessagePhoto(asset.file, dialog, loaded);
            } else
                m_workspace.files->saveMessageFile(asset.file, dialog);
        });
        tabs->addTab(tab, labels[size_t(i)]);
    }

    connect(m_backend, &Backend::chatAssetsLoaded, dialog,
            [pages, scope, maxRows](const QString &received, ChatAssetKind kind, const QString &cursor,
                                  const QVector<ChatAsset> &assets, const QString &next) {
        const auto index = int(kind);
        if (received != scope || index < 0 || index >= int(pages->size()))
            return;
        auto &page = pages->at(size_t(index));
        if (!page.pending || cursor != page.cursor)
            return;
        page.pending = false;
        page.loaded = true;
        for (const auto &asset : assets) {
            if (page.rows.size() >= maxRows)
                break;
            if (page.seen.contains(asset.id))
                continue;
            page.seen.insert(asset.id);
            page.rows.append(asset);
            auto *item = new QListWidgetItem(workspace::markupPlainText(asset.name).left(250), page.list);
            if (!asset.link.isEmpty())
                item->setToolTip(asset.link.toString(QUrl::FullyEncoded));
        }
        page.cursor = page.rows.size() < maxRows ? next : QString();
        page.status->setText(page.rows.isEmpty() && page.cursor.isEmpty() ? QStringLiteral("Список пуст") : QString());
        ui::setLoadingIndicator(page.status, false);
        page.more->setText(QStringLiteral("Загрузить ещё"));
        page.more->setVisible(!page.cursor.isEmpty());
        page.more->setEnabled(true);
    });
    connect(m_backend, &Backend::failed, dialog, [pages, scope](const QString &op, const QString &reason) {
        const auto [kind, ids, entry] = parseOperation(op);
        if (kind != OperationKind::ChatAssets || ids.value(0) != scope)
            return;
        for (int i = 0; i < int(pages->size()); ++i) {
            auto &page = pages->at(size_t(i));
            if (!page.pending || ids.value(1) != QString::number(i) || ids.value(2) != page.cursor)
                continue;
            page.pending = false;
            page.status->setText(reason);
            ui::setLoadingIndicator(page.status, false);
            page.more->setText(QStringLiteral("Повторить"));
            page.more->setEnabled(true);
            page.more->show();
        }
    });
    connect(tabs, &QTabWidget::currentChanged, dialog, [pages, fetch](int index) {
        if (index >= 0 && !pages->at(size_t(index)).loaded)
            fetch(index);
    });
    dialog->show();
    fetch(0);
}

QVariantMap ChatPanel::reactionFrequency() const
{
    const auto key = chatPreferenceKey(m_backend->settingsScope(), QLatin1String("reactionFrequency"));
    if (key.isEmpty())
        return {};
    auto settings = chatPreferences();
    settings.beginGroup(key);
    QVariantMap frequency;
    for (const auto &code : settings.childKeys()) {
        if (ui::findReaction(code))
            frequency.insert(code, settings.value(code));
    }
    return frequency;
}

void ChatPanel::incrementReactionFrequency(const QString &code)
{
    const auto key = chatPreferenceKey(m_backend->settingsScope(), QLatin1String("reactionFrequency"));
    if (key.isEmpty())
        return;
    auto settings = chatPreferences();
    settings.beginGroup(key);
    const auto count = settings.value(code).toULongLong();
    if (count < std::numeric_limits<qulonglong>::max())
        settings.setValue(code, count + 1);
}

} // namespace bx
