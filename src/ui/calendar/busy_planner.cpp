#include "ui/calendar/busy_planner.h"

#include "ui/theme.h"

#include <QFontMetrics>
#include <QPainter>
#include <QStringList>

#include <algorithm>

namespace bx::ui {

using namespace Qt::StringLiterals;

namespace {

QColor kindColor(BusyKind kind)
{
    const auto &palette = theme::palette();
    switch (kind) {
    case BusyKind::Busy: return palette.calendarBlue;
    case BusyKind::Tentative: return palette.calendarOrange;
    case BusyKind::Away: return palette.calendarPurple;
    case BusyKind::Absence: return palette.calendarGray;
    }
    return palette.calendarBlue;
}

QString kindText(BusyKind kind)
{
    switch (kind) {
    case BusyKind::Busy: return QObject::tr("занят");
    case BusyKind::Tentative: return QObject::tr("под вопросом");
    case BusyKind::Away: return QObject::tr("отсутствует");
    case BusyKind::Absence: return QObject::tr("в отпуске");
    }
    return {};
}

} // namespace

BusyPlanner::BusyPlanner(QWidget *parent) : QWidget(parent)
{
    setObjectName(u"busyPlanner"_s);
    setAccessibleName(tr("Занятость участников"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void BusyPlanner::setSpan(const QDateTime &from, const QDateTime &to, const QTimeZone &zone)
{
    m_from = from;
    m_to = to;
    m_zone = zone;
    describe();
    update();
}

void BusyPlanner::setRows(const QVector<BusyRow> &rows)
{
    m_rows = rows;
    describe();
    updateGeometry();
    update();
}

void BusyPlanner::setMeeting(const QDateTime &start, const QDateTime &end)
{
    m_meetingStart = start;
    m_meetingEnd = end;
    update();
}

QVector<BusyBand> BusyPlanner::bandsOf(int row) const
{
    if (row < 0 || row >= m_rows.size())
        return {};
    return busyBands(m_rows.at(row).intervals, m_from, m_to);
}

std::optional<BusyBand> BusyPlanner::meetingBand() const
{
    return busyBand(m_meetingStart, m_meetingEnd, m_from, m_to);
}

int BusyPlanner::rowHeight() const
{
    return fontMetrics().height() + 8;
}

int BusyPlanner::nameWidth() const
{
    int widest = 0;
    for (const auto &row : m_rows)
        widest = std::max(widest, fontMetrics().horizontalAdvance(row.name.isEmpty() ? row.id : row.name));
    // The names take at most a third of the line; longer ones are elided.
    return std::min(widest + 12, std::max(width() / 3, 60));
}

QSize BusyPlanner::sizeHint() const
{
    // The hour scale on top, then the lines (one empty line when there are none).
    const int lines = std::max<qsizetype>(1, m_rows.size());
    return {420, rowHeight() * int(lines + 1)};
}

QSize BusyPlanner::minimumSizeHint() const
{
    return {200, sizeHint().height()};
}

void BusyPlanner::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto &palette = theme::palette();
    painter.fillRect(rect(), palette.surface);
    const int line = rowHeight();
    const int left = nameWidth();
    const QRect timeline(left, line, std::max(1, width() - left - 1), std::max(1, height() - line - 1));
    const auto xOf = [&timeline](double fraction) { return timeline.left() + fraction * timeline.width(); };

    // Hour marks of the span, labelled on the scale.
    if (m_from.isValid() && m_to.isValid() && m_from < m_to) {
        const auto local = [this](const QDateTime &moment) {
            return m_zone.isValid() ? moment.toTimeZone(m_zone) : moment.toLocalTime();
        };
        auto first = local(m_from);
        auto mark = QDateTime(first.date(), QTime(first.time().hour(), 0), first.timeZone());
        if (mark < m_from)
            mark = mark.addSecs(3600);
        painter.setPen(palette.muted);
        for (; mark <= m_to; mark = mark.addSecs(3600)) {
            const auto band = busyBand(m_from, mark, m_from, m_to);
            const double fraction = band ? band->to : 0.0;
            const int x = int(xOf(fraction));
            painter.setPen(palette.borderSoft);
            painter.drawLine(x, line, x, height());
            painter.setPen(palette.muted);
            painter.drawText(QRect(x + 2, 0, 40, line), Qt::AlignVCenter | Qt::AlignLeft,
                             local(mark).time().toString(u"HH"_s));
        }
    }

    for (int i = 0; i < m_rows.size(); ++i) {
        const int top = line * (i + 1);
        const auto &row = m_rows.at(i);
        painter.setPen(palette.ink);
        const auto name = fontMetrics().elidedText(row.name.isEmpty() ? row.id : row.name, Qt::ElideRight, left - 8);
        painter.drawText(QRect(4, top, left - 8, line), Qt::AlignVCenter | Qt::AlignLeft, name);
        painter.setPen(palette.borderSoft);
        painter.drawLine(left, top + line - 1, width(), top + line - 1);
        for (const auto &band : bandsOf(i)) {
            const QRectF block(xOf(band.from), top + 3, std::max(2.0, xOf(band.to) - xOf(band.from)), line - 6);
            auto color = kindColor(band.kind);
            if (band.kind == BusyKind::Tentative)
                color.setAlphaF(0.55);
            painter.fillRect(block, color);
        }
    }

    // The meeting over every line: a frame, so the bands under it stay visible.
    if (const auto meeting = meetingBand()) {
        const QRectF frame(xOf(meeting->from), line + 1, std::max(2.0, xOf(meeting->to) - xOf(meeting->from)),
                           std::max(line, line * int(m_rows.size())) - 2);
        auto fill = palette.accent;
        fill.setAlphaF(0.15);
        painter.fillRect(frame, fill);
        painter.setPen(QPen(palette.accent, 2));
        painter.drawRect(frame);
    }
}

void BusyPlanner::describe()
{
    // What the bands show, line by line, for a screen reader: «Ирина: занят 10:00–11:00».
    QStringList lines;
    for (int i = 0; i < m_rows.size(); ++i) {
        const auto &row = m_rows.at(i);
        QStringList times;
        for (const auto &interval : row.intervals) {
            if (!busyBand(interval.start, interval.end, m_from, m_to))
                continue;
            const auto start = m_zone.isValid() ? interval.start.toTimeZone(m_zone) : interval.start.toLocalTime();
            const auto end = m_zone.isValid() ? interval.end.toTimeZone(m_zone) : interval.end.toLocalTime();
            times.append(u"%1 %2–%3"_s.arg(kindText(interval.kind), start.time().toString(u"HH:mm"_s),
                                           end.time().toString(u"HH:mm"_s)));
        }
        const auto name = row.name.isEmpty() ? row.id : row.name;
        lines.append(times.isEmpty() ? tr("%1: свободен").arg(name) : u"%1: %2"_s.arg(name, times.join(u", "_s)));
    }
    setAccessibleDescription(lines.join(u"; "_s));
}

} // namespace bx::ui
