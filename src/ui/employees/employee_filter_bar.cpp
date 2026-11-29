#include "ui/employees/employee_filter_bar.h"

#include "ui/theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QSignalBlocker>

namespace bx::ui {

EmployeeFilterBar::EmployeeFilterBar(QWidget *parent)
    : QWidget(parent), m_department(new QComboBox(this)), m_online(new QCheckBox(QStringLiteral("В сети"), this)),
      m_absent(new QCheckBox(QStringLiteral("Отсутствуют"), this))
{
    setObjectName(QStringLiteral("employeeFilters"));
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(theme::space::M);
    m_department->setAccessibleName(QStringLiteral("Подразделение"));
    m_department->addItem(QStringLiteral("Все подразделения"), QString());
    m_department->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_online->setAccessibleName(QStringLiteral("Только в сети"));
    m_absent->setAccessibleName(QStringLiteral("Только отсутствующие"));
    layout->addWidget(m_department);
    layout->addWidget(m_online);
    layout->addWidget(m_absent);
    layout->addStretch(1);
    connect(m_department, &QComboBox::currentIndexChanged, this, &EmployeeFilterBar::changed);
    connect(m_online, &QCheckBox::toggled, this, &EmployeeFilterBar::changed);
    connect(m_absent, &QCheckBox::toggled, this, &EmployeeFilterBar::changed);
}

EmployeeFilter EmployeeFilterBar::filter() const
{
    EmployeeFilter filter;
    filter.departmentId = m_department->currentData().toString();
    filter.onlineOnly = m_online->isChecked();
    filter.absentOnly = m_absent->isChecked();
    return filter;
}

void EmployeeFilterBar::setDepartments(const QVector<FieldOption> &departments)
{
    const QString chosen = m_department->currentData().toString();
    {
        const QSignalBlocker blocker(m_department);
        m_department->clear();
        m_department->addItem(QStringLiteral("Все подразделения"), QString());
        for (const FieldOption &department : departments)
            m_department->addItem(department.title, department.id);
        const int index = chosen.isEmpty() ? 0 : m_department->findData(chosen);
        m_department->setCurrentIndex(index < 0 ? 0 : index);
    }
    m_department->setEnabled(!departments.isEmpty());
    changed(); // a department that went away: the list follows «every department»
}

void EmployeeFilterBar::clear()
{
    const QSignalBlocker department(m_department);
    const QSignalBlocker online(m_online);
    const QSignalBlocker absent(m_absent);
    m_department->setCurrentIndex(0);
    m_online->setChecked(false);
    m_absent->setChecked(false);
    m_last = EmployeeFilter();
}

void EmployeeFilterBar::reset()
{
    {
        const QSignalBlocker department(m_department);
        const QSignalBlocker online(m_online);
        const QSignalBlocker absent(m_absent);
        m_department->setCurrentIndex(0);
        m_online->setChecked(false);
        m_absent->setChecked(false);
    }
    changed();
}

void EmployeeFilterBar::changed()
{
    const EmployeeFilter current = filter();
    if (current == m_last)
        return;
    m_last = current;
    emit filterChanged();
}

} // namespace bx::ui
