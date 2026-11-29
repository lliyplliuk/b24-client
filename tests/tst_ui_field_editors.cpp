#include "core/universal/demo_records.h"
#include "core/universal/entity_search.h"
#include "core/universal/unavailable_entity_search.h"
#include "ui/entity_picker.h"
#include "ui/nullable_date_time_input.h"
#include "ui/task_description_editor.h"
#include "ui/universal/boolean_field_editor.h"
#include "ui/universal/choice_field_editor.h"
#include "ui/universal/composite_field_editor.h"
#include "ui/universal/date_field_editor.h"
#include "ui/universal/field_editor_factory.h"
#include "ui/universal/file_field_editor.h"
#include "ui/universal/link_field_editor.h"
#include "ui/universal/money_field_editor.h"
#include "ui/universal/multifield_field_editor.h"
#include "ui/universal/multiple_field_editor.h"
#include "ui/universal/number_field_editor.h"
#include "ui/universal/people_field_editor.h"
#include "ui/universal/read_only_field_editor.h"
#include "ui/universal/rich_text_field_editor.h"
#include "ui/universal/text_line_field_editor.h"

#include "key_text.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>
#include <type_traits>

using namespace bx;
using namespace bx::ui;

namespace {

// Answers searches from a fixed list and remembers what it was asked.
class FakeSearch final : public EntitySearch {
public:
    void search(const QStringList &entityTypes, const QString &query, Answer answer) override
    {
        types.append(entityTypes);
        queries.append(query);
        answer(hits, error);
    }

    QVector<EntitySearchHit> hits;
    QString error;
    QVector<QStringList> types;
    QStringList queries;
};

const Record &demoRecord(const QVector<Record> &records, const QString &id)
{
    for (const Record &record : records)
        if (record.id == id)
            return record;
    return records.first();
}

void typeInto(QLineEdit *edit, const QString &text)
{
    edit->selectAll();
    if (text.isEmpty())
        QTest::keyClick(edit, Qt::Key_Backspace);
    else
        typeText(edit, text);
}

FieldValue moscowMoment(int day, int hour, int minute)
{
    return FieldValue::dateTime(QDateTime(QDate(2026, 11, day), QTime(hour, minute), QTimeZone(3 * 3600)));
}

template<typename T> std::unique_ptr<T> made(const FieldEditorFactory &factory, const FieldDescriptor &field,
                                             const FieldEditorContext &context = {})
{
    FieldEditor *editor = factory.create(field, context, nullptr);
    T *typed = dynamic_cast<T *>(editor);
    if (!typed)
        delete editor;
    return std::unique_ptr<T>(typed);
}

} // namespace

class UiFieldEditorsTest : public QObject {
    Q_OBJECT

private slots:
    // Every field of the demo schema (one of every type) gives back exactly what it was loaded
    // with while untouched, and so does an empty value.
    void everyTypeRoundTrips()
    {
        const EntitySchema schema = demoRecordSchema();
        const Record record = demoRecord(demoRecords(schema), QStringLiteral("1"));
        FieldEditorFactory factory;
        FieldEditorContext context;
        context.culture.zone = QTimeZone(3 * 3600);
        for (const FieldDescriptor &field : schema.fields) {
            std::unique_ptr<FieldEditor> editor(factory.create(field, context, nullptr));
            QVERIFY2(editor, qPrintable(field.code));
            const FieldValue value = record.value(field.code);
            editor->setValue(value);
            QVERIFY2(!editor->isEdited(), qPrintable(field.code));
            QVERIFY2(editor->value() == value, qPrintable(field.code));
            QVERIFY2(editor->inputError().isEmpty(), qPrintable(field.code));
            const FieldValue empty = FieldValue::empty(field.type, field.multiple);
            editor->setValue(empty);
            QVERIFY2(editor->value().isEmpty(), qPrintable(field.code));
            editor->setValue(value);
            QVERIFY2(editor->value() == value, qPrintable(field.code));
        }
    }

    void factoryPicksEditorsByType()
    {
        const EntitySchema schema = demoRecordSchema();
        FieldEditorFactory factory;
        const auto is = [&](const char *code, auto *sample) {
            using T = std::remove_pointer_t<decltype(sample)>;
            std::unique_ptr<FieldEditor> editor(factory.create(*schema.field(QString::fromLatin1(code)), {}, nullptr));
            return dynamic_cast<T *>(editor.get()) != nullptr;
        };
        QVERIFY(is("title", static_cast<TextLineFieldEditor *>(nullptr)));
        QVERIFY(is("site", static_cast<TextLineFieldEditor *>(nullptr)));
        QVERIFY(is("address", static_cast<TextLineFieldEditor *>(nullptr)));
        QVERIFY(is("description", static_cast<RichTextFieldEditor *>(nullptr)));
        QVERIFY(is("count", static_cast<NumberFieldEditor *>(nullptr)));
        QVERIFY(is("rating", static_cast<NumberFieldEditor *>(nullptr)));
        QVERIFY(is("amount", static_cast<MoneyFieldEditor *>(nullptr)));
        QVERIFY(is("due", static_cast<DateFieldEditor *>(nullptr)));
        QVERIFY(is("createdAt", static_cast<DateFieldEditor *>(nullptr)));
        QVERIFY(is("paid", static_cast<BooleanFieldEditor *>(nullptr)));
        QVERIFY(is("priority", static_cast<ChoiceFieldEditor *>(nullptr)));
        QVERIFY(is("stage", static_cast<ChoiceFieldEditor *>(nullptr)));
        QVERIFY(is("category", static_cast<ChoiceFieldEditor *>(nullptr)));
        QVERIFY(is("owner", static_cast<PeopleFieldEditor *>(nullptr)));
        QVERIFY(is("observers", static_cast<PeopleFieldEditor *>(nullptr)));
        QVERIFY(is("department", static_cast<LinkFieldEditor *>(nullptr)));
        QVERIFY(is("company", static_cast<LinkFieldEditor *>(nullptr)));
        QVERIFY(is("client", static_cast<LinkFieldEditor *>(nullptr)));
        QVERIFY(is("product", static_cast<LinkFieldEditor *>(nullptr)));
        QVERIFY(is("phone", static_cast<MultifieldFieldEditor *>(nullptr)));
        QVERIFY(is("contract", static_cast<FileFieldEditor *>(nullptr)));
        QVERIFY(is("size", static_cast<CompositeFieldEditor *>(nullptr)));
        QVERIFY(is("booking", static_cast<ReadOnlyFieldEditor *>(nullptr)));
        QVERIFY(is("note", static_cast<ReadOnlyFieldEditor *>(nullptr)));
        QVERIFY(is("legacy", static_cast<ReadOnlyFieldEditor *>(nullptr)));

        // A read-only field is never edited, whatever its type.
        FieldDescriptor locked = *schema.field(QStringLiteral("title"));
        locked.readOnly = true;
        std::unique_ptr<FieldEditor> lockedEditor(factory.create(locked, {}, nullptr));
        QVERIFY(lockedEditor->isReadOnly());

        // A multiple field of an item-by-item type is a list of single editors.
        FieldDescriptor tags{QStringLiteral("tags"), QStringLiteral("Метки"), FieldType::String};
        tags.multiple = true;
        std::unique_ptr<FieldEditor> list(factory.create(tags, {}, nullptr));
        QVERIFY(dynamic_cast<MultipleFieldEditor *>(list.get()));
    }

    void sectionReplacesOneType()
    {
        const EntitySchema schema = demoRecordSchema();
        FieldEditorFactory factory;
        int made = 0;
        factory.setCreator(FieldType::ResourceBooking,
                           [&made](const FieldDescriptor &field, const FieldEditorContext &, QWidget *parent) -> FieldEditor * {
                               ++made;
                               return new TextLineFieldEditor(field, parent);
                           });
        QVERIFY(factory.hasCreator(FieldType::ResourceBooking));
        std::unique_ptr<FieldEditor> booking(factory.create(*schema.field(QStringLiteral("booking")), {}, nullptr));
        QCOMPARE(made, 1);
        QVERIFY(!booking->isReadOnly());
        factory.clearCreator(FieldType::ResourceBooking);
        std::unique_ptr<FieldEditor> again(factory.create(*schema.field(QStringLiteral("booking")), {}, nullptr));
        QVERIFY(again->isReadOnly());
    }

    void readOnlyIsMarked()
    {
        const EntitySchema schema = demoRecordSchema();
        const Record record = demoRecord(demoRecords(schema), QStringLiteral("1"));
        FieldEditorFactory factory;
        for (const char *code : {"booking", "legacy", "note"}) {
            auto editor = made<ReadOnlyFieldEditor>(factory, *schema.field(QString::fromLatin1(code)));
            QVERIFY(editor);
            editor->setValue(record.value(QString::fromLatin1(code)));
            QVERIFY(editor->isReadOnly());
            QVERIFY(!editor->noteLabel()->text().isEmpty());
            QVERIFY(!editor->noteLabel()->isHidden());
            QVERIFY(editor->view());
            QVERIFY(editor->value() == record.value(QString::fromLatin1(code)));
            QVERIFY(!editor->focusTarget());
        }
    }

    void textLine()
    {
        FieldEditorFactory factory;
        auto editor = made<TextLineFieldEditor>(factory, {QStringLiteral("title"), QStringLiteral("Название"), FieldType::String});
        QVERIFY(editor);
        editor->setValue(FieldValue::text(QStringLiteral("Старое"), FieldType::String));
        QSignalSpy edited(editor.get(), &FieldEditor::edited);
        typeInto(editor->lineEdit(), QStringLiteral("  Новое  "));
        QVERIFY(edited.count() > 0);
        QVERIFY(editor->isEdited());
        QCOMPARE(editor->value(), FieldValue::text(QStringLiteral("Новое"), FieldType::String));
        typeInto(editor->lineEdit(), QString());
        QVERIFY(editor->value().isEmpty());
        QCOMPARE(editor->lineEdit()->accessibleName(), QStringLiteral("Название"));
    }

    void richText()
    {
        FieldEditorFactory factory;
        auto editor = made<RichTextFieldEditor>(factory, {QStringLiteral("description"), QStringLiteral("Описание"), FieldType::Text});
        QVERIFY(editor);
        const FieldValue loaded = FieldValue::text(QStringLiteral("Первая строка"), FieldType::Text);
        editor->setValue(loaded);
        QVERIFY(!editor->isEdited());
        QCOMPARE(editor->value(), loaded);
        QCOMPARE(editor->focusTarget()->accessibleName(), QStringLiteral("Описание"));
        typeText(editor->focusTarget(), QStringLiteral("Новый"));
        QVERIFY(editor->isEdited());
        QVERIFY(editor->value().toText().contains(QStringLiteral("Новый")));
        QCOMPARE(editor->value().type(), FieldType::Text);
    }

    void numbers()
    {
        FieldEditorFactory factory;
        auto count = made<NumberFieldEditor>(factory, {QStringLiteral("count"), QStringLiteral("Количество"), FieldType::Integer});
        QVERIFY(count);
        count->setValue(FieldValue::integer(12500));
        QCOMPARE(count->lineEdit()->text(), QStringLiteral("12500"));
        typeInto(count->lineEdit(), QStringLiteral("13 000"));
        QCOMPARE(count->value(), FieldValue::integer(13000));
        QVERIFY(count->inputError().isEmpty());
        typeInto(count->lineEdit(), QStringLiteral("12a"));
        QCOMPARE(count->inputError(), QStringLiteral("Введите целое число"));
        typeInto(count->lineEdit(), QString());
        QVERIFY(count->inputError().isEmpty());
        QVERIFY(count->value().isEmpty());

        auto rating = made<NumberFieldEditor>(factory, {QStringLiteral("rating"), QStringLiteral("Оценка"), FieldType::Double});
        QVERIFY(rating);
        rating->setValue(FieldValue::number(4.5));
        QCOMPARE(rating->lineEdit()->text(), QStringLiteral("4.5"));
        typeInto(rating->lineEdit(), QStringLiteral("3,25"));
        QCOMPARE(rating->value(), FieldValue::number(3.25));
        typeInto(rating->lineEdit(), QStringLiteral("1e5"));
        QCOMPARE(rating->inputError(), QStringLiteral("Введите число"));
        typeInto(rating->lineEdit(), QStringLiteral("inf"));
        QCOMPARE(rating->inputError(), QStringLiteral("Введите число"));
    }

    void money()
    {
        FieldEditorFactory factory;
        FieldDescriptor field{QStringLiteral("amount"), QStringLiteral("Сумма"), FieldType::Money};
        field.settings.insert(QStringLiteral("currencies"), QStringList{QStringLiteral("RUB"), QStringLiteral("USD")});
        field.settings.insert(QStringLiteral("defaultCurrency"), QStringLiteral("RUB"));
        auto editor = made<MoneyFieldEditor>(factory, field);
        QVERIFY(editor);
        editor->setValue(FieldValue::money({QStringLiteral("1250000.50"), QStringLiteral("EUR")}));
        QCOMPARE(editor->amountEdit()->text(), QStringLiteral("1250000.50"));
        QCOMPARE(editor->currencyBox()->currentText(), QStringLiteral("EUR"));
        typeInto(editor->amountEdit(), QStringLiteral("100,5"));
        editor->currencyBox()->setCurrentIndex(editor->currencyBox()->findText(QStringLiteral("USD")));
        QCOMPARE(editor->value(), FieldValue::money({QStringLiteral("100.5"), QStringLiteral("USD")}));
        // Money stays a decimal string: no rounding through double.
        typeInto(editor->amountEdit(), QStringLiteral("0.10000000000000001"));
        QCOMPARE(editor->value().toMoney().amount, QStringLiteral("0.10000000000000001"));
        typeInto(editor->amountEdit(), QStringLiteral("сто"));
        QCOMPARE(editor->inputError(), QStringLiteral("Введите сумму числом"));

        // An empty value starts from the default currency.
        editor->setValue(FieldValue::empty(FieldType::Money));
        QCOMPARE(editor->currencyBox()->currentText(), QStringLiteral("RUB"));
        QVERIFY(editor->value().isEmpty());
        typeInto(editor->amountEdit(), QStringLiteral("10"));
        QCOMPARE(editor->value(), FieldValue::money({QStringLiteral("10"), QStringLiteral("RUB")}));
    }

    void dates()
    {
        FieldEditorFactory factory;
        auto due = made<DateFieldEditor>(factory, {QStringLiteral("due"), QStringLiteral("Срок"), FieldType::Date});
        QVERIFY(due);
        due->setValue(FieldValue::date(QDate(2026, 12, 31)));
        QVERIFY(!due->input()->isEmpty());
        QCOMPARE(due->input()->edit()->date(), QDate(2026, 12, 31));
        due->input()->edit()->setDate(QDate(2027, 2, 3));
        QVERIFY(due->isEdited());
        QCOMPARE(due->value(), FieldValue::date(QDate(2027, 2, 3)));
        due->input()->emptyBox()->setChecked(true);
        QVERIFY(due->value().isEmpty());
        QVERIFY(!due->input()->edit()->isEnabled());

        // An empty date stays empty until the box is cleared.
        due->setValue(FieldValue::empty(FieldType::Date));
        QVERIFY(due->input()->isEmpty());
        QVERIFY(due->value().isEmpty());
        due->input()->emptyBox()->setChecked(false);
        QVERIFY(!due->value().isEmpty());
    }

    void dateTimeInUserZone()
    {
        FieldEditorFactory factory;
        const FieldDescriptor field{QStringLiteral("createdAt"), QStringLiteral("Создано"), FieldType::DateTime};
        FieldEditorContext yekaterinburg;
        yekaterinburg.culture.zone = QTimeZone(5 * 3600);
        auto editor = made<DateFieldEditor>(factory, field, yekaterinburg);
        QVERIFY(editor);
        // 10:00 Moscow is 12:00 in the user's zone (+05:00).
        const FieldValue loaded = moscowMoment(27, 10, 0);
        editor->setValue(loaded);
        QCOMPARE(editor->input()->edit()->time(), QTime(12, 0));
        QCOMPARE(editor->input()->edit()->date(), QDate(2026, 11, 27));
        QCOMPARE(editor->value(), loaded);
        // The user types 14:30 of their zone: that is 12:30 Moscow, the same moment.
        editor->input()->edit()->setTime(QTime(14, 30));
        QVERIFY(editor->isEdited());
        QCOMPARE(editor->value(), moscowMoment(27, 12, 30));
        QCOMPARE(editor->value().toDateTime().offsetFromUtc(), 5 * 3600);
        // Back to the shown time: the loaded moment comes back exactly.
        editor->input()->edit()->setTime(QTime(12, 0));
        QCOMPARE(editor->value(), loaded);
        QCOMPARE(editor->value().toDateTime().offsetFromUtc(), 3 * 3600);
        // Seconds the editor does not show survive an untouched value.
        const FieldValue precise = FieldValue::dateTime(QDateTime(QDate(2026, 11, 27), QTime(10, 0, 42), QTimeZone(3 * 3600)));
        editor->setValue(precise);
        QCOMPARE(editor->value(), precise);
    }

    void boolean()
    {
        FieldEditorFactory factory;
        auto editor = made<BooleanFieldEditor>(factory, {QStringLiteral("paid"), QStringLiteral("Оплачено"), FieldType::Boolean});
        QVERIFY(editor);
        editor->setValue(FieldValue::boolean(true));
        QVERIFY(editor->checkBox()->isChecked());
        editor->checkBox()->click();
        QCOMPARE(editor->value(), FieldValue::boolean(false));
        // Unset stays unset unless the box ends up checked.
        editor->setValue(FieldValue::empty(FieldType::Boolean));
        editor->checkBox()->click();
        editor->checkBox()->click();
        QVERIFY(editor->value().isEmpty());
        editor->checkBox()->click();
        QCOMPARE(editor->value(), FieldValue::boolean(true));
    }

    void choices()
    {
        const EntitySchema schema = demoRecordSchema();
        FieldEditorFactory factory;
        auto stage = made<ChoiceFieldEditor>(factory, *schema.field(QStringLiteral("stage")));
        QVERIFY(stage);
        QVERIFY(stage->comboBox());
        QVERIFY(!stage->listWidget());
        stage->setValue(FieldValue::reference(FieldType::Status, QStringLiteral("NEW")));
        QCOMPARE(stage->comboBox()->currentText(), QStringLiteral("Новая"));
        QCOMPARE(stage->comboBox()->count(), 4); // «Не выбрано» and three stages
        stage->comboBox()->setCurrentIndex(stage->comboBox()->findData(QStringLiteral("WON")));
        QCOMPARE(stage->value(), FieldValue::reference(FieldType::Status, QStringLiteral("WON")));
        QCOMPARE(stage->value().toReference().title, QStringLiteral("Успешна"));
        stage->comboBox()->setCurrentIndex(0);
        QVERIFY(stage->value().isEmpty());

        // An id the options do not know stays selectable.
        stage->setValue(FieldValue::reference(FieldType::Status, FieldReference{QStringLiteral("OLD"), QStringLiteral("Архив")}));
        QCOMPARE(stage->comboBox()->currentText(), QStringLiteral("Архив"));
        QCOMPARE(stage->value().toId(), QStringLiteral("OLD"));

        FieldDescriptor tags = *schema.field(QStringLiteral("priority"));
        tags.multiple = true;
        auto list = made<ChoiceFieldEditor>(factory, tags);
        QVERIFY(list);
        QVERIFY(list->listWidget());
        list->setValue(FieldValue::references(FieldType::Enumeration, QStringList{QStringLiteral("high")}));
        QCOMPARE(list->listWidget()->count(), 2);
        QCOMPARE(list->listWidget()->item(1)->checkState(), Qt::Checked);
        list->listWidget()->item(0)->setCheckState(Qt::Checked);
        QCOMPARE(list->value(), FieldValue::references(FieldType::Enumeration,
                                                       QStringList{QStringLiteral("low"), QStringLiteral("high")}));
    }

    void people()
    {
        const EntitySchema schema = demoRecordSchema();
        const Record record = demoRecord(demoRecords(schema), QStringLiteral("1"));
        FieldEditorFactory factory;
        FakeSearch search;
        search.hits = {{QStringLiteral("user"), QStringLiteral("20"), QStringLiteral("Глеб Носов"), QStringLiteral("Механик")}};
        FieldEditorContext context;
        context.search = &search;
        auto observers = made<PeopleFieldEditor>(factory, *schema.field(QStringLiteral("observers")), context);
        QVERIFY(observers);
        observers->setValue(record.value(QStringLiteral("observers")));
        QCOMPARE(observers->picker()->people().size(), 2);
        QCOMPARE(observers->value(), record.value(QStringLiteral("observers")));

        // A person chosen in the picker becomes part of the value, in order.
        QVector<TaskPerson> people = observers->picker()->people();
        people.append({QStringLiteral("20"), QStringLiteral("Глеб Носов")});
        observers->picker()->setPeople(people);
        QVERIFY(observers->isEdited());
        QCOMPARE(observers->value().ids(), (QStringList{QStringLiteral("11"), QStringLiteral("12"), QStringLiteral("20")}));
        QCOMPARE(observers->value().toReference(2).title, QStringLiteral("Глеб Носов"));
        observers->picker()->setPeople({});
        QVERIFY(observers->value().isEmpty());
        QVERIFY(observers->value().isMultiple());

        // The picker searches people through EntitySearch.
        observers->show();
        QVERIFY(QTest::qWaitForWindowExposed(observers.get()));
        observers->picker()->showInitialSuggestions();
        QTRY_VERIFY(!search.types.isEmpty());
        QCOMPARE(search.types.first(), QStringList{PeopleFieldEditor::entityType()});

        auto owner = made<PeopleFieldEditor>(factory, *schema.field(QStringLiteral("owner")));
        QVERIFY(owner);
        owner->setValue(record.value(QStringLiteral("owner")));
        QCOMPARE(owner->value(), record.value(QStringLiteral("owner")));
        QVERIFY(!owner->value().isMultiple());
        // No search: nothing to type into, the chosen person can still be replaced or removed.
        QVERIFY(!owner->picker()->input()->isEnabled());
    }

    void links()
    {
        const EntitySchema schema = demoRecordSchema();
        const Record record = demoRecord(demoRecords(schema), QStringLiteral("1"));
        FieldEditorFactory factory;
        FakeSearch search;
        search.hits = {{QStringLiteral("crm:company"), QStringLiteral("8"), QStringLiteral("ООО «Колесо»")},
                       {QStringLiteral("crm:deal"), QStringLiteral("9"), QStringLiteral("Чужая сделка")}};
        FieldEditorContext context;
        context.search = &search;

        auto company = made<LinkFieldEditor>(factory, *schema.field(QStringLiteral("company")), context);
        QVERIFY(company);
        company->setValue(record.value(QStringLiteral("company")));
        QCOMPARE(company->chosenList()->count(), 1);
        company->searchEdit()->setText(QStringLiteral("Колесо"));
        company->startSearch();
        QCOMPARE(search.types.last(), QStringList{QStringLiteral("crm:company")});
        QCOMPARE(search.queries.last(), QStringLiteral("Колесо"));
        // Hits of another entity type are not offered.
        QCOMPARE(company->resultList()->count(), 1);
        company->addResult(0);
        // One value: the found company replaces the chosen one.
        QCOMPARE(company->value(), FieldValue::link({QStringLiteral("crm:company"), QStringLiteral("8")}));
        QCOMPARE(company->value().toLink().title, QStringLiteral("ООО «Колесо»"));
        company->removeChosen(0);
        QVERIFY(company->value().isEmpty());

        // Client keeps its order and adds to the end.
        search.hits = {{QStringLiteral("crm:contact"), QStringLiteral("23"), QStringLiteral("Олег Седов")}};
        auto client = made<LinkFieldEditor>(factory, *schema.field(QStringLiteral("client")), context);
        QVERIFY(client);
        client->setValue(record.value(QStringLiteral("client")));
        client->startSearch();
        QCOMPARE(search.types.last(), (QStringList{QStringLiteral("crm:contact"), QStringLiteral("crm:company")}));
        client->addResult(0);
        const FieldValue clients = client->value();
        QCOMPARE(clients.type(), FieldType::Client);
        QCOMPARE(clients.count(), 3);
        QCOMPARE(clients.toLink(0).id, QStringLiteral("21"));
        QCOMPARE(clients.toLink(2), (FieldLink{QStringLiteral("crm:contact"), QStringLiteral("23")}));
        // The same entity is not added twice.
        client->startSearch();
        client->addResult(0);
        QCOMPARE(client->value().count(), 3);

        // Department: a reference found by name.
        search.hits = {{QString(), QStringLiteral("4"), QStringLiteral("Сервис")}};
        auto department = made<LinkFieldEditor>(factory, *schema.field(QStringLiteral("department")), context);
        QVERIFY(department);
        department->setValue(record.value(QStringLiteral("department")));
        QCOMPARE(department->value(), record.value(QStringLiteral("department")));
        department->startSearch();
        QCOMPARE(search.types.last(), QStringList{QStringLiteral("department")});
        department->addResult(0);
        QCOMPARE(department->value(), FieldValue::reference(FieldType::Department, QStringLiteral("4")));

        // Without a search (the stand-in for other entities) the status says so; removal works.
        auto offline = made<LinkFieldEditor>(factory, *schema.field(QStringLiteral("company")));
        QVERIFY(offline);
        offline->setValue(record.value(QStringLiteral("company")));
        offline->startSearch();
        QCOMPARE(offline->searchStatus()->text(), UnavailableEntitySearch::errorText());
        QCOMPARE(offline->resultList()->count(), 0);
        offline->removeChosen(0);
        QVERIFY(offline->value().isEmpty());
        QVERIFY(offline->isEdited());

        // A failed search shows its text.
        search.hits.clear();
        search.error = QStringLiteral("Нет связи");
        department->startSearch();
        QCOMPARE(department->searchStatus()->text(), QStringLiteral("Нет связи"));
    }

    void multifield()
    {
        const EntitySchema schema = demoRecordSchema();
        const Record record = demoRecord(demoRecords(schema), QStringLiteral("1"));
        FieldEditorFactory factory;
        auto phone = made<MultifieldFieldEditor>(factory, *schema.field(QStringLiteral("phone")));
        QVERIFY(phone);
        phone->setValue(record.value(QStringLiteral("phone")));
        QCOMPARE(phone->rowCount(), 2);
        QCOMPARE(phone->valueEdit(1)->text(), QStringLiteral("+7 900 000-00-02"));
        QCOMPARE(phone->typeBox(1)->currentData().toString(), QStringLiteral("MOBILE"));

        typeInto(phone->valueEdit(1), QStringLiteral("+7 900 111-11-11"));
        phone->typeBox(1)->setCurrentIndex(phone->typeBox(1)->findData(QStringLiteral("WORK")));
        phone->addRow();
        QCOMPARE(phone->rowCount(), 3);
        typeInto(phone->valueEdit(2), QStringLiteral("+7 999"));
        phone->removeRow(0);
        const FieldValue value = phone->value();
        QCOMPARE(value.count(), 2);
        // The changed row keeps its portal id; the new one has none.
        QCOMPARE(value.toMultifield(0), (FieldMultifieldItem{QStringLiteral("2"), QStringLiteral("WORK"), QStringLiteral("+7 900 111-11-11")}));
        QCOMPARE(value.toMultifield(1), (FieldMultifieldItem{QString(), QStringLiteral("WORK"), QStringLiteral("+7 999")}));
        // A blank row is dropped.
        phone->addRow();
        QCOMPARE(phone->value().count(), 2);
    }

    void files()
    {
        const EntitySchema schema = demoRecordSchema();
        const Record record = demoRecord(demoRecords(schema), QStringLiteral("1"));
        FieldEditorFactory factory;
        FieldDescriptor field = *schema.field(QStringLiteral("contract"));
        field.multiple = true;
        auto editor = made<FileFieldEditor>(factory, field);
        QVERIFY(editor);
        const FieldValue loaded = FieldValue::files({record.value(QStringLiteral("contract")).toFile()});
        editor->setValue(loaded);
        QCOMPARE(editor->fileList()->count(), 1);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("Смета.txt"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("12345");
        file.close();
        editor->addLocalFiles({path, path});
        QCOMPARE(editor->fileList()->count(), 2);
        const FieldValue value = editor->value();
        QCOMPARE(value.count(), 2);
        QCOMPARE(value.toFile(0).id, QStringLiteral("501"));
        QVERIFY(value.toFile(1).isUpload());
        QCOMPARE(value.toFile(1).localPath, path);
        QCOMPARE(value.toFile(1).name, QStringLiteral("Смета.txt"));
        QCOMPARE(value.toFile(1).size, qint64(5));
        editor->removeFile(0);
        QCOMPARE(editor->value().count(), 1);
        QVERIFY(editor->value().toFile().isUpload());

        // One value: an added file replaces the current one.
        auto single = made<FileFieldEditor>(factory, *schema.field(QStringLiteral("contract")));
        QVERIFY(single);
        single->setValue(record.value(QStringLiteral("contract")));
        single->addLocalFiles({path});
        QVERIFY(!single->value().isMultiple());
        QCOMPARE(single->value().toFile().localPath, path);
        single->removeFile(0);
        QVERIFY(single->value().isEmpty());
    }

    void compositeByParts()
    {
        const EntitySchema schema = demoRecordSchema();
        const Record record = demoRecord(demoRecords(schema), QStringLiteral("1"));
        FieldEditorFactory factory;
        auto size = made<CompositeFieldEditor>(factory, *schema.field(QStringLiteral("size")));
        QVERIFY(size);
        size->setValue(record.value(QStringLiteral("size")));
        auto *width = dynamic_cast<NumberFieldEditor *>(size->part(QStringLiteral("width")));
        QVERIFY(width);
        QCOMPARE(width->lineEdit()->text(), QStringLiteral("120"));
        typeInto(width->lineEdit(), QStringLiteral("130"));
        QVERIFY(size->isEdited());
        const FieldComposite parts = size->value().toComposite();
        QCOMPARE(parts.part(QStringLiteral("width")), FieldValue::integer(130));
        QCOMPARE(parts.part(QStringLiteral("height")), FieldValue::integer(80));
        QCOMPARE(parts.part(QStringLiteral("unit")), FieldValue::text(QStringLiteral("см"), FieldType::String));
        typeInto(width->lineEdit(), QStringLiteral("x"));
        QCOMPARE(size->inputError(), QStringLiteral("Ширина: Введите целое число"));
    }

    void multipleItemByItem()
    {
        FieldEditorFactory factory;
        FieldDescriptor tags{QStringLiteral("tags"), QStringLiteral("Метки"), FieldType::String};
        tags.multiple = true;
        auto editor = made<MultipleFieldEditor>(factory, tags);
        QVERIFY(editor);
        const FieldValue loaded = FieldValue::texts({QStringLiteral("опт"), QStringLiteral("розница")}, FieldType::String);
        editor->setValue(loaded);
        QCOMPARE(editor->itemCount(), 2);
        QCOMPARE(editor->value(), loaded);
        auto *second = dynamic_cast<TextLineFieldEditor *>(editor->itemEditor(1));
        QVERIFY(second);
        typeInto(second->lineEdit(), QStringLiteral("дилер"));
        editor->addItem();
        QCOMPARE(editor->itemCount(), 3);
        typeInto(dynamic_cast<TextLineFieldEditor *>(editor->itemEditor(2))->lineEdit(), QStringLiteral("сервис"));
        editor->removeItem(0);
        QCOMPARE(editor->value(), FieldValue::texts({QStringLiteral("дилер"), QStringLiteral("сервис")}, FieldType::String));
        // An empty item is not a value.
        editor->addItem();
        QCOMPARE(editor->value().count(), 2);

        FieldDescriptor counts{QStringLiteral("counts"), QStringLiteral("Партии"), FieldType::Integer};
        counts.multiple = true;
        auto numbers = made<MultipleFieldEditor>(factory, counts);
        QVERIFY(numbers);
        numbers->setValue(FieldValue::integers({1, 2}));
        typeInto(dynamic_cast<NumberFieldEditor *>(numbers->itemEditor(1))->lineEdit(), QStringLiteral("два"));
        QCOMPARE(numbers->inputError(), QStringLiteral("Значение 2: Введите целое число"));
        QCOMPARE(MultipleFieldEditor::combine(FieldType::Integer, {FieldValue::integer(5), FieldValue(), FieldValue::integer(7)}),
                 FieldValue::integers({5, 7}));
    }

    void nullableDateTimeInput()
    {
        NullableDateTimeInput input(QStringLiteral("Срок задачи"), QStringLiteral("Без срока"), true, nullptr);
        QCOMPARE(input.edit()->accessibleName(), QStringLiteral("Срок задачи"));
        QCOMPARE(input.emptyBox()->text(), QStringLiteral("Без срока"));
        QCOMPARE(input.edit()->displayFormat(), QStringLiteral("dd.MM.yyyy HH:mm"));
        QSignalSpy changed(&input, &NullableDateTimeInput::changed);
        input.emptyBox()->setChecked(true);
        QVERIFY(input.isEmpty());
        QVERIFY(!input.edit()->isEnabled());
        input.setEmpty(false);
        QVERIFY(input.edit()->isEnabled());
        QVERIFY(changed.count() >= 2);
        NullableDateTimeInput day(QStringLiteral("Срок"), QStringLiteral("Не задано"), false, nullptr);
        QCOMPARE(day.edit()->displayFormat(), QStringLiteral("dd.MM.yyyy"));
    }
};

QTEST_MAIN(UiFieldEditorsTest)
#include "tst_ui_field_editors.moc"
