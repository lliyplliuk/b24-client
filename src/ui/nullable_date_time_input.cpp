#include "ui/nullable_date_time_input.h"

#include <QCheckBox>
#include <QDateTimeEdit>
#include <QHBoxLayout>

namespace bx::ui {

NullableDateTimeInput::NullableDateTimeInput(const QString &accessibleName, const QString &emptyText, bool withTime,
                                             QWidget *parent)
    : QWidget(parent), m_edit(new QDateTimeEdit(this)), m_empty(new QCheckBox(emptyText, this))
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    m_edit->setObjectName(QStringLiteral("workspaceEditor"));
    m_edit->setAccessibleName(accessibleName);
    m_edit->setDisplayFormat(withTime ? QStringLiteral("dd.MM.yyyy HH:mm") : QStringLiteral("dd.MM.yyyy"));
    m_edit->setCalendarPopup(true);
    layout->addWidget(m_edit, 1);
    m_empty->setAccessibleName(emptyText);
    layout->addWidget(m_empty);
    setFocusProxy(m_edit);
    connect(m_empty, &QCheckBox::toggled, this, [this](bool empty) {
        m_edit->setEnabled(!empty);
        emit changed();
    });
    connect(m_edit, &QDateTimeEdit::dateTimeChanged, this, &NullableDateTimeInput::changed);
}

bool NullableDateTimeInput::isEmpty() const { return m_empty->isChecked(); }

void NullableDateTimeInput::setEmpty(bool empty)
{
    m_empty->setChecked(empty);
    m_edit->setEnabled(!empty);
}

} // namespace bx::ui
