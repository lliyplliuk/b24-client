#include "ui/calendar/event_card.h"

#include "core/backend.h"
#include "ui/avatar_badge.h"
#include "ui/calendar/event_text.h"
#include "ui/navigator.h"
#include "ui/task_description_editor.h"
#include "ui/theme.h"
#include "ui/widget_role.h"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>

namespace bx::ui {

using namespace Qt::StringLiterals;

namespace {

bool isWebUrl(const QUrl &url)
{
    return url.isValid() && (url.scheme() == u"http"_s || url.scheme() == u"https"_s);
}

QPushButton *button(const QString &name, const QString &text, QWidget *parent)
{
    auto *result = new QPushButton(text, parent);
    result->setObjectName(name);
    return result;
}

} // namespace

EventCard::EventCard(const CalendarEvent &event, CalendarApi &api, const Navigator *navigator, Backend *backend,
                     QWidget *parent)
    : QDialog(parent), m_event(event), m_api(api), m_navigator(navigator), m_backend(backend)
{
    setObjectName(u"eventCard"_s);
    setWindowTitle(event.name);
    setMinimumWidth(420);
    m_opener = [](const QUrl &url) { QDesktopServices::openUrl(url); };
    connect(&m_api, &CalendarApi::actionFinished, this, [this](const QString &id, CalendarAction action) {
        if (id != m_request || action != CalendarAction::RespondToInvitation)
            return;
        m_event.myStatus = m_reply;
        m_state = Reply::Idle;
        m_request.clear();
        refreshResponse();
    });
    connect(&m_api, &CalendarApi::actionFailed, this,
            [this](const QString &id, CalendarAction action, const QString &detail) {
                if (id != m_request || action != CalendarAction::RespondToInvitation)
                    return;
                m_state = Reply::Failed;
                m_error = detail;
                m_request.clear();
                refreshResponse();
            });
    // The events changed (own action or someone else's): read the days of this event again; the
    // answer arrives in eventsLoaded like any view's read.
    connect(&m_api, &CalendarApi::eventsChanged, this, [this] {
        // A hidden card, a deleted one and one that already lost its event do not read again.
        if (m_deleted || m_stale || !isVisible())
            return;
        // Read the days the card shows; no wider window is assumed.
        CalendarRange range;
        range.from = m_event.start.date();
        range.to = std::max(m_event.lastDay(), m_event.start.date()).addDays(1);
        m_readRequest = m_api.requestEvents(range);
    });
    connect(&m_api, &CalendarApi::eventsLoaded, this,
            [this](const QString &id, const CalendarRange &range, const QVector<CalendarEvent> &events) {
                onEventsLoaded(id, range, events);
            });
    connect(&m_api, &CalendarApi::eventsRemoved, this, [this](const QStringList &keys) {
        if (m_deleted || !keys.contains(m_event.identityKey()))
            return;
        m_deleted = true;
        rebuild();
    });
    if (m_backend) {
        connect(m_backend, &Backend::personLoaded, this, [this](const Person &person) {
            if (person.id != m_event.organizerId || person.name.isEmpty())
                return;
            m_organizerName = person.name;
            if (m_organizerLabel)
                m_organizerLabel->setText(person.name);
        });
        connect(m_backend, &Backend::failed, this, [this](const QString &operation, const QString &) {
            if (!m_event.organizerId.isEmpty() && m_organizerName.isEmpty()
                && operation == operationKey(OperationKind::Person, m_event.organizerId)) {
                m_organizerName = m_event.organizerId; // no profile: the id is all there is
                if (m_organizerLabel)
                    m_organizerLabel->setText(m_organizerName);
            }
        });
    }
    build();
}

void EventCard::setLinkOpener(std::function<void(const QUrl &)> opener)
{
    m_opener = std::move(opener);
}

void EventCard::openLink(const QUrl &url)
{
    if (isWebUrl(url) && m_opener)
        m_opener(url);
}

QLabel *EventCard::textLabel(const QString &text, bool rich)
{
    auto *label = new QLabel(text, this);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    if (rich) {
        label->setTextFormat(Qt::RichText);
        label->setOpenExternalLinks(false);
        connect(label, &QLabel::linkActivated, this, [this](const QString &link) { openLink(QUrl(link)); });
    } else {
        label->setTextFormat(Qt::PlainText);
    }
    return label;
}

void EventCard::addRow(QVBoxLayout *layout, const QString &caption, QWidget *value)
{
    auto *title = new QLabel(caption, this);
    title->setStyleSheet(theme::expand(u"color: @muted@; font-size: 13px;"_s));
    layout->addWidget(title);
    layout->addWidget(value);
}

void EventCard::build()
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(m_scroll);
    rebuild();
}

void EventCard::onEventsLoaded(const QString &requestId, const CalendarRange &range,
                               const QVector<CalendarEvent> &events)
{
    if (m_deleted)
        return;
    const bool own = !requestId.isEmpty() && requestId == m_readRequest;
    const auto key = m_event.identityKey();
    for (const auto &fresh : events) {
        // The same occurrence of the same copy: the organizer's copy (another id) is not mine.
        if (fresh.identityKey() != key || fresh.id != m_event.id)
            continue;
        if (!(fresh == m_event) || m_stale) {
            m_stale = false;
            m_event = fresh;
            setWindowTitle(m_event.name);
            if (m_state == Reply::ChoosingScope)
                m_state = Reply::Idle;
            rebuild();
        }
        return;
    }
    // Missing from the re-read of its own days: moved or changed elsewhere, not necessarily deleted.
    if (own && !m_stale && range.isValid() && range.overlaps(m_event)) {
        m_stale = true;
        rebuild();
    }
}

void EventCard::rebuild()
{
    auto *body = new QWidget(m_scroll);
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(8);
    if (m_deleted) {
        auto *gone = textLabel(tr("Событие удалено"));
        gone->setObjectName(u"eventDeleted"_s);
        gone->setStyleSheet(theme::expand(u"color: @danger@; font-weight: 700;"_s));
        layout->addWidget(gone);
    }
    if (m_stale && !m_deleted) {
        auto *note = textLabel(tr("Событие изменено — откройте его заново из календаря"));
        note->setObjectName(u"eventStale"_s);
        note->setStyleSheet(theme::expand(u"color: @muted@; font-style: italic;"_s));
        layout->addWidget(note);
    }
    layout->addWidget(header());
    layout->addWidget(details());
    if (!m_event.attendees.isEmpty())
        layout->addWidget(participants());
    layout->addWidget(links());
    m_response = buildResponse();
    layout->addWidget(m_response);
    layout->addStretch(1);
    m_scroll->setWidget(body);
    refreshResponse();
    if (m_deleted) {
        for (auto *action : body->findChildren<QPushButton *>())
            action->setEnabled(false);
    }
}

QWidget *EventCard::header()
{
    auto *box = new QWidget(this);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    auto *title = textLabel(m_event.name);
    title->setObjectName(u"eventTitle"_s);
    title->setStyleSheet(theme::expand(u"color: @ink@; font-size: 20px; font-weight: 700;"_s));
    layout->addWidget(title);
    auto *when = textLabel(event_text::when(m_event));
    when->setObjectName(u"eventWhen"_s);
    layout->addWidget(when);
    if (m_event.recurrence.isRecurring()) {
        auto *repeat = textLabel(tr("Повторение: %1").arg(event_text::recurrence(m_event.recurrence, m_event.start.date())));
        repeat->setObjectName(u"eventRecurrence"_s);
        layout->addWidget(repeat);
    }
    QStringList marks;
    if (const auto importance = event_text::importance(m_event.importance); !importance.isEmpty())
        marks.append(importance);
    if (m_event.isPrivate)
        marks.append(tr("Личное"));
    if (!marks.isEmpty()) {
        auto *badge = new QLabel(marks.join(u" · "_s), this);
        badge->setObjectName(u"eventMarks"_s);
        theme::setRole(badge, theme::Role::Badge);
        badge->setAlignment(Qt::AlignCenter);
        badge->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        badge->setContentsMargins(8, 2, 8, 2);
        layout->addWidget(badge);
    }
    return box;
}

QWidget *EventCard::details()
{
    auto *box = new QWidget(this);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    if (!m_event.location.isEmpty()) {
        auto *place = textLabel(m_event.location);
        place->setObjectName(u"eventLocation"_s);
        addRow(layout, m_event.locationId.isEmpty() ? tr("Место") : tr("Переговорная"), place);
    }
    if (!m_event.organizerId.isEmpty()) {
        auto *organizer = textLabel(organizerName());
        organizer->setObjectName(u"eventOrganizer"_s);
        m_organizerLabel = organizer;
        addRow(layout, tr("Организатор"), organizer);
    }
    if (!m_event.description.trimmed().isEmpty()) {
        auto *description = new TaskDescriptionEditor(this);
        description->setObjectName(u"eventDescription"_s);
        description->setBbCode(m_event.description);
        description->setViewOnly();
        addRow(layout, tr("Описание"), description);
    }
    if (!m_event.reminders.isEmpty()) {
        QStringList items;
        for (const auto &reminder : m_event.reminders)
            items.append(event_text::reminder(reminder));
        auto *reminders = textLabel(items.join(u"; "_s));
        reminders->setObjectName(u"eventReminders"_s);
        addRow(layout, tr("Напоминания"), reminders);
    }
    return box;
}

QWidget *EventCard::participants()
{
    auto *box = new QWidget(this);
    box->setObjectName(u"eventAttendees"_s);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    for (const auto &group : event_text::groupAttendees(m_event.attendees)) {
        auto *title = new QLabel(u"%1 (%2)"_s.arg(group.title).arg(group.people.size()), box);
        title->setObjectName(u"eventAttendeeGroup"_s);
        title->setStyleSheet(theme::expand(u"color: @muted@; font-size: 13px; margin-top: 4px;"_s));
        layout->addWidget(title);
        for (const auto &person : group.people) {
            auto *row = new QWidget(box);
            row->setObjectName(u"eventAttendee"_s);
            auto *line = new QHBoxLayout(row);
            line->setContentsMargins(0, 0, 0, 0);
            line->setSpacing(8);
            auto *avatar = new AvatarBadge(row);
            avatar->setFixedSize(28, 28);
            avatar->setTitle(person.name.isEmpty() ? person.userId : person.name);
            line->addWidget(avatar);
            auto *name = new QLabel(person.name.isEmpty() ? person.userId : person.name, row);
            name->setTextFormat(Qt::PlainText);
            line->addWidget(name, 1);
            layout->addWidget(row);
        }
    }
    return box;
}

QWidget *EventCard::links()
{
    auto *box = new QWidget(this);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    if (!m_event.attachments.isEmpty()) {
        QStringList items;
        for (const auto &file : m_event.attachments) {
            const auto name = file.name.toHtmlEscaped();
            items.append(isWebUrl(file.url)
                             ? u"<a href=\"%1\">%2</a>"_s.arg(QString::fromUtf8(file.url.toEncoded()).toHtmlEscaped(), name)
                             : name);
        }
        auto *files = textLabel(items.join(u"<br>"_s), true);
        files->setObjectName(u"eventAttachments"_s);
        addRow(layout, tr("Вложения"), files);
    }
    auto *actions = new QHBoxLayout;
    actions->setContentsMargins(0, 0, 0, 0);
    if (isWebUrl(m_event.videoCallUrl)) {
        auto *join = button(u"eventJoin"_s, tr("Присоединиться"), this);
        connect(join, &QPushButton::clicked, this, [this] { openLink(m_event.videoCallUrl); });
        actions->addWidget(join);
    }
    if (m_navigator && !m_event.chatId.isEmpty()) {
        auto *chat = button(u"eventOpenChat"_s, tr("Открыть чат"), this);
        connect(chat, &QPushButton::clicked, this, [this] {
            NavTarget target;
            target.sectionId = u"chats"_s;
            target.entityType = u"chat"_s;
            target.entityId = m_event.chatId;
            Navigator::Context context;
            context.source = this;
            m_navigator->open(target, context);
        });
        actions->addWidget(chat);
    }
    if (m_event.canEdit && !m_deleted && !m_stale) {
        auto *edit = button(u"eventEdit"_s, tr("Изменить"), this);
        connect(edit, &QPushButton::clicked, this, [this] { emit editRequested(m_event); });
        actions->addWidget(edit);
    }
    actions->addStretch(1);
    layout->addLayout(actions);
    return box;
}

QString EventCard::organizerName()
{
    for (const auto &person : m_event.attendees) {
        if (person.userId == m_event.organizerId && !person.name.isEmpty())
            return person.name;
    }
    if (!m_organizerName.isEmpty())
        return m_organizerName;
    if (!m_backend)
        return m_event.organizerId;
    if (!m_organizerRequested) {
        m_organizerRequested = true;
        m_backend->requestPerson(m_event.organizerId);
    }
    return m_organizerName.isEmpty() ? tr("…") : m_organizerName;
}

QWidget *EventCard::buildResponse()
{
    auto *panel = new QWidget(this);
    panel->setObjectName(u"eventResponse"_s);
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 8, 0, 0);
    layout->setSpacing(6);
    return panel;
}

bool EventCard::canReply() const
{
    if (!m_event.isMeeting || m_deleted)
        return false;
    switch (m_event.myStatus) {
    case AttendeeStatus::Accepted:
    case AttendeeStatus::Declined:
    case AttendeeStatus::Pending:
        return true;
    default:
        return false; // the organizer and people who are not invited have nothing to answer
    }
}

void EventCard::refreshResponse()
{
    fillResponse();
    // The event changed elsewhere: the card cannot tell what an answer would apply to.
    if (m_stale) {
        for (auto *action : m_response->findChildren<QPushButton *>())
            action->setEnabled(false);
    }
}

void EventCard::fillResponse()
{
    auto *layout = m_response->layout();
    while (auto *item = layout->takeAt(0)) {
        if (auto *widget = item->widget()) {
            widget->setParent(nullptr);
            widget->deleteLater();
        }
        if (auto *inner = item->layout()) {
            while (auto *innerItem = inner->takeAt(0)) {
                if (auto *widget = innerItem->widget()) {
                    widget->setParent(nullptr);
                    widget->deleteLater();
                }
                delete innerItem;
            }
        }
        delete item;
    }
    if (!canReply()) {
        m_response->hide();
        return;
    }
    m_response->show();
    auto *box = static_cast<QVBoxLayout *>(layout);
    auto addStatus = [&](const QString &text, bool error) {
        auto *status = new QLabel(text, m_response);
        status->setObjectName(u"eventStatus"_s);
        status->setWordWrap(true);
        status->setTextFormat(Qt::PlainText);
        if (error)
            status->setStyleSheet(theme::expand(u"color: @danger@;"_s));
        box->addWidget(status);
    };
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    box->addLayout(row);

    if (m_state == Reply::Sending) {
        addStatus(tr("Отправляется…"), false);
        return;
    }
    if (m_state == Reply::ChoosingScope) {
        addStatus(tr("Событие повторяется. Ответить на:"), false);
        auto *thisOne = button(u"eventScopeThis"_s, tr("Только это"), m_response);
        auto *all = button(u"eventScopeAll"_s, tr("Все"), m_response);
        auto *cancel = button(u"eventScopeCancel"_s, tr("Отмена"), m_response);
        connect(thisOne, &QPushButton::clicked, this, [this] { send(RecurrenceScope::This); });
        connect(all, &QPushButton::clicked, this, [this] { send(RecurrenceScope::All); });
        connect(cancel, &QPushButton::clicked, this, [this] {
            m_state = Reply::Idle;
            refreshResponse();
        });
        row->addWidget(thisOne);
        row->addWidget(all);
        row->addWidget(cancel);
        row->addStretch(1);
        return;
    }
    if (m_state == Reply::Failed) {
        addStatus(m_error.isEmpty() ? tr("Не удалось отправить ответ") : m_error, true);
        auto *retry = button(u"eventRetry"_s, tr("Повторить"), m_response);
        connect(retry, &QPushButton::clicked, this, [this] { send(m_scope); });
        row->addWidget(retry);
    }
    struct Choice {
        const char *name;
        QString text;
        AttendeeStatus status;
    };
    const Choice choices[] = {{"eventAccept", tr("Принять"), AttendeeStatus::Accepted},
                              {"eventDecline", tr("Отклонить"), AttendeeStatus::Declined},
                              {"eventMaybe", tr("Возможно"), AttendeeStatus::Pending}};
    for (const auto &choice : choices) {
        auto *answer = button(QString::fromLatin1(choice.name), choice.text, m_response);
        // Q is both "maybe" and "no answer yet", so "Возможно" is always available.
        answer->setEnabled(choice.status == AttendeeStatus::Pending || choice.status != m_event.myStatus);
        connect(answer, &QPushButton::clicked, this, [this, status = choice.status] { chooseReply(status); });
        row->addWidget(answer);
    }
    row->addStretch(1);
}

void EventCard::chooseReply(AttendeeStatus reply)
{
    m_reply = reply;
    if (m_event.recurrence.isRecurring()) {
        m_state = Reply::ChoosingScope;
        refreshResponse();
        return;
    }
    send(RecurrenceScope::This);
}

void EventCard::send(RecurrenceScope scope)
{
    m_scope = scope;
    m_state = Reply::Sending;
    m_request = m_api.respondToInvitation(m_event, m_reply, scope);
    refreshResponse();
}

} // namespace bx::ui
