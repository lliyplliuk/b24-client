#include "ui/glyph_button.h"
#include "ui/universal/multiple_field_editor.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

namespace bx::ui {

MultipleFieldEditor::MultipleFieldEditor(const FieldDescriptor &field, ItemFactory makeItem, QWidget *parent)
    : FieldEditor(field, parent), m_makeItem(std::move(makeItem)), m_itemsLayout(new QVBoxLayout),
      m_add(new QPushButton(QStringLiteral("Добавить"), this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    m_itemsLayout->setContentsMargins(0, 0, 0, 0);
    m_itemsLayout->setSpacing(4);
    layout->addLayout(m_itemsLayout);
    m_add->setAccessibleName(QStringLiteral("Добавить значение в поле «%1»").arg(accessibleTitle()));
    m_add->setAutoDefault(false);
    layout->addWidget(m_add, 0, Qt::AlignLeft);
    connect(m_add, &QPushButton::clicked, this, &MultipleFieldEditor::addItem);
}

MultipleFieldEditor::Item &MultipleFieldEditor::append(const FieldValue &value)
{
    Item item;
    item.box = new QWidget(this);
    auto *line = new QHBoxLayout(item.box);
    line->setContentsMargins(0, 0, 0, 0);
    line->setSpacing(4);
    item.editor = m_makeItem(item.box);
    item.editor->setValue(value);
    line->addWidget(item.editor, 1);
    item.remove = new GlyphButton(Glyph::Close, QString(), item.box);
    item.remove->setAccessibleName(
        QStringLiteral("Убрать значение %1 из поля «%2»").arg(int(m_items.size()) + 1).arg(accessibleTitle()));
    item.remove->setToolTip(item.remove->accessibleName());
    item.remove->setAutoDefault(false);
    line->addWidget(item.remove, 0, Qt::AlignTop);
    m_itemsLayout->addWidget(item.box);
    QWidget *box = item.box;
    connect(item.editor, &FieldEditor::edited, this, [this] { markEdited(); });
    connect(item.remove, &QPushButton::clicked, this, [this, box] {
        for (int i = 0; i < m_items.size(); ++i)
            if (m_items.at(i).box == box) {
                removeItem(i);
                return;
            }
    });
    m_items.append(item);
    return m_items.last();
}

void MultipleFieldEditor::addItem()
{
    FieldDescriptor single = field();
    single.multiple = false;
    Item &item = append(FieldValue::empty(single.type));
    if (QWidget *target = item.editor->focusTarget())
        target->setFocus();
    m_reshaped = true;
    markEdited();
}

void MultipleFieldEditor::removeItem(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    QWidget *box = m_items.at(index).box;
    m_items.removeAt(index);
    m_itemsLayout->removeWidget(box);
    box->hide();
    box->deleteLater();
    m_reshaped = true;
    QWidget *next = m_add;
    if (!m_items.isEmpty())
        if (QWidget *target = m_items.at(qMin(index, int(m_items.size()) - 1)).editor->focusTarget())
            next = target;
    next->setFocus();
    markEdited();
}

void MultipleFieldEditor::clearItems()
{
    for (const Item &item : m_items) {
        m_itemsLayout->removeWidget(item.box);
        delete item.box;
    }
    m_items.clear();
}

bool MultipleFieldEditor::isEdited() const
{
    if (m_reshaped)
        return true;
    for (const Item &item : m_items)
        if (item.editor->isEdited())
            return true;
    return false;
}

QString MultipleFieldEditor::inputError() const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (const QString error = m_items.at(i).editor->inputError(); !error.isEmpty())
            return m_items.size() > 1 ? QStringLiteral("Значение %1: %2").arg(i + 1).arg(error) : error;
    return QString();
}

QWidget *MultipleFieldEditor::focusTarget() const
{
    for (const Item &item : m_items)
        if (QWidget *target = item.editor->focusTarget())
            return target;
    return m_add;
}

void MultipleFieldEditor::load(const FieldValue &value)
{
    clearItems();
    m_reshaped = false;
    for (int i = 0; i < value.count(); ++i)
        append(value.item(i));
}

FieldValue MultipleFieldEditor::current() const
{
    QVector<FieldValue> items;
    for (const Item &item : m_items)
        items.append(item.editor->value());
    return combine(field().type, items);
}

FieldValue MultipleFieldEditor::combine(FieldType type, const QVector<FieldValue> &items)
{
    QStringList texts;
    QVector<qint64> integers;
    QVector<double> numbers;
    QVector<QDate> dates;
    QVector<QDateTime> moments;
    QVector<FieldMoney> monies;
    QVector<FieldComposite> composites;
    QVector<FieldFile> files;
    QVector<FieldLink> links;
    QVector<FieldMultifieldItem> entries;
    QVector<FieldBooking> bookings;
    QVector<FieldReference> references;
    for (const FieldValue &item : items) {
        for (int i = 0; i < item.count(); ++i) {
            switch (type) {
            case FieldType::String:
            case FieldType::Text:
            case FieldType::Url:
            case FieldType::Html:
            case FieldType::Address:
            case FieldType::Opaque: texts << item.toText(i); break;
            case FieldType::Integer: integers << item.toInteger(i); break;
            case FieldType::Double: numbers << item.toNumber(i); break;
            case FieldType::Boolean: break; // no multiple booleans
            case FieldType::Date: dates << item.toDate(i); break;
            case FieldType::DateTime: moments << item.toDateTime(i); break;
            case FieldType::Money: monies << item.toMoney(i); break;
            case FieldType::File: files << item.toFile(i); break;
            case FieldType::EntityLink:
            case FieldType::Client: links << item.toLink(i); break;
            case FieldType::Multifield: entries << item.toMultifield(i); break;
            case FieldType::ResourceBooking: bookings << item.toBooking(i); break;
            case FieldType::Composite: composites << item.toComposite(i); break;
            case FieldType::Enumeration:
            case FieldType::User:
            case FieldType::Department:
            case FieldType::Status:
            case FieldType::Category:
            case FieldType::IblockElement:
            case FieldType::IblockSection:
            case FieldType::HlblockElement: references << item.toReference(i); break;
            }
        }
    }
    switch (type) {
    case FieldType::String:
    case FieldType::Text:
    case FieldType::Url:
    case FieldType::Html:
    case FieldType::Address:
    case FieldType::Opaque: return FieldValue::texts(texts, type);
    case FieldType::Integer: return FieldValue::integers(integers);
    case FieldType::Double: return FieldValue::numbers(numbers);
    case FieldType::Boolean: return FieldValue::empty(type, true);
    case FieldType::Date: return FieldValue::dates(dates);
    case FieldType::DateTime: return FieldValue::dateTimes(moments);
    case FieldType::Money: return FieldValue::monies(monies);
    case FieldType::File: return FieldValue::files(files);
    case FieldType::EntityLink: return FieldValue::links(links);
    case FieldType::Client: return FieldValue::clients(links);
    case FieldType::Multifield: return FieldValue::multifields(entries);
    case FieldType::ResourceBooking: return FieldValue::bookings(bookings);
    case FieldType::Composite: return FieldValue::composites(composites);
    case FieldType::Enumeration:
    case FieldType::User:
    case FieldType::Department:
    case FieldType::Status:
    case FieldType::Category:
    case FieldType::IblockElement:
    case FieldType::IblockSection:
    case FieldType::HlblockElement: return FieldValue::references(type, references);
    }
    return FieldValue::empty(type, true);
}

} // namespace bx::ui
