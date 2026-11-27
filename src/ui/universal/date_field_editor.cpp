#include "ui/universal/date_field_editor.h"

#include "ui/nullable_date_time_input.h"

#include <QCheckBox>
#include <QDateTimeEdit>
#include <QHBoxLayout>

namespace bx::ui {

DateFieldEditor::DateFieldEditor(const FieldDescriptor &field, const FieldCellCulture &culture, QWidget *parent)
    : FieldEditor(field, parent), m_zone(culture.zone),
      m_input(new NullableDateTimeInput(field.displayTitle(), QStringLiteral("Не задано"),
                                        field.type == FieldType::DateTime, this))
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_input);
    m_input->emptyBox()->setAccessibleName(QStringLiteral("%1: не задано").arg(field.displayTitle()));
    if (withTime() && m_zone.isValid())
        m_input->edit()->setToolTip(QStringLiteral("Время в поясе %1").arg(QString::fromUtf8(m_zone.id())));
    setFocusProxy(m_input->edit());
    connect(m_input, &NullableDateTimeInput::changed, this, [this] { markEdited(); });
}

QDateTime DateFieldEditor::shown(const QDateTime &value) const
{
    const QDateTime zoned = m_zone.isValid() ? value.toTimeZone(m_zone) : value.toLocalTime();
    // The edit works in local time: give it the wall clock of the user's zone.
    return QDateTime(zoned.date(), QTime(zoned.time().hour(), zoned.time().minute()));
}

QDateTime DateFieldEditor::moment(const QDateTime &wall) const
{
    const QTime time(wall.time().hour(), wall.time().minute());
    return m_zone.isValid() ? QDateTime(wall.date(), time, m_zone) : QDateTime(wall.date(), time);
}

void DateFieldEditor::load(const FieldValue &value)
{
    m_loadedEmpty = value.isEmpty();
    QDateTime wall;
    if (withTime()) {
        const QDateTime stored = value.toDateTime();
        if (stored.isValid()) {
            wall = shown(stored);
        } else {
            const QDateTime now = shown(QDateTime::currentDateTime());
            wall = QDateTime(now.date(), QTime(now.time().hour(), 0));
        }
    } else {
        const QDate day = value.toDate();
        wall = QDateTime(day.isValid() ? day : QDate::currentDate(), QTime(0, 0));
    }
    m_input->edit()->setDateTime(wall);
    m_input->setEmpty(m_loadedEmpty);
    m_loadedShown = m_input->edit()->dateTime();
}

FieldValue DateFieldEditor::current() const
{
    if (m_input->isEmpty())
        return FieldValue::empty(field().type);
    const QDateTime wall = m_input->edit()->dateTime();
    if (!m_loadedEmpty && wall == m_loadedShown)
        return initialValue();
    if (withTime())
        return FieldValue::dateTime(moment(wall));
    return FieldValue::date(wall.date());
}

} // namespace bx::ui
