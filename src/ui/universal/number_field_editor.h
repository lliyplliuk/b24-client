#pragma once

#include "ui/universal/field_editor.h"

#include <optional>

class QLineEdit;

namespace bx::ui {

// Integer and Double as typed text: spaces (thousands) are ignored, a comma reads as the decimal
// point. Text that is not a number is an inputError, never a silent zero.
class NumberFieldEditor final : public FieldEditor {
public:
    NumberFieldEditor(const FieldDescriptor &field, QWidget *parent);

    QLineEdit *lineEdit() const { return m_edit; }
    QString inputError() const override;

    // The number in text, normalised as above; nullopt when it is not one. Shared with the amount of
    // MoneyFieldEditor through normalizedDecimal.
    static std::optional<qint64> parseInteger(const QString &text);
    static std::optional<double> parseDouble(const QString &text);
    static QString normalizedDecimal(const QString &text);
    static QString formatDouble(double value);

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;

private:
    bool integral() const { return field().type == FieldType::Integer; }

    QLineEdit *m_edit;
};

} // namespace bx::ui
