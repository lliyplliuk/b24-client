#include "ui/universal/field_error_text.h"

namespace bx::ui {

QString fieldErrorText(const FieldError &error)
{
    if (!error.message.isEmpty())
        return error.message;
    const bool record = error.field.isEmpty();
    switch (error.kind) {
    case FieldErrorKind::None: return QString();
    case FieldErrorKind::UnknownField: return QStringLiteral("Такого поля нет у записи");
    case FieldErrorKind::TypeMismatch:
        return record ? QStringLiteral("Значения не подходят к полям записи") : QStringLiteral("Значение не подходит к полю");
    case FieldErrorKind::MultipleMismatch: return QStringLiteral("Неверное число значений");
    case FieldErrorKind::UnknownOption: return QStringLiteral("Такого варианта нет");
    case FieldErrorKind::Format: return QStringLiteral("Неверный формат значения");
    case FieldErrorKind::Required: return QStringLiteral("Заполните поле");
    case FieldErrorKind::ReadOnly: return QStringLiteral("Поле только для чтения");
    case FieldErrorKind::Immutable: return QStringLiteral("Поле задаётся только при создании");
    case FieldErrorKind::Locked:
        return record ? QStringLiteral("Нет прав на изменение записи") : QStringLiteral("Нет прав на изменение поля");
    case FieldErrorKind::Conflict:
        return record ? QStringLiteral("Запись изменилась — обновите") : QStringLiteral("Поле изменилось на портале");
    case FieldErrorKind::Rejected: return QStringLiteral("Портал не принял значение");
    }
    return QString();
}

} // namespace bx::ui
