#include "ui/forward_dialog.h"

#include "core/backend.h"
#include "ui/avatar_painter.h"
#include "ui/glyph_button.h"
#include "ui/people_suggestions.h"
#include "ui/requisite_avatar.h"
#include "ui/task_dialog_controls.h"
#include "ui/theme.h"

#include <QDialogButtonBox>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPushButton>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace bx::ui {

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

    m_suggestions = new PeopleSuggestions(m_input, this);
    m_suggestions->setAccessibleName(QStringLiteral("Чаты для пересылки"));
    m_suggestions->setListAccessibleName(QStringLiteral("Чаты для пересылки"));
    m_suggestions->setMinimumWidth(280);
    // The rows of a chat: the avatar of the chat, its name and its kind under it.
    m_suggestions->setMentionRows(true);
    m_suggestions->attachToInput(m_input);
    m_suggestions->setAvatarIcon([this](const Person &person) { return chatIcon(person); });
    m_suggestions->setSearchHandler([this](const QString &id, const QString &query) { searchChats(id, query); });
    m_suggestions->setOnPicked([this](const Person &person) { updateTarget(person); });
    m_suggestions->setOnActivated([this](const Person &person) { acceptTarget(person.id); });
    m_suggestions->setOnRowChanged([this](int row) { updateTarget(m_suggestions->personAt(row)); });
    layout->addWidget(m_suggestions);

    auto *buttons = new QDialogButtonBox(this);
    m_forward = ui::button(QStringLiteral("Переслать"), QStringLiteral("Переслать сообщение"), buttons);
    buttons->addButton(m_forward, QDialogButtonBox::AcceptRole);
    buttons->addButton(ui::button(QStringLiteral("Отмена"), QStringLiteral("Отмена"), buttons),
                        QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] { acceptTarget(m_target); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    // The suggestions take the Escape of the field for themselves: the filter of the dialog is
    // installed after theirs, so it sees the key first and closes the window.
    m_input->installEventFilter(this);

    connect(m_input, &QLineEdit::returnPressed, this, [this] {
        // The field only searches by the name: the recipient is a chat chosen from the list.
        if (!m_target.isEmpty())
            acceptTarget(m_target);
    });

    if (m_backend) {
        connect(m_backend, &Backend::chatsFound, this, [this](const QString &query, const QVector<Chat> &chats) {
            // The answer of the portal comes with the query of the request: the spaces at the edges
            // of the input do not change it.
            if (query.trimmed() != m_query || m_request.isEmpty())
                return;
            QVector<Chat> merged = chats;
            for (const auto &chat : matchingChats(query)) {
                const auto known = std::any_of(merged.cbegin(), merged.cend(), [&chat](const Chat &row) {
                    return row.id == chat.id;
                });
                if (!known)
                    merged.append(chat);
            }
            showChats(merged);
        });
        // The photo of the avatar arrives after the request: the queue lets the shell store it first.
        connect(m_backend, &Backend::avatarLoaded, this,
                [this](const QUrl &, const QByteArray &) { refreshAvatars(); }, Qt::QueuedConnection);
    }

    // The recent chats: the rows of the list itself, without a request to the portal.
    QVector<Person> people;
    for (const auto &chat : m_chats) {
        if (chat.id.isEmpty() || chat.title.isEmpty())
            continue;
        m_known.insert(chat.id, chat);
        people.append(chatPerson(chat));
    }
    m_suggestions->setInitialPeople(people);

    // The window is not wider than the window of the owner, and the buttons stay visible.
    const auto owner = parentWidget();
    const int buttonsWidth = buttons->minimumSizeHint().width();
    const int wanted = qMax(layout->sizeHint().width(), buttonsWidth + 2 * layout->contentsMargins().left());
    const int limit = owner ? qMax(owner->width(), buttonsWidth) : wanted;
    setFixedWidth(qMin(wanted, limit));
    updateButtons();
}

QString ForwardDialog::target() const
{
    return m_target;
}

void ForwardDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    // The recent chats are the rows of the list while the field is empty.
    if (m_input->isVisible())
        m_suggestions->search({});
    else
        QTimer::singleShot(0, this, [this] { m_suggestions->search({}); });
    requestAvatars();
}

bool ForwardDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_input && event->type() == QEvent::KeyPress
        && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
        reject();
        return true;
    }
    return QDialog::eventFilter(watched, event);
}

void ForwardDialog::searchChats(const QString &request, const QString &query)
{
    m_request = request;
    // The query is kept in one form: the answer of the portal is compared with it in the same form.
    m_query = query.trimmed();
    const auto trimmed = m_query;
    if (trimmed.isEmpty()) {
        showChats(m_chats);
        return;
    }
    // The chats of the list whose name matches: the answer is here at once, the search of the
    // portal only adds the chats the client does not know.
    showChats(matchingChats(trimmed));
    if (m_backend)
        m_backend->searchChats(trimmed);
}

void ForwardDialog::showChats(const QVector<Chat> &chats)
{
    QVector<Person> people;
    for (const auto &chat : chats) {
        if (chat.id.isEmpty() || chat.title.isEmpty())
            continue;
        m_known.insert(chat.id, chat);
        people.append(chatPerson(chat));
    }
    m_suggestions->setResults(m_request, people);
    requestAvatars();
}

QVector<Chat> ForwardDialog::matchingChats(const QString &query) const
{
    const auto needle = query.trimmed();
    if (needle.isEmpty())
        return m_chats;
    QVector<Chat> result;
    for (const auto &chat : m_chats) {
        if (chat.title.contains(needle, Qt::CaseInsensitive))
            result.append(chat);
    }
    return result;
}

void ForwardDialog::acceptTarget(const QString &target)
{
    const auto trimmed = target.trimmed();
    if (trimmed.isEmpty())
        return;
    emit forwarded(trimmed);
    // accept() hides the window and leaves the tree of the shell: WA_DeleteOnClose deletes it.
    accept();
}

void ForwardDialog::updateTarget(const Person &person)
{
    m_target = person.id;
    updateButtons();
}

void ForwardDialog::updateButtons()
{
    if (m_forward)
        m_forward->setEnabled(!m_target.isEmpty());
}

void ForwardDialog::requestAvatars()
{
    if (!m_avatars.request)
        return;
    for (const auto &url : m_suggestions->visibleAvatarUrls())
        m_avatars.request(url);
}

void ForwardDialog::refreshAvatars()
{
    m_suggestions->refreshAvatars();
    requestAvatars();
}

QIcon ForwardDialog::chatIcon(const Person &person) const
{
    const auto chat = m_known.value(person.id);
    const auto kind = chat.kind == QLatin1String("im") ? workspace::AvatarKind::Person
                                                         : workspace::AvatarKind::Chat;
    return requisiteAvatarIcon(m_avatars.cached, person.name, person.avatarUrl, kind);
}

Person ForwardDialog::chatPerson(const Chat &chat)
{
    Person person;
    person.id = chat.id;
    person.name = chat.title;
    person.position = chatKind(chat);
    person.avatarUrl = chat.avatarUrl;
    return person;
}

QString ForwardDialog::chatKind(const Chat &chat)
{
    if (chat.kind == QLatin1String("im"))
        return chat.position.isEmpty() ? QStringLiteral("Личный чат") : chat.position;
    if (chat.kind == QLatin1String("openchat"))
        return QStringLiteral("Канал");
    if (chat.kind == QLatin1String("tasksTask"))
        return QStringLiteral("Задача");
    return QStringLiteral("Группа");
}

} // namespace bx::ui
