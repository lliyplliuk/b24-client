#include "ui/task_dates.h"

#include <QDate>
#include <QDateTime>

namespace bx::ui {

QString formatTaskDate(const QString &value)
{
    if (const auto date = QDate::fromString(value, Qt::ISODate); value.size() == 10 && date.isValid())
        return date.toString(QStringLiteral("dd.MM.yyyy"));
    const auto timestamp = QDateTime::fromString(value, Qt::ISODate);
    return timestamp.isValid() ? timestamp.toLocalTime().toString(QStringLiteral("dd.MM.yyyy  HH:mm")) : value;
}

} // namespace bx::ui
