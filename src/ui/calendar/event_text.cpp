#include "ui/calendar/event_text.h"

#include <QCoreApplication>
#include <QLocale>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace bx::ui::event_text {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("bx::ui::event_text", text);
}

const QLocale &russian()
{
    static const QLocale locale(QLocale::Russian);
    return locale;
}

// 1 минута, 2 минуты, 5 минут.
QString plural(int n, const QString &one, const QString &few, const QString &many)
{
    const int mod100 = n % 100;
    const int mod10 = n % 10;
    if (mod10 == 1 && mod100 != 11)
        return one;
    if (mod10 >= 2 && mod10 <= 4 && (mod100 < 12 || mod100 > 14))
        return few;
    return many;
}

QString count(int n, const QString &one, const QString &few, const QString &many)
{
    return QStringLiteral("%1 %2").arg(n).arg(plural(n, one, few, many));
}

enum Gender { Masculine, Feminine, Neuter };

struct DayWords {
    const char *nominative;
    Gender gender;
    const char *accusative;
    const char *plural; // "по <plural>"
};

DayWords dayWords(Qt::DayOfWeek day)
{
    switch (day) {
    case Qt::Monday: return {"понедельник", Masculine, "понедельник", "понедельникам"};
    case Qt::Tuesday: return {"вторник", Masculine, "вторник", "вторникам"};
    case Qt::Wednesday: return {"среда", Feminine, "среду", "средам"};
    case Qt::Thursday: return {"четверг", Masculine, "четверг", "четвергам"};
    case Qt::Friday: return {"пятница", Feminine, "пятницу", "пятницам"};
    case Qt::Saturday: return {"суббота", Feminine, "субботу", "субботам"};
    default: return {"воскресенье", Neuter, "воскресенье", "воскресеньям"};
    }
}

// "каждый второй", "каждую вторую", "каждое второе".
QString everyNth(Gender gender, int n)
{
    static const char *const masculine[] = {"", "", "второй", "третий", "четвёртый", "пятый", "шестой", "седьмой",
                                            "восьмой", "девятый", "десятый"};
    static const char *const feminine[] = {"", "", "вторую", "третью", "четвёртую", "пятую", "шестую", "седьмую",
                                           "восьмую", "девятую", "десятую"};
    static const char *const neuter[] = {"", "", "второе", "третье", "четвёртое", "пятое", "шестое", "седьмое",
                                         "восьмое", "девятое", "десятое"};
    const QString every = gender == Masculine ? tr("каждый") : gender == Feminine ? tr("каждую") : tr("каждое");
    if (n <= 1)
        return every;
    if (n > 10)
        return QString();
    const char *const *table = gender == Masculine ? masculine : gender == Feminine ? feminine : neuter;
    return every + QLatin1Char(' ') + QString::fromUtf8(table[n]);
}

QString joinList(const QStringList &items)
{
    if (items.size() < 2)
        return items.value(0);
    return items.mid(0, items.size() - 1).join(QStringLiteral(", ")) + tr(" и ") + items.last();
}

// "первый", "первую", "первое"… up to 10; empty beyond.
QString ordinalWord(Gender gender, int n)
{
    static const char *const masculine[] = {"", "первый", "второй", "третий", "четвёртый", "пятый", "шестой",
                                            "седьмой", "восьмой", "девятый", "десятый"};
    static const char *const feminine[] = {"", "первую", "вторую", "третью", "четвёртую", "пятую", "шестую",
                                           "седьмую", "восьмую", "девятую", "десятую"};
    static const char *const neuter[] = {"", "первое", "второе", "третье", "четвёртое", "пятое", "шестое",
                                         "седьмое", "восьмое", "девятое", "десятое"};
    if (n < 1 || n > 10)
        return {};
    return QString::fromUtf8((gender == Masculine ? masculine : gender == Feminine ? feminine : neuter)[n]);
}

// "в первый понедельник месяца", "во вторую среду месяца", "в последнюю пятницу месяца",
// "в предпоследний вторник месяца"; further from the end: "в третий с конца понедельник месяца".
QString ordinalDay(int ordinal, Qt::DayOfWeek day)
{
    const auto words = dayWords(day);
    const QString name = QString::fromUtf8(words.accusative);
    QString nth;
    if (ordinal == -1)
        nth = words.gender == Feminine ? tr("последнюю") : words.gender == Neuter ? tr("последнее") : tr("последний");
    else if (ordinal == -2)
        nth = words.gender == Feminine ? tr("предпоследнюю")
              : words.gender == Neuter ? tr("предпоследнее")
                                       : tr("предпоследний");
    else if (ordinal < -2)
        nth = tr("%1 с конца").arg(ordinalWord(words.gender, -ordinal));
    else
        nth = ordinalWord(words.gender, ordinal);
    if (nth.isEmpty())
        nth = QString::number(std::abs(ordinal)) + tr("-й");
    const QString preposition = nth.startsWith(u'в') ? tr("во") : tr("в");
    return QStringLiteral("%1 %2 %3 %4").arg(preposition, nth, name, tr("месяца"));
}

QString weekdaysText(QVector<WeekdayOccurrence> days, int interval)
{
    std::sort(days.begin(), days.end(), [](const auto &a, const auto &b) { return a.day < b.day; });
    QSet<int> set;
    for (const auto &d : days)
        set.insert(d.day);
    if (interval == 1 && set == QSet<int>{1, 2, 3, 4, 5})
        return tr("по будням");
    if (interval == 1 && set == QSet<int>{6, 7})
        return tr("по выходным");
    if (interval == 1 && days.size() == 1) {
        const auto words = dayWords(days.first().day);
        return everyNth(words.gender, 1) + QLatin1Char(' ') + QString::fromUtf8(words.accusative);
    }
    if (days.size() == 1) {
        const auto words = dayWords(days.first().day);
        const auto nth = everyNth(words.gender, interval);
        if (!nth.isEmpty())
            return nth + QLatin1Char(' ') + QString::fromUtf8(words.accusative);
    }
    QStringList names;
    for (const auto &d : days)
        names.append(QString::fromUtf8(dayWords(d.day).plural));
    const auto list = tr("по ") + joinList(names);
    if (interval == 1)
        return list;
    return tr("каждые %1, %2").arg(count(interval, tr("неделю"), tr("недели"), tr("недель")), list);
}

QString frequencyText(const RecurrenceRule &rule)
{
    const int n = std::max(1, rule.interval);
    switch (rule.frequency) {
    case RecurrenceFrequency::Daily:
        return n == 1 ? tr("каждый день") : tr("каждые %1").arg(count(n, tr("день"), tr("дня"), tr("дней")));
    case RecurrenceFrequency::Weekly:
        if (!rule.byDay.isEmpty())
            return weekdaysText(rule.byDay, n);
        return n == 1 ? tr("каждую неделю") : tr("каждые %1").arg(count(n, tr("неделю"), tr("недели"), tr("недель")));
    case RecurrenceFrequency::Monthly: {
        QString base = n == 1 ? tr("каждый месяц") : tr("каждые %1").arg(count(n, tr("месяц"), tr("месяца"), tr("месяцев")));
        if (rule.byDay.size() == 1 && rule.byDay.first().ordinal != 0 && n == 1)
            return ordinalDay(rule.byDay.first().ordinal, rule.byDay.first().day);
        if (rule.byDay.size() == 1 && rule.byDay.first().ordinal != 0)
            return base + QStringLiteral(", ") + ordinalDay(rule.byDay.first().ordinal, rule.byDay.first().day);
        if (rule.byMonthDay.size() == 1 && rule.byMonthDay.first() > 0)
            return base + tr(", %1 числа").arg(rule.byMonthDay.first());
        return base;
    }
    case RecurrenceFrequency::Yearly:
        return n == 1 ? tr("каждый год") : tr("каждые %1").arg(count(n, tr("год"), tr("года"), tr("лет")));
    case RecurrenceFrequency::None:
        break;
    }
    return {};
}

QString dayText(const QDate &date)
{
    return russian().toString(date, QStringLiteral("d MMMM yyyy"));
}

} // namespace

QString recurrence(const RecurrenceRule &rule, const QDate &reference, const QTimeZone &local)
{
    if (!rule.isRecurring())
        return {};
    QString text = frequencyText(rule);
    if (rule.until.isValid()) {
        const auto date = (local.isValid() ? rule.until.toTimeZone(local) : rule.until).date();
        const bool sameYear = reference.isValid() && date.year() == reference.year();
        text += tr(" до ") + date.toString(sameYear ? QStringLiteral("dd.MM") : QStringLiteral("dd.MM.yyyy"));
    } else if (rule.count > 0) {
        text += QStringLiteral(", ") + count(rule.count, tr("раз"), tr("раза"), tr("раз"));
    }
    return text;
}

namespace {

struct Shown {
    QDateTime time;
    QString suffix; // " (Europe/Moscow)" when the event's zone differs from the viewer's
};

// The moment in the viewer's zone; an empty or unknown event zone leaves the QDateTime as it is.
Shown shown(const QDateTime &moment, const QString &zone, const QTimeZone &local)
{
    const QTimeZone tz(zone.toUtf8());
    if (zone.isEmpty() || !tz.isValid() || !local.isValid() || !moment.isValid())
        return {moment, {}};
    const bool differs = tz.offsetFromUtc(moment) != local.offsetFromUtc(moment);
    return {moment.toTimeZone(local), differs ? QStringLiteral(" (%1)").arg(zone) : QString()};
}

} // namespace

QString when(const CalendarEvent &event, const QTimeZone &local)
{
    if (event.allDay) {
        const auto first = event.start.date();
        const auto last = event.lastDay();
        if (!last.isValid() || last <= first)
            return dayText(first) + tr(", весь день");
        return dayText(first) + QStringLiteral(" – ") + dayText(last) + tr(", весь день");
    }
    const auto start = shown(event.start, event.timeZone, local);
    const auto end = shown(event.end, event.endTimeZone.isEmpty() ? event.timeZone : event.endTimeZone, local);
    const auto clock = QStringLiteral("HH:mm");
    if (!end.time.isValid() || end.time == start.time)
        return dayText(start.time.date()) + QStringLiteral(", ") + start.time.toString(clock) + start.suffix;
    if (start.time.date() == end.time.date()
        || (end.time.time() == QTime(0, 0) && start.time.date().addDays(1) == end.time.date()))
        return dayText(start.time.date()) + QStringLiteral(", ") + start.time.toString(clock) + QStringLiteral("–")
               + end.time.toString(clock) + start.suffix;
    return dayText(start.time.date()) + QStringLiteral(", ") + start.time.toString(clock)
           + (start.suffix == end.suffix ? QString() : start.suffix) + QStringLiteral(" – ")
           + dayText(end.time.date()) + QStringLiteral(", ") + end.time.toString(clock) + end.suffix;
}

QString reminder(const CalendarReminder &r)
{
    switch (r.kind) {
    case CalendarReminder::Kind::Minutes:
        return r.count == 0 ? tr("в момент начала")
                            : tr("за %1").arg(count(r.count, tr("минуту"), tr("минуты"), tr("минут")));
    case CalendarReminder::Kind::Hours:
        return tr("за %1").arg(count(r.count, tr("час"), tr("часа"), tr("часов")));
    case CalendarReminder::Kind::Days:
        return tr("за %1").arg(count(r.count, tr("день"), tr("дня"), tr("дней")));
    case CalendarReminder::Kind::DayBefore:
        return tr("накануне в %1").arg(r.time.toString(QStringLiteral("HH:mm")));
    case CalendarReminder::Kind::AtDate:
        return r.moment.toString(QStringLiteral("dd.MM.yyyy HH:mm"));
    }
    return {};
}

QVector<AttendeeGroup> groupAttendees(const QVector<CalendarAttendee> &attendees)
{
    QVector<AttendeeGroup> groups{{AttendeeStatus::Accepted, tr("Идут"), {}},
                                  {AttendeeStatus::Declined, tr("Не идут"), {}},
                                  {AttendeeStatus::Pending, tr("Не ответили"), {}}};
    for (const auto &person : attendees) {
        // Q is "invited, no answer yet" on the portal; an unknown code is no answer either.
        const auto key = person.status == AttendeeStatus::Host ? AttendeeStatus::Accepted
                         : person.status == AttendeeStatus::Unknown ? AttendeeStatus::Pending
                                                                    : person.status;
        for (auto &group : groups) {
            if (group.status == key) {
                group.people.append(person);
                break;
            }
        }
    }
    groups.erase(std::remove_if(groups.begin(), groups.end(), [](const auto &g) { return g.people.isEmpty(); }),
                 groups.end());
    return groups;
}

QString importance(EventImportance value)
{
    switch (value) {
    case EventImportance::High: return tr("Важное");
    case EventImportance::Low: return tr("Неважное");
    case EventImportance::Normal: break;
    }
    return {};
}

} // namespace bx::ui::event_text
