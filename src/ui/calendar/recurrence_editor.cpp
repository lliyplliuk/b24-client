#include "ui/calendar/recurrence_editor.h"

#include <QComboBox>
#include <QDateEdit>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace bx::ui {

using namespace Qt::StringLiterals;

namespace {

constexpr int kDaysPerWeek = 7;

const QLocale &russian()
{
    static const QLocale locale(QLocale::Russian);
    return locale;
}

QHBoxLayout *row(QWidget *box)
{
    auto *line = new QHBoxLayout(box);
    line->setContentsMargins(0, 0, 0, 0);
    line->setSpacing(6);
    return line;
}

void selectData(QComboBox *box, int value, const QString &textIfMissing)
{
    int index = box->findData(value);
    if (index < 0) {
        box->addItem(textIfMissing, value);
        index = box->count() - 1;
    }
    box->setCurrentIndex(index);
}

// The weekday of the month a date is on: 1…4, or -1 for the last week beyond the fourth.
int ordinalOf(const QDate &date)
{
    const int ordinal = (date.day() - 1) / kDaysPerWeek + 1;
    return ordinal > 4 ? -1 : ordinal;
}

} // namespace

RecurrenceEditor::RecurrenceEditor(QWidget *parent) : QWidget(parent)
{
    setObjectName(u"recurrenceEditor"_s);
    buildUi();
    showRule(m_rule);
}

void RecurrenceEditor::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    m_frequency = new QComboBox(this);
    m_frequency->setObjectName(u"recurrenceFrequency"_s);
    m_frequency->setAccessibleName(tr("Как часто"));
    m_frequency->addItem(tr("Не повторяется"), int(RecurrenceFrequency::None));
    m_frequency->addItem(tr("Каждый день"), int(RecurrenceFrequency::Daily));
    m_frequency->addItem(tr("Каждую неделю"), int(RecurrenceFrequency::Weekly));
    m_frequency->addItem(tr("Каждый месяц"), int(RecurrenceFrequency::Monthly));
    m_frequency->addItem(tr("Каждый год"), int(RecurrenceFrequency::Yearly));
    layout->addWidget(m_frequency);

    m_details = new QWidget(this);
    auto *details = new QVBoxLayout(m_details);
    details->setContentsMargins(0, 0, 0, 0);
    details->setSpacing(6);
    layout->addWidget(m_details);

    auto *intervalBox = new QWidget(m_details);
    auto *intervalLine = row(intervalBox);
    auto *every = new QLabel(tr("Интервал: каждые"), intervalBox);
    m_interval = new QSpinBox(intervalBox);
    m_interval->setObjectName(u"recurrenceInterval"_s);
    m_interval->setAccessibleName(tr("Интервал повторения"));
    m_interval->setMaximum(std::numeric_limits<int>::max()); // the portal's own rules are not cut
    m_interval->setMinimum(1); // INTERVAL: every 1st, 2nd… period; 0 is not a rule
    every->setBuddy(m_interval);
    m_intervalUnit = new QLabel(intervalBox);
    intervalLine->addWidget(every);
    intervalLine->addWidget(m_interval);
    intervalLine->addWidget(m_intervalUnit);
    intervalLine->addStretch(1);
    details->addWidget(intervalBox);

    m_weekRow = new QWidget(m_details);
    auto *weekLine = row(m_weekRow);
    for (int day = 1; day <= kDaysPerWeek; ++day) {
        auto *button = new QPushButton(russian().standaloneDayName(day, QLocale::ShortFormat), m_weekRow);
        button->setObjectName(u"recurrenceDay"_s + QString::number(day));
        button->setAccessibleName(russian().standaloneDayName(day, QLocale::LongFormat));
        button->setCheckable(true);
        connect(button, &QPushButton::toggled, this, &RecurrenceEditor::touch);
        weekLine->addWidget(button);
        m_days.append(button);
    }
    weekLine->addStretch(1);
    details->addWidget(m_weekRow);

    m_monthRow = new QWidget(m_details);
    auto *monthLine = row(m_monthRow);
    m_monthMode = new QComboBox(m_monthRow);
    m_monthMode->setObjectName(u"recurrenceMonthMode"_s);
    m_monthMode->setAccessibleName(tr("День месяца"));
    m_monthMode->addItem(QString(), int(ByDate)); // the text names the start's date (updateTexts)
    m_monthMode->addItem(tr("в день недели"), int(ByWeekday));
    m_ordinal = new QComboBox(m_monthRow);
    m_ordinal->setObjectName(u"recurrenceOrdinal"_s);
    m_ordinal->setAccessibleName(tr("Какой по счёту"));
    m_ordinal->addItem(tr("первый"), 1);
    m_ordinal->addItem(tr("второй"), 2);
    m_ordinal->addItem(tr("третий"), 3);
    m_ordinal->addItem(tr("четвёртый"), 4);
    m_ordinal->addItem(tr("последний"), -1);
    m_weekday = new QComboBox(m_monthRow);
    m_weekday->setObjectName(u"recurrenceWeekday"_s);
    m_weekday->setAccessibleName(tr("День недели"));
    for (int day = 1; day <= kDaysPerWeek; ++day)
        m_weekday->addItem(russian().standaloneDayName(day, QLocale::LongFormat), day);
    monthLine->addWidget(m_monthMode);
    monthLine->addWidget(m_ordinal);
    monthLine->addWidget(m_weekday);
    monthLine->addStretch(1);
    details->addWidget(m_monthRow);

    auto *endBox = new QWidget(m_details);
    auto *endLine = row(endBox);
    auto *endCaption = new QLabel(tr("Окончание"), endBox);
    m_end = new QComboBox(endBox);
    m_end->setObjectName(u"recurrenceEnd"_s);
    m_end->setAccessibleName(tr("Окончание повторения"));
    m_end->addItem(tr("Без конца"), int(Never));
    m_end->addItem(tr("До даты"), int(UntilDate));
    m_end->addItem(tr("Количество повторов"), int(AfterCount));
    endCaption->setBuddy(m_end);
    m_until = new QDateEdit(endBox);
    m_until->setObjectName(u"recurrenceUntil"_s);
    m_until->setAccessibleName(tr("Повторять до"));
    m_until->setCalendarPopup(true);
    m_until->setDisplayFormat(u"dd.MM.yyyy"_s);
    m_count = new QSpinBox(endBox);
    m_count->setObjectName(u"recurrenceCount"_s);
    m_count->setAccessibleName(tr("Количество повторов"));
    m_count->setMaximum(std::numeric_limits<int>::max());
    m_count->setMinimum(1); // COUNT 0 means "not limited by count": that is «Без конца»
    endLine->addWidget(endCaption);
    endLine->addWidget(m_end);
    endLine->addWidget(m_until);
    endLine->addWidget(m_count);
    endLine->addStretch(1);
    details->addWidget(endBox);

    connect(m_frequency, &QComboBox::currentIndexChanged, this, [this] {
        if (m_showing)
            return;
        // A weekly rule starts on the start's weekday.
        const bool anyDay = std::any_of(m_days.cbegin(), m_days.cend(), [](QPushButton *b) { return b->isChecked(); });
        if (frequency() == RecurrenceFrequency::Weekly && !anyDay && m_start.isValid()) {
            m_showing = true;
            m_days.at(m_start.date().dayOfWeek() - 1)->setChecked(true);
            m_showing = false;
        }
        touch();
    });
    connect(m_interval, &QSpinBox::valueChanged, this, &RecurrenceEditor::touch);
    connect(m_monthMode, &QComboBox::currentIndexChanged, this, &RecurrenceEditor::touch);
    connect(m_ordinal, &QComboBox::currentIndexChanged, this, &RecurrenceEditor::touch);
    connect(m_weekday, &QComboBox::currentIndexChanged, this, &RecurrenceEditor::touch);
    connect(m_end, &QComboBox::currentIndexChanged, this, &RecurrenceEditor::touch);
    connect(m_until, &QDateEdit::dateChanged, this, &RecurrenceEditor::touch);
    connect(m_count, &QSpinBox::valueChanged, this, &RecurrenceEditor::touch);
}

void RecurrenceEditor::setRule(const RecurrenceRule &rule, const QDateTime &start)
{
    m_rule = rule;
    m_start = start;
    m_touched = false;
    showRule(rule);
}

void RecurrenceEditor::setStart(const QDateTime &start)
{
    m_start = start;
    // Untouched fields follow the start (the weekday of a new weekly rule, the date of the month).
    if (!m_touched)
        showRule(m_rule);
    else
        updateTexts();
}

void RecurrenceEditor::showRule(const RecurrenceRule &rule)
{
    m_showing = true;
    const QDate startDate = m_start.isValid() ? m_start.date() : QDate::currentDate();
    selectData(m_frequency, int(rule.frequency), QString());
    m_interval->setValue(std::max(1, rule.interval));

    QVector<Qt::DayOfWeek> weekly;
    if (rule.frequency == RecurrenceFrequency::Weekly)
        for (const auto &day : rule.byDay)
            if (day.ordinal == 0)
                weekly.append(day.day);
    if (weekly.isEmpty())
        weekly.append(Qt::DayOfWeek(startDate.dayOfWeek()));
    for (int i = 0; i < m_days.size(); ++i)
        m_days.at(i)->setChecked(weekly.contains(Qt::DayOfWeek(i + 1)));

    const bool byWeekday = rule.frequency == RecurrenceFrequency::Monthly && rule.byDay.size() == 1
                           && rule.byDay.first().ordinal != 0;
    m_monthMode->setCurrentIndex(m_monthMode->findData(int(byWeekday ? ByWeekday : ByDate)));
    const int ordinal = byWeekday ? rule.byDay.first().ordinal : ordinalOf(startDate);
    selectData(m_ordinal, ordinal, QString::number(ordinal));
    const int weekday = byWeekday ? int(rule.byDay.first().day) : startDate.dayOfWeek();
    m_weekday->setCurrentIndex(m_weekday->findData(weekday));

    const EndMode end = rule.count > 0 ? AfterCount : rule.until.isValid() ? UntilDate : Never;
    m_end->setCurrentIndex(m_end->findData(int(end)));
    m_until->setDate(rule.until.isValid() ? rule.until.date() : startDate);
    if (rule.count > 0)
        m_count->setValue(rule.count);
    m_showing = false;
    updateVisibility();
    updateTexts();
}

RecurrenceFrequency RecurrenceEditor::frequency() const
{
    return RecurrenceFrequency(m_frequency->currentData().toInt());
}

void RecurrenceEditor::touch()
{
    if (m_showing)
        return;
    m_touched = true;
    updateVisibility();
    updateTexts();
    emit changed();
}

void RecurrenceEditor::updateVisibility()
{
    const auto freq = frequency();
    m_details->setHidden(freq == RecurrenceFrequency::None);
    m_weekRow->setHidden(freq != RecurrenceFrequency::Weekly);
    m_monthRow->setHidden(freq != RecurrenceFrequency::Monthly);
    const bool byWeekday = m_monthMode->currentData().toInt() == ByWeekday;
    m_ordinal->setHidden(!byWeekday);
    m_weekday->setHidden(!byWeekday);
    const int end = m_end->currentData().toInt();
    m_until->setHidden(end != UntilDate);
    m_count->setHidden(end != AfterCount);
}

void RecurrenceEditor::updateTexts()
{
    const QDate startDate = m_start.isValid() ? m_start.date() : QDate::currentDate();
    m_monthMode->setItemText(m_monthMode->findData(int(ByDate)), tr("%1-го числа").arg(startDate.day()));
    switch (frequency()) {
    case RecurrenceFrequency::Daily: m_intervalUnit->setText(tr("дн.")); break;
    case RecurrenceFrequency::Weekly: m_intervalUnit->setText(tr("нед.")); break;
    case RecurrenceFrequency::Monthly: m_intervalUnit->setText(tr("мес.")); break;
    case RecurrenceFrequency::Yearly: m_intervalUnit->setText(tr("г.")); break;
    case RecurrenceFrequency::None: m_intervalUnit->clear(); break;
    }
}

QDateTime RecurrenceEditor::untilMoment(const QDate &date) const
{
    // The date is what the portal takes (EVENT_RRULE[UNTIL]); the moment is the end of that day.
    if (m_rule.until.isValid() && m_rule.until.date() == date)
        return m_rule.until;
    const QTime endOfDay(23, 59, 59);
    return m_start.isValid() ? QDateTime(date, endOfDay, m_start.timeZone()) : QDateTime(date, endOfDay);
}

RecurrenceRule RecurrenceEditor::fieldsRule() const
{
    RecurrenceRule rule;
    rule.frequency = frequency();
    if (!rule.isRecurring())
        return rule;
    // What the fields do not show stays from the given rule of the same frequency.
    const bool same = rule.frequency == m_rule.frequency;
    rule.interval = m_interval->value();
    if (same)
        rule.byMonth = m_rule.byMonth;
    switch (rule.frequency) {
    case RecurrenceFrequency::Weekly:
        for (int i = 0; i < m_days.size(); ++i)
            if (m_days.at(i)->isChecked())
                rule.byDay.append({Qt::DayOfWeek(i + 1), 0});
        break;
    case RecurrenceFrequency::Monthly:
        if (m_monthMode->currentData().toInt() == ByWeekday)
            rule.byDay = {{Qt::DayOfWeek(m_weekday->currentData().toInt()), m_ordinal->currentData().toInt()}};
        else if (same)
            rule.byMonthDay = m_rule.byMonthDay;
        break;
    case RecurrenceFrequency::Daily:
    case RecurrenceFrequency::Yearly:
        if (same) {
            rule.byDay = m_rule.byDay;
            rule.byMonthDay = m_rule.byMonthDay;
        }
        break;
    case RecurrenceFrequency::None: break;
    }
    switch (m_end->currentData().toInt()) {
    case AfterCount: rule.count = m_count->value(); break;
    case UntilDate: rule.until = untilMoment(m_until->date()); break;
    default: break;
    }
    return rule;
}

RecurrenceRule RecurrenceEditor::rule() const
{
    return m_touched ? fieldsRule() : m_rule;
}

} // namespace bx::ui
