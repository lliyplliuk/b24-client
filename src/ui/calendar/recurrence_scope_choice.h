#pragma once

#include "core/calendar/calendar_models.h"

#include <QVector>
#include <QWidget>

class QLabel;

namespace bx::ui {

// The inline choice of how far an action on a recurring event reaches: «Только это / Это и следующие /
// Все» and «Отмена», with an optional title above and a warning below. One look for every place that
// asks it: the event form (a change), the event card (an answer, a deletion) and the calendar grid
// (a drag, a deletion from the menu). A deletion of an event that does not repeat is the same block
// with one «Удалить» (forDelete). Buttons are named <prefix><This|Following|All|Confirm|Cancel>.
class RecurrenceScopeChoice final : public QWidget {
    Q_OBJECT
public:
    struct Option {
        RecurrenceScope scope = RecurrenceScope::This;
        QString text;
        QString nameSuffix; // the button is named <prefix><nameSuffix>
    };

    // The standard options in their order; withThis false leaves out «Только это» (a change of the rule
    // means nothing for one day of a series).
    static QVector<Option> scopeOptions(bool withThis = true);
    // The warning of a change of the whole series that has days changed on their own (seriesHasExceptions).
    static QString exceptionsWarning();

    RecurrenceScopeChoice(const QString &namePrefix, const QString &title, const QVector<Option> &options,
                          QWidget *parent = nullptr);

    // Deleting event: a recurring one asks the scope, a single one asks only to confirm.
    static RecurrenceScopeChoice *forDelete(const CalendarEvent &event, const QString &namePrefix,
                                            QWidget *parent = nullptr);

    // A line under the buttons (in the danger colour); empty hides it.
    void setWarning(const QString &text);
    QString warning() const;
    QVector<RecurrenceScope> scopes() const;

signals:
    void chosen(bx::RecurrenceScope scope);
    void cancelled();

private:
    QVector<RecurrenceScope> m_scopes;
    QLabel *m_warning = nullptr;
};

} // namespace bx::ui
