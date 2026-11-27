#pragma once

#include "cloud/cloud_module.h"
#include "cloud/portal_http.h"
#include "core/calendar/calendar_api.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QTime>
#include <QVector>

#include <functional>

class QNetworkReply;

namespace bx {

class CloudModuleHost;
struct PullEvent;

// Calendar on the portal through the web ajax actions calendar.api.* (calendar-live.md): calendars
// (getSectionList), events by month (loadEntries; month_to is exclusive), create and edit (editEntry),
// delete (deleteCalendarEntry, excludeRecursionDate, changeRecurciveEntryUntil), answers to
// invitations (setMeetingStatus) and the invitation counter (updateCounters). Pull events of the
// module "calendar" make the views read again; echoes of own changes (requestUid) are dropped.
// The module is its own domain API, so the section talks to it directly.
class CloudCalendar final : public CalendarApi, public CloudModule {
    Q_OBJECT
public:
    explicit CloudCalendar(CloudModuleHost &host);
    ~CloudCalendar() override;

    QString requestCalendars() override;
    QString requestEvents(const CalendarRange &range) override;
    QString respondToInvitation(const CalendarEvent &event, AttendeeStatus reply, RecurrenceScope scope) override;
    QString createEvent(const CalendarEvent &draft) override;
    QString updateEvent(const CalendarEvent &occurrence, const CalendarEvent &changed, RecurrenceScope scope) override;
    QString deleteEvent(const CalendarEvent &occurrence, RecurrenceScope scope) override;
    QString moveEvent(const CalendarEvent &occurrence, const QDateTime &start, const QDateTime &end,
                      RecurrenceScope scope) override;
    QString setCalendarVisible(const QString &calendarId, bool visible) override;
    QString trackUserCalendars(const QString &userId) override;
    QString untrackCalendar(const QString &calendarId) override;
    QString createCalendar(const QString &name, const QString &color) override;
    QString updateCalendar(const QString &calendarId, const QString &name, const QString &color) override;
    QString deleteCalendar(const QString &calendarId) override;

    // Invitations waiting for an answer (updateCounters -> counters.invitation.value). The answer comes
    // with invitationCountChanged; setMeetingStatus and pull update_user_counters update it as well, and an
    // account change resets it to 0 (with the signal, so the badge clears).
    void requestInvitationCount() override;
    int invitationCount() const override { return m_invitations; }

    // Free/busy through calendar.api.calendarajax.updatePlanner (research §1 #10, not checked on the
    // portal yet), with the working day of calendar.settings.get read once per account.
    QString requestBusy(const CalendarBusyQuery &query) override;
    // A group chat ("chat<N>"): session REST im.chat.calendar.prepare (research §1 #18, not checked on
    // the portal yet). A private dialog (a user id): that person, without a chat link.
    QString prepareChatMeeting(const QString &dialogId) override;

    QLatin1String moduleId() const override { return id; }
    DomainApi *api() override { return this; }
    void reset() override;
    void registerOperations(OperationCatalog &catalog) override;
    void registerPull(PullRouter &router) override;

private:
    using Fields = PortalHttp::Fields;
    using DataHandler = std::function<void(const QJsonValue &data)>;
    // An occurrence the views have seen: what a later deletion must report as removed.
    struct KnownOccurrence {
        QString identityKey;
        QDateTime start;
        QString sectionId;
    };

    // Runs then(me) once the current user id is known; failure gets the reason for the user.
    void withMe(const QString &operation, std::function<void(const QString &me)> then,
                std::function<void(const QString &detail)> failure);
    void fetchSections(std::function<void()> done, std::function<void(const QString &detail)> failure);
    void loadEntries(const QString &request, const CalendarRange &range);
    // A change through PortalHttp::ajax (no repeats); done receives the ajax data.
    void change(const QString &request, CalendarAction action, const QString &portalAction, Fields fields,
                DataHandler done);
    // editEntry through rawRequest: the refusal codes (edit_entry_user_busy…) are read from errors[].code.
    void saveEntry(const QString &request, CalendarAction action, Fields fields);
    QString submitEntry(CalendarAction action, const CalendarEvent *occurrence, const CalendarEvent &changed,
                        RecurrenceScope scope);
    void setTracking(const QString &request, CalendarAction action, const QStringList &sections);
    // After an own change of events: views read again, then the action is reported.
    void finishEvents(const QString &request, CalendarAction action, const QStringList &removed = {});
    void finishCalendars(const QString &request, CalendarAction action, bool withEvents = false);
    void failLoad(const QString &request, const QString &detail);
    void failAction(const QString &request, CalendarAction action, const QString &detail);
    void remember(const QVector<CalendarEvent> &events);
    // Identity keys of the remembered occurrences of the event's series that scope reaches.
    QStringList removalKeys(const CalendarEvent &occurrence, RecurrenceScope scope) const;
    QStringList sectionKeys(const QString &sectionId) const;
    void forgetKeys(const QStringList &keys);
    qint64 nextRequestUid();
    bool isOwnEcho(const QJsonObject &params) const;
    void applyCounters(const QJsonValue &data);
    // Runs then() once the working day is known (or known to be unknown): calendar.settings.get, once.
    void withWorkDay(std::function<void()> then);
    void loadPlanner(const QString &request, const CalendarBusyQuery &query);
    void handlePull(const PullEvent &event);
    const CalendarSection *section(const QString &calendarId) const;

    CloudModuleHost &m_host;
    quint64 m_revision = 0;
    QString m_me;
    QVector<CalendarSection> m_sections;
    bool m_sectionsLoaded = false;
    QStringList m_superposed;  // displayed superposed sections (SUPERPOSED), as setTrackingSections takes them
    QSet<QString> m_hidden;    // hidden calendars of this session (the portal option is not known yet)
    QSet<qint64> m_ownRequests;  // requestUid of own changes: their pull echoes are dropped
    QHash<QString, QVector<KnownOccurrence>> m_known;  // by series id
    QList<QPointer<QNetworkReply>> m_rawReplies;
    int m_invitations = 0;
    bool m_workDayKnown = false; // calendar.settings.get answered (even without a working day)
    QTime m_workDayStart;        // invalid — the portal did not say
    QTime m_workDayEnd;
    QVector<std::function<void()>> m_workDayWaiters;
};

} // namespace bx
