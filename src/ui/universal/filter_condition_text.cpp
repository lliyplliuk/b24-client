#include "ui/universal/filter_condition_text.h"

#include "ui/universal/field_cell_renderer.h"

#include <QStringList>

namespace bx::ui {

namespace {

QString shown(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture,
              const QString &currentUserId)
{
    QStringList parts;
    for (int i = 0; i < value.count(); ++i) {
        const FieldValue one = value.item(i);
        if (value.type() == FieldType::User && !currentUserId.isEmpty() && one.toId() == currentUserId) {
            parts << QStringLiteral("я");
            continue;
        }
        // A date bound of a moment field, a line of a text field: the value knows how it is written.
        FieldDescriptor written = field;
        written.type = one.type();
        written.multiple = false;
        parts << FieldCellRenderer::text(written, one, culture);
    }
    return parts.join(QStringLiteral(", "));
}

QString periodText(FilterPeriod period)
{
    switch (period) {
    case FilterPeriod::Today: return QStringLiteral("сегодня");
    case FilterPeriod::ThisWeek: return QStringLiteral("эта неделя");
    case FilterPeriod::ThisMonth: return QStringLiteral("этот месяц");
    case FilterPeriod::None: break;
    }
    return QString();
}

} // namespace

QString filterConditionText(const FilterCondition &condition, const FieldDescriptor &field,
                            const FieldCellCulture &culture, const QString &currentUserId)
{
    const QString title = field.displayTitle();
    const QString value = shown(field, condition.value, culture, currentUserId);
    switch (condition.op) {
    case FilterOp::Empty: return QStringLiteral("%1: пусто").arg(title);
    case FilterOp::NotEmpty: return QStringLiteral("%1: не пусто").arg(title);
    case FilterOp::AnyOf: return QStringLiteral("%1: %2").arg(title, value);
    case FilterOp::Equals:
        return field.type == FieldType::Boolean ? QStringLiteral("%1: %2").arg(title, value)
                                                : QStringLiteral("%1 = %2").arg(title, value);
    case FilterOp::NotEquals: return QStringLiteral("%1 ≠ %2").arg(title, value);
    case FilterOp::Contains: return QStringLiteral("%1 содержит «%2»").arg(title, value);
    case FilterOp::Range: break;
    }
    if (condition.period != FilterPeriod::None)
        return QStringLiteral("%1: %2").arg(title, periodText(condition.period));
    const QString upper = shown(field, condition.upper, culture, currentUserId);
    if (!value.isEmpty() && !upper.isEmpty())
        return QStringLiteral("%1: от %2 до %3").arg(title, value, upper);
    if (!value.isEmpty())
        return QStringLiteral("%1: от %2").arg(title, value);
    return QStringLiteral("%1: до %2").arg(title, upper);
}

} // namespace bx::ui
