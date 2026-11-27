#include "ui/universal/money_field_editor.h"

#include "ui/task_dialog_controls.h"
#include "ui/universal/number_field_editor.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>

namespace bx::ui {

MoneyFieldEditor::MoneyFieldEditor(const FieldDescriptor &field, QWidget *parent)
    : FieldEditor(field, parent), m_amount(new QLineEdit(this)), m_currency(new QComboBox(this))
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    editor(m_amount);
    m_amount->setAccessibleName(QStringLiteral("%1: сумма").arg(accessibleTitle()));
    m_amount->setPlaceholderText(QStringLiteral("Сумма"));
    m_amount->setInputMethodHints(Qt::ImhFormattedNumbersOnly);
    layout->addWidget(m_amount, 1);
    editor(m_currency);
    m_currency->setEditable(true);
    m_currency->setInsertPolicy(QComboBox::NoInsert);
    m_currency->setAccessibleName(QStringLiteral("%1: валюта").arg(accessibleTitle()));
    for (const QString &code : field.settings.value(QStringLiteral("currencies")).toStringList())
        if (!code.isEmpty() && m_currency->findText(code) < 0)
            m_currency->addItem(code);
    layout->addWidget(m_currency);
    setFocusProxy(m_amount);
    connect(m_amount, &QLineEdit::textEdited, this, [this] { markEdited(); });
    connect(m_currency, &QComboBox::currentTextChanged, this, [this] { markEdited(); });
}

QString MoneyFieldEditor::amount() const { return NumberFieldEditor::normalizedDecimal(m_amount->text()); }

QString MoneyFieldEditor::currency() const { return m_currency->currentText().trimmed().toUpper(); }

void MoneyFieldEditor::selectCurrency(const QString &code)
{
    if (code.isEmpty()) {
        m_currency->setCurrentIndex(-1);
        m_currency->setEditText(QString());
        return;
    }
    int index = m_currency->findText(code);
    if (index < 0) {
        m_currency->addItem(code);
        index = m_currency->count() - 1;
    }
    m_currency->setCurrentIndex(index);
}

QString MoneyFieldEditor::inputError() const
{
    if (!isEdited() || amount().isEmpty())
        return QString();
    if (!FieldMoney{amount(), currency()}.hasValidAmount())
        return QStringLiteral("Введите сумму числом");
    if (currency().isEmpty())
        return QStringLiteral("Укажите валюту");
    return QString();
}

void MoneyFieldEditor::load(const FieldValue &value)
{
    const FieldMoney money = value.toMoney();
    m_amount->setText(money.amount);
    selectCurrency(value.isEmpty() ? field().settings.value(QStringLiteral("defaultCurrency")).toString()
                                   : money.currency);
}

FieldValue MoneyFieldEditor::current() const
{
    if (amount().isEmpty())
        return FieldValue::empty(FieldType::Money);
    return FieldValue::money({amount(), currency()});
}

} // namespace bx::ui
