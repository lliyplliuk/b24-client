#include "cloud/worktime/cloud_worktime.h"

#include "cloud/cloud_module_host.h"
#include "core/operation_catalog.h"
#include "core/origin_guard.h"
#include "core/tunables.h"

#include <QDateTime>
#include <QDeadlineTimer>
#include <QDir>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QNetworkAccessManager>
#include <QSaveFile>
#include <QTimer>
#include <QUrlQuery>

using namespace Qt::StringLiterals;

namespace bx {
namespace {

constexpr qsizetype statusLimit = 128 * 1024;
constexpr qsizetype exportLimit = 16 * 1024 * 1024;
constexpr int exportPollLimit = 40;
const auto workdayRead = operationKey(OperationKind::Workday);
const auto workdayWrite = operationKey(OperationKind::WorkdayChange);
const auto sheetPath = u"/timeman/timeman.php"_s;
// Colleagues' workdays: a read; optional, so a failure shows nothing and says nothing. Each batch has
// its own key (a counter), so two pages never join one request.
constexpr OperationSpec kColleagueWorkdaysOp(QLatin1String("colleague-workdays:"), 1, RequestPolicy::Optional,
                                             OperationAccess::Read, false, false, QLatin1String("worktime"), nullptr);

bool actionConfirmed(QStringView action, WorkdayState state)
{
    if (action == u"open" || action == u"reopen")
        return state == WorkdayState::Running;
    if (action == u"pause")
        return state == WorkdayState::Paused;
    return action == u"close" && state == WorkdayState::Closed;
}

QJsonObject readLegacyObject(const QByteArray &bytes)
{
    if (auto doc = QJsonDocument::fromJson(bytes); doc.isObject())
        return doc.object();

    // The web endpoint uses a PHP-generated JavaScript object with single-quoted strings.
    // Translate only string syntax and validate the entire result as JSON before reading it.
    QByteArray json;
    json.reserve(bytes.size());
    char quote = 0;
    for (qsizetype i = 0; i < bytes.size(); ++i) {
        const char c = bytes[i];
        if (!quote) {
            if (c == '\'' || c == '"') {
                quote = c;
                json += '"';
            } else {
                json += c;
            }
        } else if (c == quote) {
            json += '"';
            quote = 0;
        } else if (c == '\\' && i + 1 < bytes.size()) {
            const char escaped = bytes[++i];
            if (escaped == '\'') {
                json += escaped;
            } else if (escaped == 'x' && i + 2 < bytes.size()) {
                json += "\\u00";
                json += bytes[i + 1];
                json += bytes[i + 2];
                i += 2;
            } else {
                json += '\\';
                json += escaped;
            }
        } else {
            if (c == '"')
                json += '\\';
            json += c;
        }
    }
    return quote ? QJsonObject{} : QJsonDocument::fromJson(json).object();
}

qint64 fieldNumber(const QJsonObject &source, QStringView key)
{
    const auto value = source.value(key);
    const auto result = value.isString() ? value.toString().toLongLong() : value.toInteger();
    return result > 0 && result <= 9999999999999999LL ? result : 0;
}

qint64 nonnegativeNumber(const QJsonObject &info, QStringView key, qint64 max)
{
    const auto value = info.value(key);
    bool valid = false;
    const auto number = value.isString() ? value.toString().toLongLong(&valid) : value.toInteger(-1);
    return (value.isDouble() || valid) && number >= 0 && number <= max ? number : -1;
}

bool flag(const QJsonObject &source, QStringView key)
{
    const auto value = source.value(key);
    const auto text = value.toString();
    return value.toBool() || text == u"Y" || text == u"1" || value.toInt() == 1;
}

bool grantedWhenSpecified(const QJsonObject &source, QStringView key)
{
    return !source.contains(key) || flag(source, key);
}

QString plain(QString text)
{
    static const QRegularExpression tag(uR"(<(?:[^>"']++|"[^"]*"|'[^']*')*>)"_s);
    static const QRegularExpression entity(uR"(&(?:#([0-9]{1,7})|#[xX]([a-fA-F0-9]{1,6})|(amp|lt|gt|quot|apos|nbsp));)"_s);
    text.remove(tag);
    QString result;
    qsizetype end = 0;
    auto matches = entity.globalMatch(text);
    while (matches.hasNext()) {
        const auto match = matches.next();
        result += QStringView(text).mid(end, match.capturedStart() - end);
        if (match.hasCaptured(1) || match.hasCaptured(2)) {
            const auto n = match.hasCaptured(1) ? match.capturedView(1).toUInt() : match.capturedView(2).toUInt(nullptr, 16);
            if (n >= 32 && n <= 0x10ffff && (n < 0xd800 || n > 0xdfff)) {
                const auto character = static_cast<char32_t>(n);
                result += QString::fromUcs4(&character, 1);
            }
        } else {
            const auto name = match.capturedView(3);
            result += name == u"amp" ? u'&' : name == u"lt" ? u'<' : name == u"gt" ? u'>'
                : name == u"quot" ? u'"' : name == u"apos" ? u'\'' : u' ';
        }
        end = match.capturedEnd();
    }
    result += QStringView(text).mid(end);
    return result.simplified().left(380);
}

WorkdayStatus statusFrom(const QJsonObject &data)
{
    WorkdayStatus status;
    const auto state = data.value(u"STATE").toString();
    const auto open = data.value(u"CAN_OPEN").toString();
    if (state == u"CLOSED") {
        status.state = WorkdayState::Closed;
        status.canStart = open == u"OPEN";
        status.canResume = open == u"REOPEN";
    } else if (state == u"OPENED") {
        status.state = WorkdayState::Running;
        status.canPause = grantedWhenSpecified(data, u"CAN_PAUSE");
        status.canFinish = grantedWhenSpecified(data, u"CAN_CLOSE");
    } else if (state == u"PAUSED") {
        status.state = WorkdayState::Paused;
        status.canResume = grantedWhenSpecified(data, u"CAN_RESUME");
        status.canFinish = grantedWhenSpecified(data, u"CAN_CLOSE");
    } else if (state == u"EXPIRED") {
        status.state = WorkdayState::Expired;
        status.details = u"Укажите время окончания просроченного рабочего дня."_s;
    }
    const auto info = data.value(u"INFO").toObject();
    const bool canEdit = flag(data, u"CAN_EDIT") || flag(info, u"CAN_EDIT");
    const bool hasRecord = fieldNumber(data, u"ID") > 0 || fieldNumber(data, u"RECORD_ID") > 0;
    const auto start = fieldNumber(info, u"DATE_START");
    const auto today = QDate::currentDate();
    const bool previousRecord = start && QDateTime::fromSecsSinceEpoch(start).date() < today;
    status.canStartAt = status.canStart && (canEdit || !hasRecord || previousRecord);
    status.canFinishAt = (status.state == WorkdayState::Running && status.canFinish && canEdit)
        || (status.state == WorkdayState::Expired && hasRecord && grantedWhenSpecified(data, u"CAN_CLOSE"));
    status.requiresTimeReason = !flag(data, u"TM_FREE");
    status.requiresReport = (status.canFinish || status.canFinishAt) && status.requiresTimeReason
        && data.value(u"REPORT_REQ").toString() == u"Y";
    if (status.canStartAt)
        status.startDate = today;
    if (status.canFinishAt) {
        qint64 suggested = fieldNumber(info, u"RECOMMENDED_CLOSE_TIMESTAMP");
        if (!suggested)
            suggested = fieldNumber(info, u"DATE_FINISH");
        if (!suggested)
            suggested = fieldNumber(info, u"DATE_START");
        if (suggested)
            status.finishDate = QDateTime::fromSecsSinceEpoch(suggested).date();
    }
    if (status.canFinishAt && status.state == WorkdayState::Expired) {
        auto seconds = nonnegativeNumber(data, u"EXPIRED_DATE", 86399);
        if (seconds < 0)
            seconds = nonnegativeNumber(info, u"TIME_FINISH", 86399);
        if (seconds >= 0)
            status.suggestedFinishTime = QTime(0, 0).addSecs(static_cast<int>(seconds));
    }

    const auto displayStart = fieldNumber(info, u"DISPLAY_START_TIMESTAMP");
    const auto elapsedStart = status.state == WorkdayState::Running && displayStart ? displayStart : start;
    const auto finish = status.state == WorkdayState::Running
        ? QDateTime::currentSecsSinceEpoch() : fieldNumber(info, u"DATE_FINISH");
    if (status.state == WorkdayState::Paused || status.state == WorkdayState::Closed)
        status.elapsedSeconds = nonnegativeNumber(info, u"DURATION", 7 * 86400);
    if (status.elapsedSeconds < 0 && elapsedStart && finish >= elapsedStart && finish - elapsedStart <= 7 * 86400)
        status.elapsedSeconds = qMax<qint64>(0, finish - elapsedStart - fieldNumber(info, u"TIME_LEAKS"));
    return status;
}

QByteArray formEncode(const QList<QPair<QString, QString>> &fields)
{
    QByteArray result;
    for (const auto &[key, value] : fields) {
        if (!result.isEmpty())
            result += '&';
        result += QUrl::toPercentEncoding(key) + '=' + QUrl::toPercentEncoding(value);
    }
    return result;
}

QString attr(QStringView tag, const QRegularExpression &expression)
{
    return expression.match(tag).captured(2);
}

QString textWithClass(QStringView markup, const QRegularExpression &expression)
{
    const auto result = expression.match(markup);
    return result.hasMatch() ? plain(result.captured(2)) : QString{};
}

WorktimeSheet parseSheet(const QDate &month, const QString &html)
{
    WorktimeSheet sheet;
    sheet.month = month;
    const auto container = html.indexOf(u"timeman-report-container"_s);
    const auto start = html.indexOf(u"main-grid-table"_s, qMax<qsizetype>(0, container));
    const auto end = html.indexOf(u"</table>"_s, qMax<qsizetype>(0, start));
    if (container < 0 || start < 0 || end < 0) {
        sheet.notice = u"Табель недоступен для этой учётной записи."_s;
        return sheet;
    }

    const auto table = QStringView(html).mid(start, end - start);
    static const QRegularExpression heading(uR"(<th\b[^>]*\bdata-name\s*=\s*(['"])(\d{4}-\d{2}-\d{2})\1)"_s);
    QSet<QDate> columns;
    auto headers = heading.globalMatch(table);
    while (headers.hasNext()) {
        const auto day = QDate::fromString(headers.next().capturedView(2), Qt::ISODate);
        if (day.isValid() && day.month() == month.month() && day.year() == month.year())
            columns.insert(day);
    }
    if (columns.size() != month.daysInMonth()) {
        sheet.notice = u"Портал вернул табель за другой период или скрыл часть дней."_s;
        return sheet;
    }

    static const QRegularExpression row(uR"(<tr\b((?:[^>"']++|"[^"]*"|'[^']*')*)>([\s\S]*?)</tr\s*>)"_s);
    static const QRegularExpression cell(uR"(<td\b((?:[^>"']++|"[^"]*"|'[^']*')*)>([\s\S]*?)</td\s*>)"_s);
    static const QRegularExpression className(uR"((?:^|\s)class\s*=\s*(['"])([^'"]*)\1)"_s);
    static const QRegularExpression column(uR"((?:^|\s)data-column-id\s*=\s*(['"])([^'"]*)\1)"_s);
    static const QRegularExpression user(uR"(<a\b[^>]*class\s*=\s*(['"])[^'"]*\btimeman-grid-user-name\b[^'"]*\1[^>]*>([\s\S]*?)</a\s*>)"_s);
    static const QRegularExpression duration(uR"(<(span|div)\b[^>]*class\s*=\s*['"][^'"]*\btimeman-grid-worktime-duration-value\b[^'"]*['"][^>]*>([\s\S]*?)</\1\s*>)"_s);
    auto rows = row.globalMatch(table);
    while (rows.hasNext() && sheet.employees.size() < 300) {
        const auto match = rows.next();
        if (!attr(match.capturedView(1), className).split(u' ', Qt::SkipEmptyParts).contains(u"main-grid-row-body"_s))
            continue;
        WorktimeEmployee employee;
        auto cells = cell.globalMatch(match.capturedView(2));
        while (cells.hasNext()) {
            const auto item = cells.next();
            const auto id = attr(item.capturedView(1), column);
            if (id == u"USER_NAME") {
                employee.name = textWithClass(item.capturedView(2), user);
                continue;
            }
            const auto day = QDate::fromString(id, Qt::ISODate);
            if (!columns.contains(day))
                continue;
            const auto content = item.capturedView(2);
            const auto dayValue = textWithClass(content, duration);
            const auto details = plain(content.left(4096).toString());
            const auto value = dayValue.isEmpty() ? details.left(40) : dayValue;
            employee.days.append({day, value, value == details ? QString{} : details});
        }
        if (!employee.name.isEmpty())
            sheet.employees.append(std::move(employee));
    }
    if (sheet.employees.isEmpty())
        sheet.notice = u"За выбранный период нет строк, доступных на портале."_s;
    return sheet;
}

} // namespace

namespace worktime {

bool isOfficialExportCdn(const QUrl &url)
{
    static const QRegularExpression path(uR"(\A/b[0-9]{1,20}/export/[A-Za-z0-9_-]{1,128}\.xls\z)"_s);
    return url.isValid() && url.scheme() == u"https" && url.host() == u"cdn-ru.bitrix24.ru"
        && url.port(443) == 443 && !url.authority(QUrl::FullyEncoded).contains(u'@')
        && !url.hasQuery() && !url.hasFragment() && path.match(url.path(QUrl::FullyEncoded)).hasMatch();
}

PortalHttp::RawOptions exportDownloadOptions()
{
    return {{}, isOfficialExportCdn};
}

bool isExportWorkbook(const QUrl &url, const QByteArray &type, const QByteArray &attachment, const QByteArray &data)
{
    const bool binary = data.startsWith(QByteArray::fromHex("d0cf11e0a1b11ae1")) || data.startsWith("PK\x03\x04");
    const auto heading = data.left(4096).toLower();
    const bool htmlWorkbook = type == "application/vnd.ms-excel"
        && (attachment.contains(".xls") || isOfficialExportCdn(url))
        && (heading.contains("<table") || heading.contains("schemas-microsoft-com:office:excel"));
    const bool spreadsheet = type == "application/vnd.ms-excel"
        || type == "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"
        || (type == "application/octet-stream" && attachment.contains(".xls"));
    return spreadsheet && (binary || htmlWorkbook);
}

} // namespace worktime

struct CloudWorktime::Export {
    QDate month;
    QString target;
    QString operation;
    Fields fields;
    quint64 revision = 0;
    int attempts = 0;
    QDeadlineTimer deadline{60000};
};

CloudWorktime::CloudWorktime(CloudModuleHost &host) : m_host(host) {}

CloudWorktime::~CloudWorktime() = default;

void CloudWorktime::reset()
{
    ++m_revision;
    if (m_workdayReply)
        m_workdayReply->abort();
    m_host.http().release(workdayRead);
    m_host.http().release(workdayWrite);
    m_workday = {};
    m_sheetMonth = {};
    m_loadingSheet = false;
    m_exportMonth = {};
    m_exportFields.clear();
    m_export.reset();
    m_colleaguesRefused = false; // the next account has its own rights
    m_refusedColleagues.clear();
}

void CloudWorktime::sessionRenewed()
{
    const bool refused = m_colleaguesRefused;
    const QSet<QString> refusedPeople = m_refusedColleagues;
    reset();
    m_colleaguesRefused = refused;
    m_refusedColleagues = refusedPeople;
}

void CloudWorktime::registerOperations(OperationCatalog &catalog)
{
    catalog.add(kColleagueWorkdaysOp);
}

void CloudWorktime::requestColleagueWorkdays(const QStringList &userIds)
{
    if (m_colleaguesRefused)
        return;
    static const QRegularExpression userId(u"^[1-9][0-9]{0,18}$"_s);
    QStringList ids;
    for (const QString &id : userIds)
        // Only plain user ids go into a batch command; people refused before are not asked again.
        if (userId.match(id).hasMatch() && !ids.contains(id) && !m_refusedColleagues.contains(id))
            ids.append(id);
    if (ids.isEmpty())
        return;
    const quint64 revision = m_revision;
    // "Today" is the portal's: wait for its zone (or the defaults) before reading.
    m_host.whenCultureLoaded([this, revision, ids] {
        if (revision != m_revision || m_colleaguesRefused)
            return;
        for (qsizetype first = 0; first < ids.size(); first += tunables::kColleagueWorkdayBatch)
            readColleagueWorkdays(ids.mid(first, tunables::kColleagueWorkdayBatch));
    });
}

void CloudWorktime::readColleagueWorkdays(const QStringList &userIds)
{
    PortalHttp::BatchCommands commands;
    for (const QString &id : userIds)
        commands.append({u"u"_s + id, u"timeman.status?USER_ID="_s + id});
    const quint64 revision = m_revision;
    const QString operation = OperationCatalog::key(kColleagueWorkdaysOp, {QString::number(++m_colleagueRequests)});
    m_host.http().restBatch(commands, operation,
        PortalHttp::Handler([this, revision, userIds](const QJsonValue &batch) {
            if (revision != m_revision || m_colleaguesRefused)
                return;
            const QJsonObject answer = batch.toObject();
            // Errors that last the session: the feature is off, or one person may not be seen (a head
            // sees only the people under them). Other errors are transient: the next read asks again.
            const QJsonObject errors = answer.value(u"result_error").toObject();
            QSet<QString> denied;
            bool off = false;
            for (const QString &id : userIds) {
                const QString code = errors.value(u"u"_s + id).toObject().value(u"error").toString();
                if (code == u"ACCESS_DENIED")
                    denied.insert(id);
                else if (code == u"TIMEMAN_TOOL_DISABLED" || code == u"ERROR_METHOD_NOT_FOUND"
                         || code.compare(u"insufficient_scope", Qt::CaseInsensitive) == 0)
                    off = true;
            }
            // One person refused (a personal chat) is only that person; several, all refused, is the feature.
            if (off || (userIds.size() > 1 && denied.size() == userIds.size())) {
                m_colleaguesRefused = true;
                emit colleagueWorkdaysUnavailable();
                return;
            }
            m_refusedColleagues.unite(denied);
            // An empty result comes as [] rather than {}.
            const QJsonObject results = answer.value(u"result").toObject();
            const QDateTime now = QDateTime::currentDateTime();
            QHash<QString, ColleagueWorkday> states;
            for (const QString &id : userIds) {
                const QJsonValue status = results.value(u"u"_s + id);
                if (!status.isObject())
                    continue;
                const ColleagueWorkday state = colleagueWorkdayFromStatus(status.toObject(), now, m_host.culture().zone);
                if (state != ColleagueWorkday::Unknown)
                    states.insert(id, state);
            }
            if (!states.isEmpty())
                emit colleagueWorkdaysLoaded(states);
        }, [](const QString &) {}),
        operation);
}

void CloudWorktime::requestWorkday()
{
    if (!m_host.http().contains(workdayWrite))
        queryWorkday(u"update"_s, {});
}

void CloudWorktime::queryWorkday(const QString &action, Fields fields, bool allowSessionRetry)
{
    const bool writing = action != u"update";
    const auto operation = writing ? workdayWrite : workdayRead;
    if (m_host.http().contains(operation))
        return;
    auto url = OriginGuard(m_host.context().portalOrigin()).resolve(u"/bitrix/tools/timeman.php"_s);
    QUrlQuery query;
    query.addQueryItem(u"action"_s, action);
    query.addQueryItem(u"site_id"_s, u"s1"_s);
    query.addQueryItem(u"sessid"_s, QString::fromLatin1(m_host.http().csrfToken()));
    url.setQuery(query);
    fields.append({u"device"_s, u"browser"_s});
    fields.append({u"full"_s, u"Y"_s});
    if (const auto id = fieldNumber(m_workday, u"ID"); id > 0)
        fields.append({u"recordId"_s, QString::number(id)});
    if (m_host.http().csrfToken().isEmpty()) {
        emit failed(operation, u"Для учёта времени требуется новая веб-сессия."_s);
        return;
    }
    const auto revision = m_revision;
    const auto sessionRevision = m_host.sessionRevision();
    auto *reply = m_host.http().rawRequest(url, formEncode(fields), statusLimit,
        {OriginGuard(m_host.context().portalOrigin()).resolve(sheetPath), {}},
        [this, action, operation, revision, sessionRevision, writing, allowSessionRetry](const PortalHttp::RawResponse &response) {
        m_host.http().release(operation);
        m_workdayReply = nullptr;
        if (revision != m_revision)
            return;
        const auto unauthorized = [&] {
            if (writing || !allowSessionRetry) {
                if (writing)
                    m_host.confirmSession(sessionRevision);
                emit failed(operation, writing
                    ? u"Портал отклонил действие. Обновите состояние рабочего дня перед повтором."_s
                    : u"Состояние рабочего дня недоступно. Обновите его вручную."_s);
                return;
            }
            if (!m_host.http().contains(operation))
                m_host.http().reserve(operation);
            m_host.confirmSession(sessionRevision, [this, operation, revision, sessionRevision](bool accepted) {
                if (!m_host.started() || revision != m_revision)
                    return;
                m_host.http().release(operation);
                if (accepted && m_host.sessionRevision() != sessionRevision)
                    queryWorkday(u"update"_s, {}, false);
                else
                    emit failed(operation, u"Состояние рабочего дня недоступно. Обновите его вручную."_s);
            });
        };
        const int code = response.status;
        if (code == 401) {
            unauthorized();
            return;
        }
        if (response.failed || code != 200) {
            const auto message = writing
                ? u"Не удалось подтвердить изменение. Обновите состояние рабочего дня перед повтором."_s
                : u"Не удалось получить состояние рабочего дня."_s;
            emit failed(operation, message);
            return;
        }
        const auto &bytes = response.body;
        if (bytes.size() < 256 && QString::fromUtf8(bytes).trimmed().startsWith(u"Ваша сессия истекла")) {
            unauthorized();
            return;
        }
        const auto data = readLegacyObject(bytes);
        const auto error = data.value(u"error");
        if (!error.isUndefined() && !error.isNull()
            && !(error.isBool() && !error.toBool()) && !(error.isString() && error.toString().isEmpty())) {
            auto reason = plain(error.toString());
            if (reason.isEmpty())
                reason = u"Портал запретил действие с рабочим временем."_s;
            if (writing)
                emit failed(operation, reason);
            else {
                WorkdayStatus unavailable;
                unavailable.details = reason;
                emit workdayLoaded(unavailable);
            }
            return;
        }
        const auto status = statusFrom(data);
        if (status.state == WorkdayState::Unavailable
            || (writing && (!actionConfirmed(action, status.state) || fieldNumber(data, u"CLOSE_TIMESTAMP")))) {
            emit failed(operation, u"Портал не подтвердил действие. Проверьте рабочий день на портале."_s);
            return;
        }
        m_workday = data;
        if (writing)
            emit workdayChanged(status);
        else
            emit workdayLoaded(status);
    });
    if (!reply) {
        emit failed(operation, u"Не удалось выполнить запрос рабочего дня."_s);
        return;
    }
    if (!m_host.http().contains(operation))
        m_host.http().reserve(operation);
    m_workdayReply = reply;
    m_workday = {};
}

void CloudWorktime::changeWorkday(WorkdayAction action, const QString &report)
{
    if (m_host.http().contains(workdayWrite) || m_host.http().contains(workdayRead)) {
        emit failed(workdayWrite, u"Дождитесь ответа портала о рабочем дне."_s);
        return;
    }
    const auto status = statusFrom(m_workday);
    const auto text = report.trimmed();
    if (text.size() > 16000) {
        emit failed(workdayWrite, u"Сократите отчёт о рабочем дне."_s);
        return;
    }
    if (action == WorkdayAction::Start && status.canStart) {
        queryWorkday(u"open"_s, {{u"timestamp"_s, u"0"_s}, {u"report"_s, {}}});
    } else if (action == WorkdayAction::Pause && status.canPause) {
        queryWorkday(u"pause"_s, {});
    } else if (action == WorkdayAction::Resume && status.canResume) {
        const auto next = status.state == WorkdayState::Paused ? u"continue"_s : u"reopen"_s;
        queryWorkday(u"reopen"_s, {{u"newActionName"_s, next}});
    } else if (action == WorkdayAction::Finish && status.canFinish) {
        if (status.requiresReport && text.isEmpty()) {
            emit failed(workdayWrite, u"Заполните отчёт перед завершением рабочего дня."_s);
            return;
        }
        const bool reportForm = !flag(m_workday, u"TM_FREE") && m_workday.value(u"REPORT_REQ").toString() != u"A";
        if (reportForm)
            queryWorkday(u"close"_s, {{u"ready"_s, u"Y"_s}, {u"REPORT"_s, text}});
        else {
            Fields fields{{u"timestamp"_s, u"0"_s}, {u"report"_s, {}}};
            if (!fieldNumber(m_workday, u"ID")) {
                if (const auto id = fieldNumber(m_workday, u"RECORD_ID"); id > 0)
                    fields.append({u"recordId"_s, QString::number(id)});
            }
            queryWorkday(u"close"_s, std::move(fields));
        }
    } else {
        emit failed(workdayWrite, u"Действие недоступно в текущем состоянии рабочего дня. Обновите состояние."_s);
    }
}

void CloudWorktime::changeWorkdayAt(WorkdayAction action, const QDate &date, const QTime &time,
                                  const QString &reason, const QString &report)
{
    if (m_host.http().contains(workdayWrite) || m_host.http().contains(workdayRead)) {
        emit failed(workdayWrite, u"Дождитесь ответа портала о рабочем дне."_s);
        return;
    }
    const auto status = statusFrom(m_workday);
    const bool starting = action == WorkdayAction::Start && status.canStartAt;
    const bool finishing = action == WorkdayAction::Finish && status.canFinishAt;
    if (!starting && !finishing) {
        emit failed(workdayWrite, u"Изменение времени недоступно в текущем состоянии рабочего дня."_s);
        return;
    }
    if (!date.isValid() || !time.isValid()) {
        emit failed(workdayWrite, u"Укажите дату и время рабочего дня."_s);
        return;
    }
    const auto explanation = status.requiresTimeReason ? reason.trimmed() : QString{};
    const auto dailyReport = report.trimmed();
    if ((status.requiresTimeReason && explanation.isEmpty()) || explanation.size() > 16000
        || dailyReport.size() > 16000) {
        emit failed(workdayWrite, u"Укажите краткую причину изменения времени и проверьте объём отчёта."_s);
        return;
    }
    if (finishing && status.requiresReport && dailyReport.isEmpty()) {
        emit failed(workdayWrite, u"Заполните отчёт перед завершением рабочего дня."_s);
        return;
    }

    const auto localDate = m_host.culture().date(date);
    const auto seconds = time.hour() * 3600 + time.minute() * 60;
    const bool reportForm = finishing && status.requiresTimeReason && m_workday.value(u"REPORT_REQ").toString() != u"A";
    if (!reportForm && seconds == 0) {
        // The legacy selector represents the regular current-time action as timestamp=0.
        emit failed(workdayWrite, u"Для времени 00:00 воспользуйтесь порталом: этот запрос означает текущее время."_s);
        return;
    }
    Fields fields{{u"report"_s, explanation}};
    if (reportForm) {
        fields.append({u"ready"_s, u"Y"_s});
        fields.append({u"REPORT"_s, dailyReport});
        fields.append({u"timeman_edit_to"_s, QString::number(seconds)});
        fields.append({u"endUserDate"_s, localDate});
    } else {
        fields.append({u"timestamp"_s, QString::number(seconds)});
        fields.append({u"customUserDate"_s, localDate});
    }
    if (finishing && !fieldNumber(m_workday, u"ID")) {
        if (const auto id = fieldNumber(m_workday, u"RECORD_ID"); id > 0)
            fields.append({u"recordId"_s, QString::number(id)});
    }
    queryWorkday(starting ? u"open"_s : u"close"_s, std::move(fields));
}

void CloudWorktime::requestWorktimeSheet(const QDate &selected)
{
    if (!selected.isValid() || selected.year() < 2000 || selected.year() > 2200) {
        emit failed(operationKey(OperationKind::WorktimeSheet, selected.toString(u"yyyy-MM"_s)), u"Укажите корректный месяц."_s);
        return;
    }
    const QDate month(selected.year(), selected.month(), 1);
    m_sheetMonth = month;
    if (!m_loadingSheet)
        loadSheet(month);
}

void CloudWorktime::loadSheet(const QDate &month)
{
    m_loadingSheet = true;
    const auto operation = operationKey(OperationKind::WorktimeSheet, month.toString(u"yyyy-MM"_s));
    auto url = OriginGuard(m_host.context().portalOrigin()).resolve(sheetPath);
    QUrlQuery query;
    query.addQueryItem(u"ncc"_s, u"1"_s);
    query.addQueryItem(u"apply_filter"_s, u"Y"_s);
    query.addQueryItem(u"REPORT_PERIOD_datesel"_s, u"RANGE"_s);
    query.addQueryItem(u"REPORT_PERIOD_from"_s, m_host.culture().date(month) + u" 00:00:00"_s);
    query.addQueryItem(u"REPORT_PERIOD_to"_s, m_host.culture().date(month.addMonths(1).addDays(-1)) + u" 00:00:00"_s);
    url.setQuery(query);
    if (m_exportMonth == month) {
        m_exportMonth = {};
        m_exportFields.clear();
    }
    const auto revision = m_revision;
    m_host.http().fetchPortalHtml(url, [this, operation, month, revision](const QString &html) {
        if (!m_host.started() || revision != m_revision)
            return;
        m_loadingSheet = false;
        if (m_sheetMonth != month) {
            loadSheet(m_sheetMonth);
            return;
        }
        if (html.isEmpty()) {
            emit failed(operation, u"Не удалось загрузить табель с портала."_s);
            return;
        }
        auto sheet = parseSheet(month, html);
        static const QRegularExpression exportOptions(uR"(\bnew\s+BX\.Timeman\.Export\s*\(\s*(\{[^{}]{1,8192}\}))"_s);
        const auto expression = exportOptions.match(html).captured(1);
        if (sheet.notice.isEmpty() && !expression.isEmpty()) {
            const auto options = readLegacyObject(expression.toUtf8());
            const auto siteId = options.value(u"siteId").toString();
            const auto component = options.value(u"componentName").toString();
            const auto token = options.value(u"sToken").toString();
            const auto signature = options.value(u"signedParameters").toString();
            static const QRegularExpression site(uR"(^[A-Za-z0-9_-]{1,20}$)"_s);
            static const QRegularExpression safeValue(uR"(^[A-Za-z0-9._~:/+=-]{1,4096}$)"_s);
            if (site.match(siteId).hasMatch() && component == u"bitrix:timeman.worktime.export.excel"
                && safeValue.match(token).hasMatch() && safeValue.match(signature).hasMatch()) {
                m_exportMonth = month;
                m_exportFields = {{u"SITE_ID"_s, siteId}, {u"COMPONENT_NAME"_s, component},
                    {u"PROCESS_TOKEN"_s, token}, {u"signedParameters"_s, signature}, {u"EXPORT_TYPE"_s, u"excel"_s}};
                sheet.canExport = true;
            }
        }
        if (sheet.notice.isEmpty() && html.contains(u"main-grid-more-btn"_s))
            sheet.notice = u"Строк на открытой странице портала: %1."_s.arg(sheet.employees.size());
        emit worktimeSheetLoaded(sheet);
    });
}

void CloudWorktime::exportWorktimeSheet(const QDate &selected, const QString &targetPath)
{
    const QDate month(selected.year(), selected.month(), 1);
    const auto operation = operationKey(OperationKind::WorktimeExport, month.toString(u"yyyy-MM"_s));
    if (!m_host.started() || !month.isValid() || month != m_sheetMonth || month != m_exportMonth
        || m_exportFields.isEmpty()
        || !QDir::isAbsolutePath(targetPath) || targetPath.size() > 4096 || targetPath.contains(QChar::Null)) {
        emit failed(operation, u"Откройте доступный табель и выберите файл для экспорта."_s);
        return;
    }
    if (!m_export.expired()) {
        emit failed(operation, u"Дождитесь завершения текущего экспорта."_s);
        return;
    }
    auto job = std::make_shared<Export>();
    job->month = month;
    job->target = targetPath;
    job->operation = operation;
    job->fields = m_exportFields;
    job->revision = m_revision;
    for (auto &field : job->fields) {
        if (field.first == u"PROCESS_TOKEN")
            field.second += u'c' + QString::number(QDateTime::currentMSecsSinceEpoch());
    }
    m_export = job;
    pollExport(job);
}

void CloudWorktime::pollExport(const std::shared_ptr<Export> &job)
{
    if (!m_host.started() || job->revision != m_revision)
        return;
    if (++job->attempts > exportPollLimit || job->deadline.hasExpired()) {
        emit failed(job->operation, u"Портал не завершил формирование файла вовремя."_s);
        return;
    }
    m_host.http().ajax(u"timeman.api.export.dispatcher"_s, job->fields, job->operation, [this, job](const QJsonValue &result) {
        if (!m_host.started() || job->revision != m_revision)
            return;
        const auto data = result.toObject();
        const auto state = data.value(u"STATUS").toString();
        if (state == u"PROGRESS") {
            QTimer::singleShot(750, this, [this, job] { pollExport(job); });
            return;
        }
        const auto link = data.value(u"DOWNLOAD_LINK").toString();
        const auto url = QUrl(link, QUrl::StrictMode);
        if ((state != u"COMPLETED" && state != u"NOT_REQUIRED") || link.isEmpty() || link.size() > 4096
            || !url.isValid()) {
            emit failed(job->operation, u"Портал не предоставил файл табеля."_s);
            return;
        }
        const OriginGuard guard(m_host.context().portalOrigin());
        if (url.host().isEmpty() || url.host() == m_host.context().portalOrigin().host()) {
            downloadExport(job, guard.resolve(sheetPath).resolved(url));
        } else if (worktime::isOfficialExportCdn(url) && link == QString::fromLatin1(url.toEncoded())) {
            downloadExport(job, url);
        } else {
            emit failed(job->operation, u"Портал вернул недоступную ссылку на файл табеля."_s);
        }
    });
}

void CloudWorktime::downloadExport(const std::shared_ptr<Export> &job, const QUrl &url)
{
    // The dispatcher can return a same-portal file or an anonymous CDN export.
    auto *reply = m_host.http().rawRequest(url, {}, exportLimit, worktime::exportDownloadOptions(),
        [this, job, url](const PortalHttp::RawResponse &response) {
        if (job->revision != m_revision)
            return;
        const auto type = response.contentType.split(';').first().trimmed().toLower();
        const auto attachment = response.contentDisposition.toLower();
        if (response.failed || response.status != 200) {
            emit failed(job->operation, u"Не удалось скачать файл табеля."_s);
            return;
        }
        const auto &data = response.body;
        if (!worktime::isExportWorkbook(url, type, attachment, data)) {
            emit failed(job->operation, u"Ссылка портала вернула данные другого формата."_s);
            return;
        }
        QSaveFile file(job->target);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
            emit failed(job->operation, u"Не удалось сохранить файл табеля."_s);
            return;
        }
        emit worktimeSheetExported(job->month, job->target);
    });
    if (!reply)
        emit failed(job->operation, u"Портал вернул недоступную ссылку на файл табеля."_s);
}

} // namespace bx
