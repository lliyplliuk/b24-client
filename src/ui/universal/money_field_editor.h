#pragma once

#include "ui/universal/field_editor.h"

class QComboBox;
class QLineEdit;

namespace bx::ui {

// Money: the amount as a decimal string (never through double) and the currency. Currencies come
// from the field settings ("currencies": the list the portal sent, "defaultCurrency"); the
// currency box also takes a code typed by hand.
class MoneyFieldEditor final : public FieldEditor {
public:
    MoneyFieldEditor(const FieldDescriptor &field, QWidget *parent);

    QLineEdit *amountEdit() const { return m_amount; }
    QComboBox *currencyBox() const { return m_currency; }
    QString inputError() const override;

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;

private:
    QString amount() const;
    QString currency() const;
    void selectCurrency(const QString &code);

    QLineEdit *m_amount;
    QComboBox *m_currency;
};

} // namespace bx::ui
