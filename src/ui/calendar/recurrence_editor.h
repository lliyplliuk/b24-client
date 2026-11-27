#pragma once

#include "core/calendar/calendar_models.h"

#include <QDateTime>
#include <QVector>
#include <QWidget>

class QComboBox;
class QDateEdit;
class QLabel;
class QPushButton;
class QSpinBox;

namespace bx::ui {

// Editor of a recurrence rule (RecurrenceRule) inside the event form: how often (day, week, month,
// year) and every how many, the weekdays of a weekly rule, the day of a monthly one (the start's date
// or «N-й день недели», the last one included), and the end: none, a date or a number of times.
// What the fields cannot show (BYMONTHDAY, BYMONTH of a rule from the portal) stays as it came while
// the rule's frequency is not changed; an untouched editor gives back exactly the rule it was given.
// Object names: recurrenceFrequency, recurrenceInterval, recurrenceDay1…7 (Monday…Sunday),
// recurrenceMonthMode, recurrenceOrdinal, recurrenceWeekday, recurrenceEnd, recurrenceUntil, recurrenceCount.
class RecurrenceEditor final : public QWidget {
    Q_OBJECT
public:
    enum MonthMode { ByDate = 0, ByWeekday = 1 };
    enum EndMode { Never = 0, UntilDate = 1, AfterCount = 2 };

    explicit RecurrenceEditor(QWidget *parent = nullptr);

    // start: the event's start, the defaults of a new rule (its weekday, its date) and the zone of UNTIL.
    void setRule(const RecurrenceRule &rule, const QDateTime &start);
    // The event's start moved: a new rule follows it (the weekday, the date of the month).
    void setStart(const QDateTime &start);
    // The rule to send: the given one while the user has not touched the fields, otherwise fieldsRule().
    RecurrenceRule rule() const;
    // The rule as the fields describe it now.
    RecurrenceRule fieldsRule() const;
    bool isTouched() const { return m_touched; }

signals:
    // The user changed a field.
    void changed();

private:
    void buildUi();
    void showRule(const RecurrenceRule &rule);
    void updateVisibility();
    void updateTexts();
    void touch();
    RecurrenceFrequency frequency() const;
    QDateTime untilMoment(const QDate &date) const;

    RecurrenceRule m_rule;
    QDateTime m_start;
    bool m_touched = false;
    bool m_showing = false; // fields are being filled from a rule: their signals are not the user's

    QComboBox *m_frequency = nullptr;
    QWidget *m_details = nullptr;
    QSpinBox *m_interval = nullptr;
    QLabel *m_intervalUnit = nullptr;
    QWidget *m_weekRow = nullptr;
    QVector<QPushButton *> m_days; // Monday…Sunday
    QWidget *m_monthRow = nullptr;
    QComboBox *m_monthMode = nullptr;
    QComboBox *m_ordinal = nullptr;
    QComboBox *m_weekday = nullptr;
    QComboBox *m_end = nullptr;
    QDateEdit *m_until = nullptr;
    QSpinBox *m_count = nullptr;
};

} // namespace bx::ui
