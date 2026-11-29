#include "ui/universal/field_cell_renderer.h"

#include <QRegularExpression>
#include <QTextDocumentFragment>

#include <array>

namespace bx::ui {

namespace {

// A moment of a cell: the culture's date, two spaces, the time.
QString momentFormat(const FieldCellCulture &culture)
{
    return culture.dateFormat + QStringLiteral("  HH:mm");
}

using Renderer = void (*)(const FieldDescriptor &, const FieldValue &, const FieldCellCulture &, FieldCell &);
constexpr int kTypeCount = int(FieldType::Opaque) + 1;

QString listed(const QStringList &parts) { return parts.join(QStringLiteral(", ")); }

// "Анна, ещё 2": the first of several values and how many more there are.
QString firstAndMore(const QString &first, int count)
{
    return count > 1 ? QStringLiteral("%1, ещё %2").arg(first).arg(count - 1) : first;
}

QString oneLine(const QString &text) { return text.simplified(); }

QDateTime inZone(const QDateTime &moment, const QTimeZone &zone)
{
    return zone.isValid() ? moment.toTimeZone(zone) : moment.toLocalTime();
}

QString momentText(const QDateTime &moment, const FieldCellCulture &culture)
{
    return moment.isValid() ? inZone(moment, culture.zone).toString(momentFormat(culture)) : QString();
}

// Groups the digits of a whole part by three with a no-break space, as the client's locale does.
QString grouped(const QString &digits)
{
    QString out;
    const qsizetype size = digits.size();
    for (qsizetype index = 0; index < size; ++index) {
        if (index > 0 && (size - index) % 3 == 0)
            out += QChar(u'\u00A0');
        out += digits.at(index);
    }
    return out;
}

// The amount exactly as stored, digits grouped and the locale's decimal point: money never goes
// through double, and "12.50" keeps its two decimals.
QString amountText(const FieldMoney &money, const QLocale &names)
{
    static const QRegularExpression decimal(QStringLiteral("^([+-]?)(\\d+)(?:\\.(\\d+))?$"));
    const QRegularExpressionMatch match = decimal.match(money.amount.trimmed());
    if (!match.hasMatch())
        return money.amount;
    QString out = grouped(match.captured(2));
    if (!match.captured(3).isEmpty())
        out += names.decimalPoint() + match.captured(3);
    if (match.captured(1) == QLatin1String("-"))
        out.prepend(names.negativeSign());
    return out;
}

QString referenceTitle(const FieldDescriptor &field, const FieldReference &reference)
{
    if (!reference.title.isEmpty())
        return reference.title;
    if (const FieldOption *option = field.option(reference.id); option && !option->title.isEmpty())
        return option->title;
    return reference.id;
}

QString linkTitle(const FieldLink &link) { return link.title.isEmpty() ? link.id : link.title; }

void plainText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &, FieldCell &cell)
{
    QStringList parts;
    for (const QString &text : value.texts())
        parts << oneLine(text);
    cell.text = listed(parts);
}

void htmlText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &, FieldCell &cell)
{
    QStringList parts;
    for (const QString &text : value.texts())
        parts << oneLine(QTextDocumentFragment::fromHtml(text).toPlainText());
    parts.removeAll(QString());
    cell.text = listed(parts);
}

// A type the client does not know: its raw text when the dialect kept one, otherwise a dash, so
// the column never looks broken.
void opaqueText(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture, FieldCell &cell)
{
    plainText(field, value, culture, cell);
    if (cell.text.isEmpty())
        cell.text = QStringLiteral("—");
}

void integerText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &culture, FieldCell &cell)
{
    QStringList parts;
    for (int index = 0; index < value.count(); ++index)
        parts << culture.names.toString(value.toInteger(index));
    cell.text = listed(parts);
    cell.numeric = true;
}

void numberText(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture, FieldCell &cell)
{
    QStringList parts;
    for (int index = 0; index < value.count(); ++index)
        parts << culture.names.toString(value.toNumber(index), 'f',
                                        field.format.precision ? *field.format.precision
                                                               : QLocale::FloatingPointShortest);
    cell.text = listed(parts);
    cell.numeric = true;
}

void booleanText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &, FieldCell &cell)
{
    QStringList parts;
    for (int index = 0; index < value.count(); ++index)
        parts << (value.toBool(index) ? QStringLiteral("Да") : QStringLiteral("Нет"));
    cell.text = listed(parts);
    if (value.count() == 1) { // several values stay words: a row of marks tells nothing
        cell.flag = true;
        cell.check = value.toBool(0);
    }
}

void dateText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &culture, FieldCell &cell)
{
    QStringList parts;
    for (int index = 0; index < value.count(); ++index)
        parts << value.toDate(index).toString(culture.dateFormat);
    cell.text = listed(parts);
}

void dateTimeText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &culture, FieldCell &cell)
{
    QStringList parts;
    for (int index = 0; index < value.count(); ++index)
        parts << momentText(value.toDateTime(index), culture);
    cell.text = listed(parts);
}

void moneyText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &culture, FieldCell &cell)
{
    QStringList parts;
    for (int index = 0; index < value.count(); ++index) {
        const FieldMoney money = value.toMoney(index);
        const QString amount = amountText(money, culture.names);
        parts << (money.currency.isEmpty() ? amount : amount + QChar(u'\u00A0') + money.currency);
    }
    cell.text = listed(parts);
    cell.numeric = true;
}

void fileText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &, FieldCell &cell)
{
    if (value.isEmpty())
        return;
    const FieldFile first = value.toFile();
    cell.text = firstAndMore(first.name.isEmpty() ? QStringLiteral("Файл") : first.name, value.count());
}

void referenceText(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &, FieldCell &cell)
{
    QStringList parts;
    for (int index = 0; index < value.count(); ++index)
        parts << referenceTitle(field, value.toReference(index));
    cell.text = listed(parts);
}

// Enumeration, Status, Category: the option titles; the colour of the first option, if it has one.
void optionText(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture, FieldCell &cell)
{
    referenceText(field, value, culture, cell);
    if (value.isEmpty())
        return;
    if (const FieldOption *option = field.option(value.toId()); option && !option->color.isEmpty()) {
        const QColor color(option->color);
        if (color.isValid())
            cell.color = color;
    }
}

void userText(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &, FieldCell &cell)
{
    if (value.isEmpty())
        return;
    const FieldReference first = value.toReference();
    cell.avatar = true;
    cell.avatarName = referenceTitle(field, first);
    cell.avatarUrl = first.avatar;
    cell.text = firstAndMore(cell.avatarName, value.count());
}

void linkText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &, FieldCell &cell)
{
    QStringList parts;
    for (int index = 0; index < value.count(); ++index)
        parts << linkTitle(value.toLink(index));
    cell.text = listed(parts);
}

void clientText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &, FieldCell &cell)
{
    if (!value.isEmpty())
        cell.text = firstAndMore(linkTitle(value.toLink()), value.count());
}

void multifieldText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &, FieldCell &cell)
{
    if (!value.isEmpty())
        cell.text = firstAndMore(value.toMultifield().value, value.count());
}

void bookingText(const FieldDescriptor &, const FieldValue &value, const FieldCellCulture &culture, FieldCell &cell)
{
    QStringList parts;
    for (int index = 0; index < value.count(); ++index) {
        const FieldBooking slot = value.toBooking(index);
        QString text = momentText(slot.start, culture);
        if (slot.end.isValid()) {
            const QDateTime start = inZone(slot.start, culture.zone);
            const QDateTime end = inZone(slot.end, culture.zone);
            text += start.isValid() && start.date() == end.date()
                ? QStringLiteral("–") + end.toString(QStringLiteral("HH:mm"))
                : QStringLiteral(" – ") + end.toString(momentFormat(culture));
        }
        if (!slot.service.isEmpty())
            text += QStringLiteral(", ") + slot.service;
        parts << text.trimmed();
    }
    cell.text = parts.join(QStringLiteral("; "));
}

// A summary of the parts that are filled, in the order the value holds them.
void compositeText(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture, FieldCell &cell)
{
    QStringList summaries;
    for (int index = 0; index < value.count(); ++index) {
        const FieldComposite parts = value.toComposite(index);
        QStringList texts;
        for (const QString &code : parts.codes()) {
            const FieldValue part = parts.part(code);
            if (part.isEmpty())
                continue;
            const FieldDescriptor *child = field.child(code);
            const QString text = child ? FieldCellRenderer::text(*child, part, culture) : listed(part.texts());
            if (!text.isEmpty())
                texts << text;
        }
        if (!texts.isEmpty())
            summaries << listed(texts);
    }
    cell.text = summaries.join(QStringLiteral("; "));
}

const std::array<Renderer, kTypeCount> &renderers()
{
    static const std::array<Renderer, kTypeCount> table = [] {
        std::array<Renderer, kTypeCount> out{};
        const auto put = [&out](FieldType type, Renderer renderer) { out[size_t(type)] = renderer; };
        put(FieldType::String, &plainText);
        put(FieldType::Text, &plainText);
        put(FieldType::Url, &plainText);
        put(FieldType::Address, &plainText);
        put(FieldType::Html, &htmlText);
        put(FieldType::Opaque, &opaqueText);
        put(FieldType::Integer, &integerText);
        put(FieldType::Double, &numberText);
        put(FieldType::Boolean, &booleanText);
        put(FieldType::Date, &dateText);
        put(FieldType::DateTime, &dateTimeText);
        put(FieldType::Money, &moneyText);
        put(FieldType::File, &fileText);
        put(FieldType::Enumeration, &optionText);
        put(FieldType::Status, &optionText);
        put(FieldType::Category, &optionText);
        put(FieldType::User, &userText);
        put(FieldType::Department, &referenceText);
        put(FieldType::IblockElement, &referenceText);
        put(FieldType::IblockSection, &referenceText);
        put(FieldType::HlblockElement, &referenceText);
        put(FieldType::EntityLink, &linkText);
        put(FieldType::Client, &clientText);
        put(FieldType::Multifield, &multifieldText);
        put(FieldType::ResourceBooking, &bookingText);
        put(FieldType::Composite, &compositeText);
        // A type added to FieldType without a renderer shows as Opaque rather than crashing.
        for (Renderer &renderer : out)
            if (!renderer)
                renderer = &opaqueText;
        return out;
    }();
    return table;
}

} // namespace

FieldCell FieldCellRenderer::render(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture)
{
    FieldCell cell;
    const size_t index = size_t(field.type);
    const Renderer renderer = index < renderers().size() ? renderers()[index] : &opaqueText;
    renderer(field, value, culture, cell);
    const QString title = field.displayTitle();
    const bool blank = value.isEmpty() || cell.text.isEmpty();
    cell.accessibleName = QStringLiteral("%1: %2").arg(title, blank ? QStringLiteral("пусто") : cell.text);
    return cell;
}

QString FieldCellRenderer::text(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture)
{
    return render(field, value, culture).text;
}

} // namespace bx::ui
