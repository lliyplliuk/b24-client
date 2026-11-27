#include "ui/universal/number_field_editor.h"

#include "ui/task_dialog_controls.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QLocale>

#include <cmath>

namespace bx::ui {

NumberFieldEditor::NumberFieldEditor(const FieldDescriptor &field, QWidget *parent)
    : FieldEditor(field, parent), m_edit(new QLineEdit(this))
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    editor(m_edit);
    m_edit->setAccessibleName(accessibleTitle());
    m_edit->setInputMethodHints(integral() ? Qt::ImhDigitsOnly : Qt::ImhFormattedNumbersOnly);
    m_edit->setPlaceholderText(integral() ? QStringLiteral("Целое число") : QStringLiteral("Число"));
    layout->addWidget(m_edit);
    setFocusProxy(m_edit);
    connect(m_edit, &QLineEdit::textEdited, this, [this] { markEdited(); });
}

QString NumberFieldEditor::normalizedDecimal(const QString &text)
{
    QString out;
    out.reserve(text.size());
    for (const QChar c : text) {
        if (c.isSpace() || c == QChar(0x00A0) || c == QChar(0x202F))
            continue;
        out.append(c == QLatin1Char(',') ? QLatin1Char('.') : c);
    }
    return out;
}

std::optional<qint64> NumberFieldEditor::parseInteger(const QString &text)
{
    bool ok = false;
    const qint64 value = normalizedDecimal(text).toLongLong(&ok);
    if (!ok)
        return std::nullopt;
    return value;
}

std::optional<double> NumberFieldEditor::parseDouble(const QString &text)
{
    const QString plain = normalizedDecimal(text);
    // Only plain decimals: no exponent, no "inf"/"nan" that toDouble would also take.
    for (const QChar c : plain)
        if (!c.isDigit() && c != QLatin1Char('.') && c != QLatin1Char('-') && c != QLatin1Char('+'))
            return std::nullopt;
    bool ok = false;
    const double value = QLocale::c().toDouble(plain, &ok);
    if (!ok || !std::isfinite(value))
        return std::nullopt;
    return value;
}

QString NumberFieldEditor::formatDouble(double value)
{
    return QLocale::c().toString(value, 'f', QLocale::FloatingPointShortest);
}

QString NumberFieldEditor::inputError() const
{
    if (!isEdited() || m_edit->text().trimmed().isEmpty())
        return QString();
    if (integral())
        return parseInteger(m_edit->text()) ? QString() : QStringLiteral("Введите целое число");
    return parseDouble(m_edit->text()) ? QString() : QStringLiteral("Введите число");
}

void NumberFieldEditor::load(const FieldValue &value)
{
    if (value.isEmpty())
        m_edit->clear();
    else
        m_edit->setText(integral() ? QString::number(value.toInteger()) : formatDouble(value.toNumber()));
}

FieldValue NumberFieldEditor::current() const
{
    if (integral()) {
        const std::optional<qint64> number = parseInteger(m_edit->text());
        return number ? FieldValue::integer(*number) : FieldValue::empty(FieldType::Integer);
    }
    const std::optional<double> number = parseDouble(m_edit->text());
    return number ? FieldValue::number(*number) : FieldValue::empty(FieldType::Double);
}

} // namespace bx::ui
