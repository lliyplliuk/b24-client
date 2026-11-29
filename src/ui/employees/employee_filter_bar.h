#pragma once

#include "core/employees/employee_filter.h"
#include "core/universal/field_option.h"

#include <QWidget>

class QCheckBox;
class QComboBox;

namespace bx::ui {

// The filters above the employee list: a department (or every one), «В сети», «Отсутствуют». Each
// change emits filterChanged once; setDepartments and clear() change nothing the user chose silently
// except a department that is no longer offered, which falls back to every department.
class EmployeeFilterBar final : public QWidget {
    Q_OBJECT
public:
    explicit EmployeeFilterBar(QWidget *parent = nullptr);

    EmployeeFilter filter() const;
    // The company departments (the schema's department options), in the portal's order.
    void setDepartments(const QVector<FieldOption> &departments);
    // Every department, nobody filtered; no signal (an account switch resets the list itself).
    void clear();
    // Every department, nobody filtered, as one change (filterChanged once): «Сбросить» of the list.
    void reset();

    QComboBox *departmentBox() const { return m_department; }
    QCheckBox *onlineBox() const { return m_online; }
    QCheckBox *absentBox() const { return m_absent; }

signals:
    void filterChanged();

private:
    void changed();

    QComboBox *m_department;
    QCheckBox *m_online;
    QCheckBox *m_absent;
    EmployeeFilter m_last;
};

} // namespace bx::ui
