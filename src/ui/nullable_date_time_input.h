#pragma once

#include <QWidget>

class QCheckBox;
class QDateTimeEdit;

namespace bx::ui {

// A date (or date and time) that may also be unset: the editor and a check box beside it («Без
// срока», «Не задано»); while the box is checked the editor is disabled. Shared by the task deadline
// (TaskDetailEditor) and the universal date editors (DateFieldEditor). Values are read and written
// on edit() and emptyBox() directly, so each user keeps its own zone and default rules.
class NullableDateTimeInput final : public QWidget {
    Q_OBJECT
public:
    // accessibleName names the editor; emptyText is the box caption and its accessible name.
    NullableDateTimeInput(const QString &accessibleName, const QString &emptyText, bool withTime, QWidget *parent);

    QDateTimeEdit *edit() const { return m_edit; }
    QCheckBox *emptyBox() const { return m_empty; }
    bool isEmpty() const;
    void setEmpty(bool empty);

signals:
    // The date, the time or the box changed.
    void changed();

private:
    QDateTimeEdit *m_edit;
    QCheckBox *m_empty;
};

} // namespace bx::ui
