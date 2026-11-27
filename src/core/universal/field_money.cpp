#include "core/universal/field_money.h"

#include <QRegularExpression>

namespace bx {

namespace {

QString normalized(const QString &raw)
{
    static const QRegularExpression decimal(QStringLiteral("^([+-]?)(\\d+)(?:\\.(\\d+))?$"));
    const QRegularExpressionMatch match = decimal.match(raw.trimmed());
    if (!match.hasMatch())
        return QString();
    QString whole = match.captured(2);
    QString fraction = match.captured(3);
    while (whole.size() > 1 && whole.startsWith(QLatin1Char('0')))
        whole.remove(0, 1);
    while (fraction.endsWith(QLatin1Char('0')))
        fraction.chop(1);
    QString out = fraction.isEmpty() ? whole : whole + QLatin1Char('.') + fraction;
    if (match.captured(1) == QLatin1String("-") && out != QLatin1String("0"))
        out.prepend(QLatin1Char('-'));
    return out;
}

// Compares two non-negative canonical decimals.
int compareMagnitudes(const QString &left, const QString &right)
{
    const qsizetype leftPoint = left.indexOf(QLatin1Char('.'));
    const qsizetype rightPoint = right.indexOf(QLatin1Char('.'));
    const QString leftWhole = leftPoint < 0 ? left : left.left(leftPoint);
    const QString rightWhole = rightPoint < 0 ? right : right.left(rightPoint);
    if (leftWhole.size() != rightWhole.size())
        return leftWhole.size() < rightWhole.size() ? -1 : 1;
    if (const int whole = leftWhole.compare(rightWhole); whole != 0)
        return whole < 0 ? -1 : 1;
    const QString leftFraction = leftPoint < 0 ? QString() : left.mid(leftPoint + 1);
    const QString rightFraction = rightPoint < 0 ? QString() : right.mid(rightPoint + 1);
    const int fraction = leftFraction.compare(rightFraction); // no trailing zeros: text order is numeric
    return fraction < 0 ? -1 : (fraction > 0 ? 1 : 0);
}

} // namespace

FieldMoney FieldMoney::fromUserField(const QString &text)
{
    const qsizetype bar = text.indexOf(QLatin1Char('|'));
    if (bar < 0)
        return {text.trimmed(), QString()};
    return {text.left(bar).trimmed(), text.mid(bar + 1).trimmed()};
}

QString FieldMoney::toUserField() const
{
    return currency.isEmpty() ? amount : amount + QLatin1Char('|') + currency;
}

QString FieldMoney::normalizedAmount() const { return normalized(amount); }

int FieldMoney::decimals() const
{
    const QString canonical = normalizedAmount();
    const qsizetype point = canonical.indexOf(QLatin1Char('.'));
    return point < 0 ? 0 : int(canonical.size() - point - 1);
}

int FieldMoney::compareAmounts(const QString &left, const QString &right)
{
    const QString a = normalized(left);
    const QString b = normalized(right);
    if (a.isEmpty() || b.isEmpty()) {
        const int text = left.compare(right);
        return text < 0 ? -1 : (text > 0 ? 1 : 0);
    }
    const bool aNegative = a.startsWith(QLatin1Char('-'));
    const bool bNegative = b.startsWith(QLatin1Char('-'));
    if (aNegative != bNegative)
        return aNegative ? -1 : 1;
    const int magnitude = compareMagnitudes(aNegative ? a.mid(1) : a, bNegative ? b.mid(1) : b);
    return aNegative ? -magnitude : magnitude;
}

bool FieldMoney::operator==(const FieldMoney &other) const
{
    if (currency != other.currency)
        return false;
    const QString a = normalizedAmount();
    const QString b = other.normalizedAmount();
    return a.isEmpty() || b.isEmpty() ? amount == other.amount : a == b;
}

} // namespace bx
