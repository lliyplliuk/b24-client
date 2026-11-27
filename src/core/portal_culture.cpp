#include "core/portal_culture.h"

#include <QLocale>

#include <array>
#include <utility>

namespace bx {

namespace {

std::optional<Qt::DayOfWeek> dayOfWeek(const QString &code)
{
    static const std::array<std::pair<const char *, Qt::DayOfWeek>, 7> days{{
        {"MO", Qt::Monday}, {"TU", Qt::Tuesday}, {"WE", Qt::Wednesday}, {"TH", Qt::Thursday},
        {"FR", Qt::Friday}, {"SA", Qt::Saturday}, {"SU", Qt::Sunday}}};
    const auto upper = code.trimmed().toUpper();
    for (const auto &[name, day] : days) {
        if (upper == QLatin1String(name))
            return day;
    }
    return std::nullopt;
}

QString settingText(const QJsonObject &settings, const QString &key)
{
    return settings.value(key).toString().trimmed();
}

} // namespace

Qt::DayOfWeek PortalCulture::firstDayOfWeek() const
{
    return firstDay.value_or(QLocale::system().firstDayOfWeek());
}

QDate PortalCulture::parseDate(const QString &value) const
{
    return QDate::fromString(value.trimmed().left(dateFormat.size()), dateFormat);
}

QTime PortalCulture::parseTime(const QString &value) const
{
    const auto rest = value.trimmed().mid(dateFormat.size()).trimmed();
    if (rest.isEmpty())
        return {};
    auto time = QTime::fromString(rest, QStringLiteral("HH:mm:ss"));
    if (!time.isValid())
        time = QTime::fromString(rest, QStringLiteral("HH:mm"));
    return time;
}

QString PortalCulture::qtFormat(const QString &portalFormat, const QString &fallback, bool withTime)
{
    static const std::array<std::pair<const char *, const char *>, 6> tokens{{
        {"YYYY", "yyyy"}, {"MM", "MM"}, {"DD", "dd"}, {"HH", "HH"}, {"MI", "mm"}, {"SS", "ss"}}};
    const auto format = portalFormat.trimmed();
    if (format.isEmpty())
        return fallback;
    QString out;
    for (qsizetype index = 0; index < format.size();) {
        bool matched = false;
        for (const auto &[from, to] : tokens) {
            const QLatin1String token(from);
            if (format.mid(index, token.size()) == token) {
                out += QLatin1String(to);
                index += token.size();
                matched = true;
                break;
            }
        }
        if (matched)
            continue;
        const QChar ch = format.at(index);
        if (ch != u'.' && ch != u'-' && ch != u'/' && ch != u':' && ch != u' ')
            return fallback; // a letter or a quote the client does not know
        out += ch;
        ++index;
    }
    // The format must carry the whole date and survive a write and a read of a probe.
    const QDateTime probe(QDate(2026, 11, 29), QTime(13, 45, 0));
    if (withTime) {
        if (QDateTime::fromString(probe.toString(out), out) != probe)
            return fallback;
    } else if (QDate::fromString(probe.date().toString(out), out) != probe.date()) {
        return fallback;
    }
    return out;
}

QTime PortalCulture::workTime(const QJsonValue &value)
{
    int hours = -1;
    int minutes = 0;
    if (value.isDouble()) {
        const double raw = value.toDouble();
        hours = int(raw);
        minutes = qRound((raw - hours) * 100);
    } else {
        const auto parts = value.toString().trimmed().split(u'.');
        bool ok = false;
        hours = parts.value(0).toInt(&ok);
        if (!ok)
            return {};
        if (parts.size() > 1) {
            const auto fraction = parts.at(1).left(2).leftJustified(2, u'0');
            minutes = fraction.toInt(&ok);
            if (!ok)
                return {};
        }
    }
    if (hours < 0 || hours > 23 || minutes < 0 || minutes > 59)
        return {};
    return QTime(hours, minutes);
}

PortalCulture PortalCulture::fromSettings(const QJsonObject &settings, const PortalCulture &base)
{
    PortalCulture culture = base;
    culture.dateFormat = qtFormat(settingText(settings, QStringLiteral("FORMAT_DATE")), base.dateFormat, false);
    culture.dateTimeFormat = qtFormat(settingText(settings, QStringLiteral("FORMAT_DATETIME")), base.dateTimeFormat, true);
    // A date-time format that does not start with the date format would make parseTime read the wrong part.
    if (!culture.dateTimeFormat.startsWith(culture.dateFormat))
        culture.dateTimeFormat = culture.dateFormat + QStringLiteral(" HH:mm");
    if (const auto day = dayOfWeek(settingText(settings, QStringLiteral("week_start"))))
        culture.firstDay = day;
    const auto zoneId = settingText(settings, QStringLiteral("timezone"));
    if (!zoneId.isEmpty()) {
        const QTimeZone zone(zoneId.toUtf8());
        if (zone.isValid())
            culture.zone = zone;
    } else if (const auto offset = settings.value(QStringLiteral("utc_offset")); offset.isDouble()) {
        const int seconds = int(offset.toDouble());
        if (seconds >= -18 * 3600 && seconds <= 18 * 3600)
            culture.zone = QTimeZone(seconds);
    }
    if (const auto start = workTime(settings.value(QStringLiteral("work_time_start"))); start.isValid())
        culture.workdayStart = start;
    if (const auto end = workTime(settings.value(QStringLiteral("work_time_end"))); end.isValid())
        culture.workdayEnd = end;
    return culture;
}

bool PortalCulture::operator==(const PortalCulture &other) const
{
    return dateFormat == other.dateFormat && dateTimeFormat == other.dateTimeFormat && firstDay == other.firstDay
        && zone == other.zone && workdayStart == other.workdayStart && workdayEnd == other.workdayEnd;
}

} // namespace bx
