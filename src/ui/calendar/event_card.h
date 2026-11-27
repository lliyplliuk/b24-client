#pragma once

#include "core/calendar/calendar_api.h"

#include <QDialog>
#include <QPointer>

#include <functional>

class QLabel;
class QScrollArea;
class QVBoxLayout;

namespace bx {
class Backend;
}

namespace bx::ui {

class Navigator;

// Card of one calendar event: what it is, who is coming, and the answer to an invitation. It needs
// only the event and CalendarApi (no grid), so any view can open it. The answer to a recurring event
// asks "only this / all" inside the card; the buttons come back after an error, with a retry.
// «Удалить» (for whoever may change the event) asks inside the card too: a single event to confirm,
// a recurring one «только это / это и следующие / все» (RecurrenceScopeChoice); success closes the card.
class EventCard final : public QDialog {
    Q_OBJECT
public:
    // navigator may be null: then "Открыть чат" is not shown. backend (may be null) is the people
    // directory: an organizer who is not among the attendees is resolved through requestPerson.
    // The card follows its event by identityKey (a move keeps it): any eventsLoaded with it
    // refreshes the card; eventsRemoved with it means deleted; missing from the card's own re-read of
    // its days only adds a note (the event may have moved far away).
    EventCard(const CalendarEvent &event, CalendarApi &api, const Navigator *navigator, Backend *backend = nullptr,
              QWidget *parent = nullptr);

    // Opens a link in the browser; replaced in tests.
    void setLinkOpener(std::function<void(const QUrl &)> opener);
    const CalendarEvent &event() const { return m_event; }

signals:
    // «Изменить»: shown to whoever may change the event (CalendarEvent::canEdit: the organizer or the
    // calendar's owner, as the portal's permissions say), not on a deleted or stale card.
    void editRequested(const bx::CalendarEvent &event);

private:
    enum class Reply { Idle, ChoosingScope, Sending, Failed };
    enum class Removal { Idle, Confirming, Sending, Failed };

    void build();
    void rebuild();
    void onEventsLoaded(const QString &requestId, const CalendarRange &range, const QVector<CalendarEvent> &events);
    QString organizerName();
    QWidget *header();
    QWidget *details();
    QWidget *participants();
    QWidget *links();
    void addRow(QVBoxLayout *layout, const QString &caption, QWidget *value);
    QLabel *textLabel(const QString &text, bool rich = false);
    QWidget *buildResponse();
    void refreshResponse();
    void fillResponse();
    bool canReply() const;
    void chooseReply(AttendeeStatus reply);
    void send(RecurrenceScope scope);
    void fillRemoval();
    void remove(RecurrenceScope scope);
    void openLink(const QUrl &url);

    CalendarEvent m_event;
    CalendarApi &m_api;
    const Navigator *m_navigator;
    std::function<void(const QUrl &)> m_opener;
    Backend *m_backend;
    QScrollArea *m_scroll = nullptr;
    QPointer<QLabel> m_organizerLabel;
    QString m_organizerName;
    bool m_organizerRequested = false;
    bool m_deleted = false;
    bool m_stale = false;  // the event is not in a re-read of its days: moved or changed elsewhere
    QString m_readRequest; // the card's own re-read of the event's current days
    QWidget *m_response = nullptr;
    Reply m_state = Reply::Idle;
    AttendeeStatus m_reply = AttendeeStatus::Unknown;
    RecurrenceScope m_scope = RecurrenceScope::This;
    QString m_request;
    QString m_error;
    QWidget *m_removalBox = nullptr;
    Removal m_removal = Removal::Idle;
    QString m_removeRequest;
    QString m_removeError;
};

} // namespace bx::ui
