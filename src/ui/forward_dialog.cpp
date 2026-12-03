#include "ui/forward_dialog.h"

#include "core/backend.h"
#include "core/chat_categories.h"
#include "core/tunables.h"
#include "ui/avatar_painter.h"
#include "ui/choice_chips.h"
#include "ui/forward_row_delegate.h"
#include "ui/glyph_button.h"
#include "ui/requisite_avatar.h"
#include "ui/task_dialog_controls.h"
#include "ui/theme.h"

#include <QDialogButtonBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollBar>
#include <QShowEvent>
#include <QVBoxLayout>

namespace bx::ui {

namespace {

// The rows of the list that are visible at once: the window of the forwarded message shows
// about seven chats, like the window of the web portal.
constexpr int visibleRows = 7;

} // namespace

ForwardDialog::ForwardDialog(Backend *backend, const QVector<Chat> &chats, workspace::ViewerAvatars avatars,
                             QWidget *parent)
    : QDialog(parent), m_backend(backend), m_chats(chats), m_avatars(std::move(avatars))
{
    setWindowTitle(QStringLiteral("Переслать сообщение"));
    setObjectName(QStringLiteral("forwardMessageDialog"));
    setAttribute(Qt::WA_DeleteOnClose);
    setModal(true);
    setWindowModality(Qt::WindowModal);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 14, 14, 12);
    layout->setSpacing(10);

    m_input = new QLineEdit(this);
    m_input->setObjectName(QStringLiteral("forwardMessageSearch"));
    m_input->setAccessibleName(QStringLiteral("Поиск чата для пересылки"));
    m_input->setPlaceholderText(QStringLiteral("Название чата"));
    m_input->addAction(glyphIcon(Glyph::Search, theme::palette().muted, 16), QLineEdit::LeadingPosition);
    enableClearButton(m_input);
    layout->addWidget(m_input);

    // The filters of the kinds of the chats: one of them is chosen at a time.
    m_chips = new ChoiceChips(this);
    m_chips->setAccessibleName(QStringLiteral("Фильтры чатов"));
    const auto table = choices();
    QStringList labels;
    labels.reserve(table.size());
    for (const auto &choice : table)
        labels.append(choice.label);
    m_chips->setChoices(labels);
    layout->addWidget(m_chips);

    // The name of the chosen filter heads the list of the chats of that kind.
    m_section = new QLabel(this);
    m_section->setObjectName(QStringLiteral("forwardSectionTitle"));
    m_section->setAccessibleName(QStringLiteral("Заголовок списка чатов"));
    m_section->setTextFormat(Qt::PlainText);
    m_section->setStyleSheet(theme::expand(QStringLiteral("QLabel { color: @muted@; font-weight: 600; }")));
    layout->addWidget(m_section);

    // The list of the chats is in the window itself, not a popup of the field.
    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("forwardChatList"));
    m_list->setAccessibleName(QStringLiteral("Чаты для пересылки"));
    m_list->setFocusPolicy(Qt::StrongFocus);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setTextElideMode(Qt::ElideRight);
    m_list->setItemDelegate(new ForwardRowDelegate(m_list));
    layout->addWidget(m_list);

    m_empty = new QLabel(QStringLiteral("Ничего не найдено"), this);
    m_empty->setObjectName(QStringLiteral("forwardEmptyState"));
    m_empty->setAccessibleName(QStringLiteral("Ничего не найдено"));
    m_empty->setTextFormat(Qt::PlainText);
    m_empty->setStyleSheet(theme::expand(QStringLiteral("QLabel { color: @muted@; }")));
    m_empty->hide();
    layout->addWidget(m_empty);

    auto *buttons = new QDialogButtonBox(this);
    m_forward = ui::button(QStringLiteral("Переслать"), QStringLiteral("Переслать сообщение"), buttons);
    buttons->addButton(m_forward, QDialogButtonBox::AcceptRole);
    buttons->addButton(ui::button(QStringLiteral("Отмена"), QStringLiteral("Отмена"), buttons),
                        QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] { forwardMarked(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    // The Escape of the field and the Enter of the list close the window or forward the message.
    m_input->installEventFilter(this);
    m_list->installEventFilter(this);
    // The Enter on a chip forwards the message: the chip keeps the focus of the keyboard.
    for (int index = 0; index < m_chips->count(); ++index) {
        if (auto *chip = m_chips->chip(index))
            chip->installEventFilter(this);
    }

    connect(m_input, &QLineEdit::textEdited, this, [this](const QString &text) { searchChats(text); });
    connect(m_chips, &ChoiceChips::currentChanged, this, [this](int index) {
        const auto table = choices();
        if (index < 0 || index >= table.size())
            return;
        m_filter = table.at(index).filter;
        showRows();
    });
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (item)
            toggleMark(item->data(ForwardRowIdRole).toString());
    });
    // Typing searches the portal after the last keystroke; the field waits a moment.
    m_searchTimer.setSingleShot(true);
    m_searchTimer.setInterval(tunables::kSearchDebounceMs);
    connect(&m_searchTimer, &QTimer::timeout, this, [this] {
        if (m_backend && !m_query.isEmpty())
            m_backend->searchChats(m_query);
    });

    if (m_backend) {
        connect(m_backend, &Backend::chatsFound, this, [this](const QString &query, const QVector<Chat> &chats) {
            // The answer of the portal comes with the query of the request: the spaces at the edges
            // of the input do not change it.
            if (query.trimmed() != m_query)
                return;
            m_found.clear();
            for (const auto &chat : chats) {
                if (chat.id.isEmpty())
                    continue;
                m_found.append(chat);
            }
            showRows();
        });
        // The photo of the avatar arrives after the request: the queue lets the shell store it first.
        connect(m_backend, &Backend::avatarLoaded, this,
                [this](const QUrl &, const QByteArray &) { refreshAvatars(); }, Qt::QueuedConnection);
    }

    // The window is not wider than the window of the owner, and the buttons stay visible.
    // The row of the filters counts too: the labels of the filters are never cut.
    const auto owner = parentWidget();
    const int buttonsWidth = buttons->minimumSizeHint().width();
    const int chipsWidth = m_chips->sizeHint().width();
    const int margins = 2 * layout->contentsMargins().left();
    const int content = qMax(buttonsWidth, chipsWidth) + margins;
    const int wanted = qMax(420, content);
    // The narrow window of the owner never squeezes the buttons or the filters of the window.
    const int limit = owner ? qMax(owner->width(), content) : wanted;
    setFixedWidth(qMin(wanted, limit));

    showRows();
    updateButtons();
}

QStringList ForwardDialog::targets() const
{
    return m_marked;
}

void ForwardDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    showRows();
    requestAvatars();
}

bool ForwardDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape) {
            reject();
            return true;
        }
        // The Space on a row of the list marks the chat of the row.
        if (watched == m_list && key->key() == Qt::Key_Space) {
            if (auto *item = m_list->currentItem())
                toggleMark(item->data(ForwardRowIdRole).toString());
            return true;
        }
        if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
            // The Enter is the button of the forward everywhere: in the field, in the list and on
            // a chip. The key never reaches the chip itself: the chip would take it as a click.
            forwardMarked();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void ForwardDialog::searchChats(const QString &query)
{
    // The query is kept in one form: the answer of the portal is compared with it in the same form.
    m_query = query.trimmed();
    // The answer of the portal belongs to its query: a new query drops the old one.
    m_found.clear();
    showRows();
    m_searchTimer.start();
}

void ForwardDialog::showRows()
{
    if (!m_section || !m_list)
        return;
    m_section->setText(m_chips ? m_chips->currentText() : QString());
    // The chats of the shell and the chats the portal found: the filter of the kind and the
    // search by the name work together.
    QVector<Chat> rows;
    QSet<QString> seen;
    const auto append = [&](const Chat &chat, bool byName) {
        if (chat.id.isEmpty() || chat.title.isEmpty() || seen.contains(chat.id))
            return;
        // The chats of the shell are filtered by the name of the search; the chats the portal
        // found are the answer of the portal to that search and stay as they came.
        if (byName && !m_query.isEmpty() && !chat.title.contains(m_query, Qt::CaseInsensitive))
            return;
        if (!matchesFilter(chat))
            return;
        seen.insert(chat.id);
        m_known.insert(chat.id, chat);
        rows.append(chat);
    };
    for (const auto &chat : m_chats)
        append(chat, true);
    for (const auto &chat : m_found)
        append(chat, false);

    m_list->clear();
    for (const auto &chat : rows) {
        auto *item = new QListWidgetItem(chat.title, m_list);
        item->setData(ForwardRowIdRole, chat.id);
        item->setData(ForwardRowTypeRole, chatType(chat));
        item->setData(ForwardRowMarkRole, m_marked.contains(chat.id));
        item->setData(Qt::AccessibleTextRole, QStringLiteral("%1 · %2").arg(chat.title, chatType(chat)));
        item->setIcon(chatIcon(chat));
    }
    m_empty->setVisible(rows.isEmpty());
    m_list->setVisible(!rows.isEmpty());
    // The list shows about seven rows; the rest of the chats are under the scroll.
    m_list->setFixedHeight(visibleRows * ForwardRowDelegate::RowHeight + 4);
    requestAvatars();
    updateButtons();
}

bool ForwardDialog::matchesFilter(const Chat &chat) const
{
    const auto category = chatCategory(chat);
    switch (m_filter) {
    case Filter::All: return true;
    case Filter::Chats: return category == ChatCategory::Chat;
    case Filter::TaskChats: return category == ChatCategory::TaskChat;
    case Filter::Projects: return category == ChatCategory::ProjectChat;
    case Filter::Channels: return category == ChatCategory::ChannelChat;
    }
    return true;
}

void ForwardDialog::toggleMark(const QString &id)
{
    if (id.isEmpty())
        return;
    if (m_marked.contains(id))
        m_marked.removeAll(id);
    else
        m_marked.append(id);
    // The mark of a chat stays when the filter or the search changes: the row is repainted with it.
    for (int row = 0; row < m_list->count(); ++row) {
        auto *item = m_list->item(row);
        if (item->data(ForwardRowIdRole).toString() == id)
            item->setData(ForwardRowMarkRole, m_marked.contains(id));
    }
    m_list->viewport()->update();
    updateButtons();
}

void ForwardDialog::forwardMarked()
{
    if (m_marked.isEmpty())
        return;
    // The message goes to every marked chat: the signal comes once per recipient.
    const auto marked = m_marked;
    m_marked.clear();
    for (const auto &id : marked)
        emit forwarded(id);
    accept();
}

void ForwardDialog::updateButtons()
{
    if (m_forward)
        m_forward->setEnabled(!m_marked.isEmpty());
}

void ForwardDialog::requestAvatars()
{
    if (!m_avatars.request)
        return;
    for (const auto &url : visibleAvatarUrls())
        m_avatars.request(url);
}

QList<QUrl> ForwardDialog::visibleAvatarUrls() const
{
    QList<QUrl> urls;
    if (!m_list || !m_list->isVisible())
        return urls;
    const auto visible = m_list->viewport()->rect();
    for (int row = 0; row < m_list->count(); ++row) {
        const auto *item = m_list->item(row);
        const auto chat = m_known.value(item->data(ForwardRowIdRole).toString());
        if (!chat.avatarUrl.isEmpty() && visible.intersects(m_list->visualItemRect(item)))
            urls.append(chat.avatarUrl);
    }
    return urls;
}

void ForwardDialog::refreshAvatars()
{
    if (!m_list)
        return;
    for (int row = 0; row < m_list->count(); ++row) {
        auto *item = m_list->item(row);
        const auto chat = m_known.value(item->data(ForwardRowIdRole).toString());
        if (!chat.id.isEmpty())
            item->setIcon(chatIcon(chat));
    }
    m_list->viewport()->update();
    requestAvatars();
}

QIcon ForwardDialog::chatIcon(const Chat &chat) const
{
    const auto kind = chat.kind == QLatin1String("im") ? workspace::AvatarKind::Person
                                                       : workspace::AvatarKind::Chat;
    // The avatar of the row is a round one, bigger than the icon of a list of the shell.
    return requisiteAvatarIcon(m_avatars.cached, chat.title, chat.avatarUrl, kind, {}, {}, {},
                               ForwardRowDelegate::AvatarSide);
}

QString ForwardDialog::chatType(const Chat &chat)
{
    switch (chatCategory(chat)) {
    case ChatCategory::TaskChat: return QStringLiteral("Чат задачи");
    case ChatCategory::ProjectChat: return QStringLiteral("Проект");
    case ChatCategory::ChannelChat: return QStringLiteral("Канал");
    case ChatCategory::Chat: break;
    }
    return isPersonalChat(chat) ? QStringLiteral("Пользователь") : QStringLiteral("Групповой чат");
}

QVector<ForwardDialog::Choice> ForwardDialog::choices()
{
    // The order of the chips and the kinds of the chats are one table: the index of a chip and
    // the filter of that chip never drift apart.
    return {
        {QStringLiteral("Все"), Filter::All},
        {QStringLiteral("Чаты"), Filter::Chats},
        {QStringLiteral("Чаты задач"), Filter::TaskChats},
        {QStringLiteral("Проекты"), Filter::Projects},
        {QStringLiteral("Каналы"), Filter::Channels},
    };
}

} // namespace bx::ui
