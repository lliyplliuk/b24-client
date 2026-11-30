#include "ui/universal/field_editor_factory.h"
#include "ui/universal/multiple_field_editor.h"

#include <QApplication>
#include <QPushButton>
#include <QTest>

using namespace bx;
using namespace bx::ui;

// A multiple field of every type keeps what its items hold (empty items dropped), and the item rows
// behave for the user: «×» removes its own row and the focus goes to the next one, the first editable
// item takes the focus.

namespace {

FieldValue combineOf(FieldType type, const QVector<FieldValue> &items)
{
    return MultipleFieldEditor::combine(type, items);
}

} // namespace

class TestMultipleFieldCombine : public QObject {
    Q_OBJECT

private slots:
    void everyTypeCombinesItsItems();
    void removeButtonAndFocus();
};

void TestMultipleFieldCombine::everyTypeCombinesItsItems()
{
    QCOMPARE(combineOf(FieldType::Double, {FieldValue::number(1.5), FieldValue(), FieldValue::number(2)}).count(), 2);
    QVERIFY(combineOf(FieldType::Boolean, {FieldValue::boolean(true)}).isEmpty()); // no multiple booleans
    QCOMPARE(combineOf(FieldType::Date, {FieldValue::date(QDate(2026, 12, 1))}).toDate(), QDate(2026, 12, 1));
    const QDateTime moment(QDate(2026, 12, 1), QTime(9, 0), QTimeZone::utc());
    QCOMPARE(combineOf(FieldType::DateTime, {FieldValue::dateTime(moment)}).toDateTime(), moment);
    QCOMPARE(combineOf(FieldType::Money, {FieldValue::money({QStringLiteral("10"), QStringLiteral("RUB")})}).toMoney().currency,
             QStringLiteral("RUB"));
    QCOMPARE(combineOf(FieldType::File, {FieldValue::file({QStringLiteral("7"), QStringLiteral("a.pdf")})}).toFile().name,
             QStringLiteral("a.pdf"));
    const FieldLink link{QStringLiteral("crm:contact"), QStringLiteral("5"), QStringLiteral("Анна")};
    QCOMPARE(combineOf(FieldType::EntityLink, {FieldValue::link(link)}).type(), FieldType::EntityLink);
    QCOMPARE(combineOf(FieldType::Client, {FieldValue::link(link)}).type(), FieldType::Client);
    QCOMPARE(combineOf(FieldType::Multifield,
                       {FieldValue::multifield({QString(), QStringLiteral("WORK"), QStringLiteral("+7 900")})})
                 .toMultifield().value,
             QStringLiteral("+7 900"));
    FieldBooking booking;
    booking.resourceType = QStringLiteral("user");
    booking.resourceId = QStringLiteral("11");
    booking.start = moment;
    booking.end = moment.addSecs(3600);
    QCOMPARE(combineOf(FieldType::ResourceBooking, {FieldValue::booking(booking)}).toBooking().resourceId, QStringLiteral("11"));
    FieldComposite parts;
    parts.set(QStringLiteral("width"), FieldValue::integer(3));
    QCOMPARE(combineOf(FieldType::Composite, {FieldValue::composite(parts)}).count(), 1);
    QCOMPARE(combineOf(FieldType::User, {FieldValue::reference(FieldType::User, QStringLiteral("11"))}).toId(), QStringLiteral("11"));
    QCOMPARE(combineOf(FieldType::HlblockElement, {FieldValue::reference(FieldType::HlblockElement, QStringLiteral("4"))}).toId(),
             QStringLiteral("4"));
}

void TestMultipleFieldCombine::removeButtonAndFocus()
{
    FieldEditorFactory factory;
    FieldDescriptor tags{QStringLiteral("tags"), QStringLiteral("Метки"), FieldType::String};
    tags.multiple = true;
    std::unique_ptr<FieldEditor> made(factory.create(tags, {}, nullptr));
    auto *editor = dynamic_cast<MultipleFieldEditor *>(made.get());
    QVERIFY(editor);
    editor->show();
    QApplication::setActiveWindow(editor);
    // No items: the focus goes to «Добавить».
    QCOMPARE(editor->focusTarget(), static_cast<QWidget *>(editor->addButton()));
    editor->setValue(FieldValue::texts({QStringLiteral("опт"), QStringLiteral("розница"), QStringLiteral("дилер")},
                                       FieldType::String));
    QCOMPARE(editor->focusTarget(), editor->itemEditor(0)->focusTarget());
    editor->removeButton(1)->click();
    QCOMPARE(editor->itemCount(), 2);
    QCOMPARE(editor->value(), FieldValue::texts({QStringLiteral("опт"), QStringLiteral("дилер")}, FieldType::String));
    QVERIFY(editor->isEdited());
    editor->removeItem(7); // no such item
    QCOMPARE(editor->itemCount(), 2);
    // Loading again replaces the rows.
    editor->setValue(FieldValue::texts({QStringLiteral("один")}, FieldType::String));
    QCOMPARE(editor->itemCount(), 1);
    QVERIFY(!editor->isEdited());
    QVERIFY(editor->inputError().isEmpty());
}

QTEST_MAIN(TestMultipleFieldCombine)
#include "tst_multiple_field_combine.moc"
