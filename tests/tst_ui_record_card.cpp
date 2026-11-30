#include "core/universal/card_layout.h"
#include "core/universal/demo_records.h"
#include "core/universal/memory_record_source.h"
#include "core/universal/static_schema.h"
#include "ui/task_description_editor.h"
#include "ui/universal/card_extension.h"
#include "ui/universal/card_extension_registry.h"
#include "ui/universal/choice_field_editor.h"
#include "ui/universal/number_field_editor.h"
#include "ui/universal/record_card.h"
#include "ui/universal/text_line_field_editor.h"

#include "key_text.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QLayout>
#include <QPushButton>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTest>
#include <QToolButton>

#include <memory>
#include <utility>

using namespace bx;
using namespace bx::ui;

namespace {

using State = RecordCard::State;

// A source the test answers by hand: answers go through the base class bookkeeping (answer*) or
// straight past it (raw*), to prove the card drops stale answers itself.
class ScriptedSource final : public RecordSource {
public:
    explicit ScriptedSource(EntitySchema schema) : m_schema(std::move(schema)) {}

    quint64 requestSchema() override
    {
        schemaRequests.append(beginRequest());
        return schemaRequests.last();
    }
    quint64 requestPage(const RecordQuery &, const QString &) override { return beginRequest(); }
    quint64 requestRecord(const QString &id) override
    {
        records.append({beginRequest(), id});
        return records.last().first;
    }
    quint64 save(const QString &id, const RecordPatch &patch) override
    {
        saves.append({beginRequest(), id, patch});
        return saves.last().request;
    }
    quint64 remove(const QString &) override { return beginRequest(); }
    void cancel(quint64 request) override
    {
        cancelled.append(request);
        RecordSource::cancel(request);
    }

    void answerSchema()
    {
        const quint64 request = schemaRequests.last();
        if (settle(request))
            emit schemaLoaded(request, m_schema);
    }
    void failSchema(RecordSourceErrorKind kind)
    {
        const quint64 request = schemaRequests.last();
        if (settle(request))
            emit failed({request, QString(), kind, QString()});
    }
    void answerRecord(int index, const Record &record)
    {
        const quint64 request = records.at(index).first;
        if (settle(request))
            emit recordLoaded(request, record);
    }
    void rawRecord(int index, const Record &record) { emit recordLoaded(records.at(index).first, record); }
    void failRecord(int index, RecordSourceErrorKind kind, const QString &detail = QString())
    {
        const auto &[request, id] = records.at(index);
        if (settle(request))
            emit failed({request, id, kind, detail});
    }
    void rawFailRecord(int index, RecordSourceErrorKind kind)
    {
        const auto &[request, id] = records.at(index);
        emit failed({request, id, kind, QString()});
    }
    void changed(const QString &id) { emit recordChanged(id); }
    void answerSave(int index, const Record &record)
    {
        const Save &save = saves.at(index);
        if (settle(save.request))
            emit recordSaved(save.request, save.id, record);
    }
    void rejectSave(int index, const QVector<FieldError> &errors)
    {
        const Save &save = saves.at(index);
        if (settle(save.request))
            emit saveRejected(save.request, save.id, errors);
    }
    void failSave(int index, RecordSourceErrorKind kind)
    {
        const Save &save = saves.at(index);
        if (settle(save.request))
            emit failed({save.request, save.id, kind, QString()});
    }

    struct Save {
        quint64 request = 0;
        QString id;
        RecordPatch patch;
    };
    QVector<Save> saves;
    QVector<quint64> schemaRequests;
    QVector<QPair<quint64, QString>> records;
    QVector<quint64> cancelled;

private:
    EntitySchema m_schema;
};

const Record &demoRecord(const QVector<Record> &records, const QString &id)
{
    for (const Record &record : records)
        if (record.id == id)
            return record;
    return records.first();
}

Record titled(const EntitySchema &schema, const QString &id, const QString &title)
{
    Record record;
    record.id = id;
    record.rights.update = true;
    record.set(*schema.field(QStringLiteral("title")), FieldValue::text(title, FieldType::String));
    return record;
}

// What the test extension saw, kept outside it: the card owns the extension.
struct ExtensionLog {
    QStringList records;
    int clears = 0;
    int widgets = 0;
};

class TestExtension final : public CardExtension {
public:
    TestExtension(QString title, Placement placement, QString anchor, ExtensionLog *log)
        : m_title(std::move(title)), m_placement(placement), m_anchor(std::move(anchor)), m_log(log)
    {
    }

    QString title() const override { return m_title; }
    Placement placement() const override { return m_placement; }
    QString anchorSection() const override { return m_anchor; }
    QWidget *createWidget(QWidget *parent) override
    {
        ++m_log->widgets;
        auto *label = new QLabel(m_title, parent);
        label->setObjectName(QStringLiteral("extension_") + m_title);
        return label;
    }
    void setRecord(const EntitySchema &, const Record &record) override { m_log->records << record.id; }
    void clear() override { ++m_log->clears; }

private:
    QString m_title;
    Placement m_placement;
    QString m_anchor;
    ExtensionLog *m_log;
};

void typeInto(QLineEdit *edit, const QString &text)
{
    edit->selectAll();
    if (text.isEmpty())
        QTest::keyClick(edit, Qt::Key_Backspace);
    else
        typeText(edit, text);
}

QLineEdit *lineOf(RecordCard &card, const QString &code)
{
    if (auto *text = dynamic_cast<TextLineFieldEditor *>(card.fieldEditor(code)))
        return text->lineEdit();
    if (auto *number = dynamic_cast<NumberFieldEditor *>(card.fieldEditor(code)))
        return number->lineEdit();
    return nullptr;
}

QComboBox *comboOf(RecordCard &card, const QString &code)
{
    auto *choice = dynamic_cast<ChoiceFieldEditor *>(card.fieldEditor(code));
    return choice ? choice->comboBox() : nullptr;
}

// A small entity for the form checks: a required title of at most 20 characters, a stage, a close
// reason required from the stage «Успешна», a count of at least 0.
EntitySchema formSchema()
{
    StaticSchema builder({QStringLiteral("demo"), QStringLiteral("lead"), QString()});
    {
        FieldDescriptor &title = builder.add(QStringLiteral("title"), QStringLiteral("Название"), FieldType::String);
        title.required = FieldRequirement::Always;
        title.format.maxLength = 20;
    }
    builder.add(QStringLiteral("stage"), QStringLiteral("Стадия"), FieldType::Status).options = {
        {QStringLiteral("NEW"), QStringLiteral("Новая")},
        {QStringLiteral("WON"), QStringLiteral("Успешна")},
    };
    builder.add(QStringLiteral("closeReason"), QStringLiteral("Причина закрытия"), FieldType::String);
    builder.add(QStringLiteral("count"), QStringLiteral("Количество"), FieldType::Integer).format.minimum = 0;
    builder.add(QStringLiteral("code"), QStringLiteral("Код"), FieldType::String).immutable = true;
    builder.addRequirementRule({QStringLiteral("closeReason"), QStringLiteral("stage"), {QStringLiteral("WON")}});
    builder.setTitleField(QStringLiteral("title"));
    return builder.schema();
}

Record formRecord(const EntitySchema &schema)
{
    Record record;
    record.id = QStringLiteral("1");
    record.rights.update = true;
    record.set(*schema.field(QStringLiteral("title")), FieldValue::text(QStringLiteral("Звонок"), FieldType::String));
    record.set(*schema.field(QStringLiteral("stage")), FieldValue::reference(FieldType::Status, QStringLiteral("NEW")));
    record.set(*schema.field(QStringLiteral("count")), FieldValue::integer(2));
    record.set(*schema.field(QStringLiteral("code")), FieldValue::text(QStringLiteral("L-1"), FieldType::String));
    return record;
}

QStringList texts(const QWidget *view)
{
    QStringList out;
    for (const QLabel *label : view->findChildren<QLabel *>())
        if (!label->text().isEmpty())
            out << label->text();
    return out;
}

} // namespace

class UiRecordCardTest : public QObject {
    Q_OBJECT

private slots:
    void defaultLayoutShowsFilledFields()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordCard card(&source);
        QSignalSpy states(&card, &RecordCard::stateChanged);
        card.open(QStringLiteral("4"));
        QCOMPARE(card.state(), State::Loading);
        QVERIFY(!card.stateLabel()->isHidden());
        QTRY_COMPARE(card.state(), State::Ready);
        QVERIFY(states.count() >= 2);

        QCOMPARE(card.cardLayout(), CardLayout::fromSchema(schema));
        QCOMPARE(card.titleLabel()->text(), QStringLiteral("Обучение механиков"));
        QCOMPARE(card.keyFieldsLabel()->text(), QStringLiteral("Стадия: Новая"));
        // Record 4 fills count, createdAt and stage only; the title is in the header.
        QCOMPARE(card.shownFields(), (QStringList{QStringLiteral("count"), QStringLiteral("createdAt"), QStringLiteral("stage")}));
        QVERIFY(card.sectionBox(CardLayout::mainSectionId()));
        QVERIFY(!card.sectionBox(CardLayout::otherSectionId()));
        QVERIFY(!card.fieldRow(QStringLiteral("title")));
        QVERIFY(!card.fieldRow(QStringLiteral("amount")));
        QVERIFY(texts(card.fieldRow(QStringLiteral("stage"))).contains(QStringLiteral("Новая")));
        QVERIFY(card.stateLabel()->isHidden());
        QVERIFY(card.retryButton()->isHidden());
        QCOMPARE(card.fieldRow(QStringLiteral("stage"))->accessibleName(), QStringLiteral("Стадия: Новая"));
    }

    void givenLayoutAndOtherSection()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordCard card(&source);
        CardLayout layout;
        layout.sections = {
            {QStringLiteral("money"), QStringLiteral("Деньги"), {QStringLiteral("amount"), QStringLiteral("count")}, false},
            {QStringLiteral("people"), QStringLiteral("Люди"), {QStringLiteral("owner"), QStringLiteral("observers")}, true},
        };
        card.setCardLayout(layout);
        card.open(QStringLiteral("1"));
        QTRY_COMPARE(card.state(), State::Ready);

        QCOMPARE(card.cardLayout(), layout.resolved(schema));
        QCOMPARE(card.shownFields().mid(0, 4), (QStringList{QStringLiteral("amount"), QStringLiteral("count"),
                                                            QStringLiteral("owner"), QStringLiteral("observers")}));
        QVERIFY(card.sectionBox(QStringLiteral("money")));
        QVERIFY(card.sectionBox(CardLayout::otherSectionId()));
        QVERIFY(!card.sectionBox(CardLayout::mainSectionId()));
        QVERIFY(card.shownFields().contains(QStringLiteral("stage")));

        // «Люди» opens collapsed; the toggle opens it and the choice survives a refresh.
        QToolButton *people = card.sectionToggle(QStringLiteral("people"));
        QVERIFY(people);
        QVERIFY(!people->isChecked());
        QVERIFY(card.fieldRow(QStringLiteral("owner"))->parentWidget()->isHidden());
        QVERIFY(!card.fieldRow(QStringLiteral("amount"))->parentWidget()->isHidden());
        people->click();
        QVERIFY(!card.fieldRow(QStringLiteral("owner"))->parentWidget()->isHidden());
        card.setShowEmpty(true);
        QVERIFY(card.sectionToggle(QStringLiteral("people"))->isChecked());

        card.clearCardLayout();
        QCOMPARE(card.cardLayout(), CardLayout::fromSchema(schema));
        QVERIFY(card.sectionBox(CardLayout::mainSectionId()));
    }

    void emptyFieldsHiddenUntilAsked()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordCard card(&source);
        card.open(QStringLiteral("4"));
        QTRY_COMPARE(card.state(), State::Ready);
        QVERIFY(!card.fieldRow(QStringLiteral("amount")));
        QVERIFY(!card.showEmpty());

        card.showEmptyToggle()->click();
        QVERIFY(card.showEmpty());
        QWidget *amount = card.fieldRow(QStringLiteral("amount"));
        QVERIFY(amount);
        auto *empty = amount->findChild<QLabel *>(QStringLiteral("cardEmptyValue"));
        QVERIFY(empty);
        QCOMPARE(empty->text(), QStringLiteral("не заполнено"));
        QCOMPARE(empty->accessibleName(), QStringLiteral("Сумма: пусто"));
        int fields = 0;
        for (const FieldDescriptor &field : schema.fields)
            if (field.code != schema.titleField)
                ++fields;
        QCOMPARE(int(card.shownFields().size()), fields);

        card.setShowEmpty(false);
        QVERIFY(!card.showEmptyToggle()->isChecked());
        QVERIFY(!card.fieldRow(QStringLiteral("amount")));
    }

    void rightsHideAndLockFields()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        Record record = demoRecord(demoRecords(schema), QStringLiteral("1"));
        record.rights.hiddenFields = {QStringLiteral("amount")};
        record.rights.lockedFields = {QStringLiteral("count")};
        source.seed({record});
        RecordCard card(&source);
        QSignalSpy edits(&card, &RecordCard::editRequested);
        card.open(QStringLiteral("1"));
        QTRY_COMPARE(card.state(), State::Ready);

        QVERIFY(!card.fieldRow(QStringLiteral("amount")));
        card.setShowEmpty(true);
        QVERIFY(!card.fieldRow(QStringLiteral("amount")));
        QVERIFY(card.fieldRow(QStringLiteral("count"))->property("readOnly").toBool());
        QCOMPARE(card.fieldRow(QStringLiteral("count"))->accessibleDescription(), QStringLiteral("Только чтение"));
        // Opaque is never edited.
        QVERIFY(card.fieldRow(QStringLiteral("legacy"))->property("readOnly").toBool());
        QVERIFY(!card.fieldRow(QStringLiteral("rating"))->property("readOnly").toBool());

        QVERIFY(!card.editButton()->isHidden());
        card.editButton()->click();
        QCOMPARE(edits.count(), 1);
        QCOMPARE(edits.first().first().toString(), QStringLiteral("1"));

        Record viewOnly = record;
        viewOnly.rights.update = false;
        source.put(viewOnly);
        // The edit button is hidden while editing too: wait for the rebuilt row, not for the button.
        QTRY_VERIFY(card.fieldRow(QStringLiteral("rating"))->property("readOnly").toBool());
        QVERIFY(card.editButton()->isHidden());
        QVERIFY(!card.fieldRow(QStringLiteral("amount")));
    }

    void hiddenTitleIsNotShown()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        Record record = demoRecord(demoRecords(schema), QStringLiteral("2"));
        record.rights.hiddenFields = {QStringLiteral("title"), QStringLiteral("stage")};
        source.seed({record});
        RecordCard card(&source);
        card.open(QStringLiteral("2"));
        QTRY_COMPARE(card.state(), State::Ready);
        QCOMPARE(card.titleLabel()->text(), QStringLiteral("Запись 2"));
        QVERIFY(card.keyFieldsLabel()->isHidden());
    }

    void extensionsAreEmbedded()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        ExtensionLog products;
        ExtensionLog timeline;
        ExtensionLog foreign;
        CardExtensionRegistry registry;
        registry.add(schema.entity, [&products] {
            return std::make_unique<TestExtension>(QStringLiteral("Товары"), CardExtension::Placement::AfterSection,
                                                   CardLayout::mainSectionId(), &products);
        });
        registry.add({schema.entity.domain, schema.entity.type, QStringLiteral("category=5")}, [&foreign] {
            return std::make_unique<TestExtension>(QStringLiteral("Чужое"), CardExtension::Placement::Tab, QString(),
                                                   &foreign);
        });
        registry.add(schema.entity, [&timeline] {
            return std::make_unique<TestExtension>(QStringLiteral("История"), CardExtension::Placement::Tab, QString(),
                                                   &timeline);
        });
        QVERIFY(registry.covers(schema.entity));
        QVERIFY(!registry.covers({QStringLiteral("crm"), QStringLiteral("2"), QString()}));

        RecordCard card(&source);
        card.setExtensionRegistry(&registry);
        card.open(QStringLiteral("1"));
        QTRY_COMPARE(card.state(), State::Ready);

        QCOMPARE(card.extensionCount(), 2);
        QCOMPARE(products.widgets, 1);
        QCOMPARE(timeline.widgets, 1);
        QCOMPARE(foreign.widgets, 0);
        QCOMPARE(products.records, QStringList{QStringLiteral("1")});
        QCOMPARE(timeline.records, QStringList{QStringLiteral("1")});

        // The block stands right after its section on the fields page.
        QWidget *block = card.extensionWidget(0)->parentWidget();
        QWidget *main = card.sectionBox(CardLayout::mainSectionId());
        QVERIFY(main);
        QCOMPARE(block->parentWidget(), main->parentWidget());
        QLayout *body = main->parentWidget()->layout();
        QCOMPARE(body->indexOf(block), body->indexOf(main) + 1);
        QVERIFY(!block->isHidden());

        // The tab sits next to the fields page.
        QCOMPARE(card.tabs()->count(), 2);
        QCOMPARE(card.tabs()->tabText(1), QStringLiteral("История"));
        QCOMPARE(card.tabs()->indexOf(card.extensionWidget(1)), 1);
        QVERIFY(card.tabs()->isTabVisible(1));

        // Another record: extensions forget the previous one, then get the new one; widgets stay.
        card.open(QStringLiteral("2"));
        QCOMPARE(products.clears, 1);
        QTRY_COMPARE(card.state(), State::Ready);
        QCOMPARE(products.records, (QStringList{QStringLiteral("1"), QStringLiteral("2")}));
        QCOMPARE(products.widgets, 1);
        QCOMPARE(body->indexOf(block), body->indexOf(card.sectionBox(CardLayout::mainSectionId())) + 1);

        card.reset();
        QCOMPARE(card.extensionCount(), 0);
        QCOMPARE(card.tabs()->count(), 1);
    }

    void loadErrorAndRetry()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordCard card(&source);
        card.open(QStringLiteral("1"));
        QCOMPARE(card.state(), State::Loading);
        QCOMPARE(source.schemaRequests.size(), 1);
        QVERIFY(source.records.isEmpty());

        source.failSchema(RecordSourceErrorKind::Transport);
        QCOMPARE(card.state(), State::Failed);
        QCOMPARE(card.errorText(), QStringLiteral("Нет связи с порталом"));
        QVERIFY(!card.retryButton()->isHidden());

        card.retryButton()->click();
        QCOMPARE(card.state(), State::Loading);
        QCOMPARE(source.schemaRequests.size(), 2);
        source.answerSchema();
        QCOMPARE(source.records.size(), 1);
        QCOMPARE(source.records.first().second, QStringLiteral("1"));

        source.failRecord(0, RecordSourceErrorKind::Portal, QStringLiteral("Ошибка портала"));
        QCOMPARE(card.state(), State::Failed);
        QCOMPARE(card.stateLabel()->text(), QStringLiteral("Ошибка портала"));
        card.retry();
        QCOMPARE(source.records.size(), 2);
        source.answerRecord(1, titled(schema, QStringLiteral("1"), QStringLiteral("Поставка")));
        QCOMPARE(card.state(), State::Ready);
        QCOMPARE(card.titleLabel()->text(), QStringLiteral("Поставка"));
        QVERIFY(card.retryButton()->isHidden());

        // A refresh that fails keeps the record on screen, unless it says the record is gone.
        source.changed(QStringLiteral("1"));
        source.failRecord(2, RecordSourceErrorKind::Transport);
        QCOMPARE(card.state(), State::Failed);
        QVERIFY(card.hasRecord());
        card.reload();
        source.failRecord(3, RecordSourceErrorKind::NotFound);
        QCOMPARE(card.state(), State::Failed);
        QVERIFY(!card.hasRecord());
        QCOMPARE(card.errorText(), QStringLiteral("Запись не найдена или удалена"));
    }

    void staleAnswersAreDropped()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordCard card(&source);
        card.open(QStringLiteral("1"));
        source.answerSchema();
        QCOMPARE(source.records.size(), 1);

        card.open(QStringLiteral("2"));
        QCOMPARE(source.records.size(), 2);
        QVERIFY(source.cancelled.contains(source.records.at(0).first));
        source.rawRecord(0, titled(schema, QStringLiteral("1"), QStringLiteral("Старая")));
        source.rawFailRecord(0, RecordSourceErrorKind::Transport);
        QCOMPARE(card.state(), State::Loading);
        QVERIFY(!card.hasRecord());
        // An answer with another record's id for the current request is not this card's either.
        source.rawRecord(1, titled(schema, QStringLiteral("3"), QStringLiteral("Чужая")));
        QVERIFY(!card.hasRecord());
        QCOMPARE(card.state(), State::Loading);

        card.open(QStringLiteral("2"));
        QVERIFY(source.cancelled.contains(source.records.at(1).first));
        source.answerRecord(2, titled(schema, QStringLiteral("2"), QStringLiteral("Новая")));
        QCOMPARE(card.state(), State::Ready);
        QCOMPARE(card.titleLabel()->text(), QStringLiteral("Новая"));

        // After reset nothing outstanding reaches the card.
        card.reload();
        QCOMPARE(source.records.size(), 4);
        card.reset();
        QCOMPARE(card.state(), State::Idle);
        source.rawRecord(3, titled(schema, QStringLiteral("2"), QStringLiteral("После сброса")));
        QVERIFY(!card.hasRecord());
        QVERIFY(card.titleLabel()->text().isEmpty());
        QVERIFY(card.tabs()->isHidden());
    }

    void refreshesOnSavedAndChanged()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordCard card(&source);
        card.open(QStringLiteral("4"));
        QTRY_COMPARE(card.state(), State::Ready);

        Record changed = demoRecord(demoRecords(schema), QStringLiteral("4"));
        changed.set(*schema.field(QStringLiteral("title")), FieldValue::text(QStringLiteral("Обучение 2.0"), FieldType::String));
        source.put(changed);
        QTRY_COMPARE(card.titleLabel()->text(), QStringLiteral("Обучение 2.0"));
        QCOMPARE(card.state(), State::Ready);

        RecordPatch patch;
        patch.set(QStringLiteral("amount"), FieldValue::money({QStringLiteral("500"), QStringLiteral("RUB")}));
        source.save(QStringLiteral("4"), patch);
        QTRY_VERIFY(card.fieldRow(QStringLiteral("amount")));

        // A change of another record does not touch this one.
        Record other = demoRecord(demoRecords(schema), QStringLiteral("5"));
        other.set(*schema.field(QStringLiteral("title")), FieldValue::text(QStringLiteral("Чужая"), FieldType::String));
        source.put(other);
        QTest::qWait(20);
        QCOMPARE(card.titleLabel()->text(), QStringLiteral("Обучение 2.0"));

        source.remove(QStringLiteral("4"));
        QTRY_COMPARE(card.state(), State::Failed);
        QVERIFY(!card.hasRecord());
    }

    void showsCompositeValuesInFull()
    {
        StaticSchema builder({QStringLiteral("demo"), QStringLiteral("contact"), QString()});
        builder.add(QStringLiteral("title"), QStringLiteral("Имя"), FieldType::String);
        {
            FieldDescriptor &phone = builder.add(QStringLiteral("phone"), QStringLiteral("Телефон"), FieldType::Multifield);
            phone.subtype = QStringLiteral("phone");
            phone.multiple = true;
            phone.valueTypes = {{QStringLiteral("WORK"), QStringLiteral("Рабочий")}, {QStringLiteral("MOBILE"), QStringLiteral("Мобильный")}};
        }
        builder.add(QStringLiteral("client"), QStringLiteral("Клиент"), FieldType::Client).multiple = true;
        builder.add(QStringLiteral("files"), QStringLiteral("Файлы"), FieldType::File).multiple = true;
        builder.add(QStringLiteral("observers"), QStringLiteral("Наблюдатели"), FieldType::User).multiple = true;
        builder.add(QStringLiteral("description"), QStringLiteral("Описание"), FieldType::Text);
        {
            FieldDescriptor &size = builder.add(QStringLiteral("size"), QStringLiteral("Габариты"), FieldType::Composite);
            size.children.push_back(FieldDescriptor{QStringLiteral("width"), QStringLiteral("Ширина"), FieldType::Integer});
            size.children.push_back(FieldDescriptor{QStringLiteral("unit"), QStringLiteral("Единица"), FieldType::String});
        }
        builder.setTitleField(QStringLiteral("title"));
        const EntitySchema schema = builder.schema();

        Record record;
        record.id = QStringLiteral("7");
        const auto field = [&schema](const char *code) -> const FieldDescriptor & {
            return *schema.field(QString::fromLatin1(code));
        };
        QVERIFY(record.set(field("title"), FieldValue::text(QStringLiteral("Иван"), FieldType::String)));
        QVERIFY(record.set(field("phone"), FieldValue::multifields({
            {QStringLiteral("1"), QStringLiteral("WORK"), QStringLiteral("+7 495 000-00-01")},
            {QStringLiteral("2"), QStringLiteral("MOBILE"), QStringLiteral("+7 900 000-00-02")}})));
        QVERIFY(record.set(field("client"), FieldValue::clients({
            {QStringLiteral("crm:company"), QStringLiteral("7"), QStringLiteral("ООО «Вело»"), {}, QUrl(QStringLiteral("https://portal.example/crm/company/details/7/"))},
            {QStringLiteral("crm:contact"), QStringLiteral("21"), QStringLiteral("Иван Петров")}})));
        QVERIFY(record.set(field("files"), FieldValue::files({
            {QStringLiteral("501"), QStringLiteral("Договор.pdf"), QUrl(QStringLiteral("https://portal.example/disk/501"))},
            {QStringLiteral("502"), QStringLiteral("Акт.docx"), QUrl(QStringLiteral("https://portal.example/disk/502"))}})));
        QVERIFY(record.set(field("observers"), FieldValue::references(FieldType::User, QVector<FieldReference>{
            {QStringLiteral("11"), QStringLiteral("Борис Орлов")}, {QStringLiteral("12"), QStringLiteral("Вера Ким")}})));
        const QString description = QStringLiteral("[B]Важно[/B]: позвонить до пятницы");
        QVERIFY(record.set(field("description"), FieldValue::text(description, FieldType::Text)));
        FieldComposite size;
        size.set(QStringLiteral("width"), FieldValue::integer(120));
        size.set(QStringLiteral("unit"), FieldValue::text(QStringLiteral("см"), FieldType::String));
        QVERIFY(record.set(field("size"), FieldValue::composite(size)));

        MemoryRecordSource source(schema, 0);
        source.seed({record});
        RecordCard card(&source);
        QSignalSpy links(&card, &RecordCard::linkActivated);
        card.open(QStringLiteral("7"));
        QTRY_COMPARE(card.state(), State::Ready);

        const auto value = [&card](const char *code) {
            QWidget *row = card.fieldRow(QString::fromLatin1(code));
            return row ? row->findChild<QWidget *>(QStringLiteral("cardValue")) : nullptr;
        };

        QWidget *phones = value("phone");
        QVERIFY(phones);
        QCOMPARE(phones->property("itemCount").toInt(), 2);
        const QStringList phoneTexts = texts(phones);
        QVERIFY(phoneTexts.contains(QStringLiteral("+7 495 000-00-01 (Рабочий)")));
        QVERIFY(phoneTexts.contains(QStringLiteral("+7 900 000-00-02 (Мобильный)")));

        QWidget *clients = value("client");
        QCOMPARE(clients->property("itemCount").toInt(), 2);
        QCOMPARE(clients->accessibleName(), QStringLiteral("Клиент: ООО «Вело», Иван Петров"));
        QLabel *company = nullptr;
        for (QLabel *label : clients->findChildren<QLabel *>())
            if (label->accessibleName() == QStringLiteral("ООО «Вело»"))
                company = label;
        QVERIFY(company);
        QCOMPARE(company->textFormat(), Qt::RichText);
        emit company->linkActivated(QStringLiteral("https://portal.example/crm/company/details/7/"));
        QCOMPARE(links.count(), 1);
        QCOMPARE(links.first().first().toUrl(), QUrl(QStringLiteral("https://portal.example/crm/company/details/7/")));

        QWidget *files = value("files");
        QCOMPARE(files->property("itemCount").toInt(), 2);
        int fileLinks = 0;
        for (QLabel *label : files->findChildren<QLabel *>())
            if (label->property("linkUrl").toUrl().isValid())
                ++fileLinks;
        QCOMPARE(fileLinks, 2);

        QWidget *people = value("observers");
        QCOMPARE(people->property("itemCount").toInt(), 2);
        QVERIFY(texts(people).contains(QStringLiteral("Борис Орлов")));
        QVERIFY(texts(people).contains(QStringLiteral("Вера Ким")));

        auto *editor = card.fieldRow(QStringLiteral("description"))->findChild<TaskDescriptionEditor *>(QStringLiteral("cardDescription"));
        QVERIFY(editor);
        QCOMPARE(editor->bbCode(), description);

        const QStringList parts = texts(value("size"));
        QVERIFY(parts.contains(QStringLiteral("Ширина: 120")));
        QVERIFY(parts.contains(QStringLiteral("Единица: см")));
    }

    void editSendsOnlyChangedFieldsWithExpect()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordCard card(&source);
        QSignalSpy editing(&card, &RecordCard::editingChanged);
        card.open(QStringLiteral("1"));
        source.answerSchema();
        const Record record = demoRecord(demoRecords(schema), QStringLiteral("1"));
        source.answerRecord(0, record);
        QCOMPARE(card.state(), State::Ready);

        card.editButton()->click();
        QVERIFY(card.isEditing());
        QCOMPARE(editing.count(), 1);
        QVERIFY(card.editButton()->isHidden());
        QVERIFY(!card.saveButton()->isHidden());
        QVERIFY(!card.cancelButton()->isHidden());
        // The title gets its editor in the form; Opaque stays a view.
        QVERIFY(card.fieldEditor(QStringLiteral("title")));
        QVERIFY(!card.fieldEditor(QStringLiteral("legacy")));
        QVERIFY(card.fieldRow(QStringLiteral("legacy"))->property("readOnly").toBool());
        QVERIFY(card.fieldRow(QStringLiteral("count"))->property("editing").toBool());

        typeInto(lineOf(card, QStringLiteral("count")), QStringLiteral("13"));
        QVERIFY(card.hasUnsavedChanges());
        card.saveButton()->click();
        QCOMPARE(source.saves.size(), 1);
        const ScriptedSource::Save &sent = source.saves.first();
        QCOMPARE(sent.id, QStringLiteral("1"));
        QCOMPARE(sent.patch.changed().keys(), QStringList{QStringLiteral("count")});
        QCOMPARE(sent.patch.value(QStringLiteral("count")), FieldValue::integer(13));
        QVERIFY(sent.patch.expected(QStringLiteral("count")).has_value());
        QCOMPARE(*sent.patch.expected(QStringLiteral("count")), FieldValue::integer(12500));
        QVERIFY(card.isSaving());
        QVERIFY(!card.saveButton()->isEnabled());
        QCOMPARE(card.formMessageLabel()->text(), QStringLiteral("Сохранение…"));
        // A second click while saving sends nothing.
        card.save();
        QCOMPARE(source.saves.size(), 1);

        Record saved = record;
        saved.set(*schema.field(QStringLiteral("count")), FieldValue::integer(13));
        source.answerSave(0, saved);
        QVERIFY(!card.isEditing());
        QVERIFY(!card.isSaving());
        QCOMPARE(card.record().value(QStringLiteral("count")), FieldValue::integer(13));
        QVERIFY(!card.fieldEditor(QStringLiteral("count")));
        QVERIFY(card.saveButton()->isHidden());
        QVERIFY(card.formMessageLabel()->isHidden());
    }

    void saveWithoutChangesOnlyLeavesEditing()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordCard card(&source);
        card.open(QStringLiteral("1"));
        source.answerSchema();
        source.answerRecord(0, demoRecord(demoRecords(schema), QStringLiteral("1")));
        card.beginEdit();
        QVERIFY(card.isEditing());
        QVERIFY(!card.hasUnsavedChanges());
        card.save();
        QVERIFY(source.saves.isEmpty());
        QVERIFY(!card.isEditing());
    }

    void cancelReturnsValues()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordCard card(&source);
        card.open(QStringLiteral("1"));
        QTRY_COMPARE(card.state(), State::Ready);
        card.beginEdit();
        typeInto(lineOf(card, QStringLiteral("count")), QStringLiteral("7"));
        card.cancelButton()->click();
        QVERIFY(!card.isEditing());
        QVERIFY(!card.fieldEditor(QStringLiteral("count")));
        QCOMPARE(card.record().value(QStringLiteral("count")), FieldValue::integer(12500));
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("count")), FieldValue::integer(12500));
        card.beginEdit();
        QCOMPARE(card.fieldEditor(QStringLiteral("count"))->value(), FieldValue::integer(12500));
        QCOMPARE(lineOf(card, QStringLiteral("count"))->text(), QStringLiteral("12500"));
    }

    void errorsStayAtTheirFields()
    {
        const EntitySchema schema = formSchema();
        MemoryRecordSource source(schema, 0);
        source.seed({formRecord(schema)});
        RecordCard card(&source);
        card.open(QStringLiteral("1"));
        QTRY_COMPARE(card.state(), State::Ready);
        card.beginEdit();
        QVERIFY(card.fieldRow(QStringLiteral("title"))->property("required").toBool());
        QVERIFY(card.fieldRow(QStringLiteral("title"))->findChild<QLabel *>(QStringLiteral("cardFieldTitle"))->text().endsWith(QStringLiteral(" *")));

        typeInto(lineOf(card, QStringLiteral("title")), QString());
        typeInto(lineOf(card, QStringLiteral("count")), QStringLiteral("12a"));
        card.save();
        QVERIFY(!card.isSaving());
        QVERIFY(card.isEditing());
        QVERIFY(card.fieldErrors().contains(FieldError{QStringLiteral("title"), FieldErrorKind::Required, QString()}));
        QVERIFY(card.fieldErrors().contains(FieldError{QStringLiteral("count"), FieldErrorKind::Format, QStringLiteral("Введите целое число")}));
        QCOMPARE(card.fieldErrorLabel(QStringLiteral("title"))->text(), QStringLiteral("Заполните поле"));
        QVERIFY(!card.fieldErrorLabel(QStringLiteral("title"))->isHidden());
        QCOMPARE(card.fieldErrorLabel(QStringLiteral("count"))->text(), QStringLiteral("Введите целое число"));
        QVERIFY(card.fieldRow(QStringLiteral("title"))->property("invalid").toBool());
        QCOMPARE(card.fieldEditor(QStringLiteral("title"))->errorText(), QStringLiteral("Заполните поле"));
        QCOMPARE(lineOf(card, QStringLiteral("title"))->accessibleDescription(), QStringLiteral("Ошибка: Заполните поле"));
        QVERIFY(card.fieldErrorLabel(QStringLiteral("closeReason"))->isHidden());

        // Format from the schema: too long, below the minimum.
        typeInto(lineOf(card, QStringLiteral("title")), QStringLiteral("Очень длинное название лида"));
        QVERIFY(card.fieldErrorLabel(QStringLiteral("title"))->isHidden());
        typeInto(lineOf(card, QStringLiteral("count")), QStringLiteral("-1"));
        card.save();
        QVERIFY(card.fieldErrors().contains(FieldError{QStringLiteral("title"), FieldErrorKind::Format, QString()}));
        QVERIFY(card.fieldErrors().contains(FieldError{QStringLiteral("count"), FieldErrorKind::Format, QString()}));
        QCOMPARE(card.fieldErrorLabel(QStringLiteral("title"))->text(), QStringLiteral("Неверный формат значения"));
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("count")), FieldValue::integer(2));

        // The source refuses a value: its text lands under the field, a record error above the form.
        typeInto(lineOf(card, QStringLiteral("title")), QStringLiteral("Звонок клиенту"));
        typeInto(lineOf(card, QStringLiteral("count")), QStringLiteral("3"));
        source.rejectNextSave({{QStringLiteral("count"), FieldErrorKind::Rejected, QStringLiteral("Слишком много")},
                               {QString(), FieldErrorKind::Rejected, QStringLiteral("Лид закрыт")}});
        card.save();
        QVERIFY(card.isSaving());
        QTRY_VERIFY(!card.isSaving());
        QVERIFY(card.isEditing());
        QCOMPARE(card.fieldErrorLabel(QStringLiteral("count"))->text(), QStringLiteral("Слишком много"));
        QCOMPARE(card.formMessageLabel()->text(), QStringLiteral("Лид закрыт"));
        QVERIFY(!card.formMessageLabel()->isHidden());
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("count")), FieldValue::integer(2));

        // Now it goes through.
        card.save();
        QTRY_VERIFY(!card.isEditing());
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("title")),
                 FieldValue::text(QStringLiteral("Звонок клиенту"), FieldType::String));
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("count")), FieldValue::integer(3));
    }

    void stageRuleRequiresField()
    {
        const EntitySchema schema = formSchema();
        MemoryRecordSource source(schema, 0);
        source.seed({formRecord(schema)});
        RecordCard card(&source);
        card.open(QStringLiteral("1"));
        QTRY_COMPARE(card.state(), State::Ready);
        card.beginEdit();
        QVERIFY(!card.fieldRow(QStringLiteral("closeReason"))->property("required").toBool());

        QComboBox *stage = comboOf(card, QStringLiteral("stage"));
        QVERIFY(stage);
        stage->setCurrentIndex(stage->findData(QStringLiteral("WON")));
        card.save();
        QVERIFY(!card.isSaving());
        QCOMPARE(card.fieldErrors().size(), 1);
        QVERIFY(card.fieldErrors().first() == (FieldError{QStringLiteral("closeReason"), FieldErrorKind::Required, QString()}));
        QCOMPARE(card.fieldErrorLabel(QStringLiteral("closeReason"))->text(), QStringLiteral("Заполните поле"));

        typeInto(lineOf(card, QStringLiteral("closeReason")), QStringLiteral("Договор подписан"));
        QVERIFY(card.fieldErrors().isEmpty());
        card.save();
        QTRY_VERIFY(!card.isEditing());
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("stage")).toId(), QStringLiteral("WON"));
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("closeReason")),
                 FieldValue::text(QStringLiteral("Договор подписан"), FieldType::String));
        // Back in the form the reason is now marked required: the stage asks for it.
        card.beginEdit();
        QVERIFY(card.fieldRow(QStringLiteral("closeReason"))->property("required").toBool());
    }

    void conflictAsksToRefresh()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordCard card(&source);
        card.open(QStringLiteral("1"));
        QTRY_COMPARE(card.state(), State::Ready);
        card.beginEdit();
        typeInto(lineOf(card, QStringLiteral("count")), QStringLiteral("13"));
        typeInto(lineOf(card, QStringLiteral("rating")), QStringLiteral("5"));

        // Someone changed the count on the portal; no pull reached the card.
        Record portal = *source.record(QStringLiteral("1"));
        portal.set(*schema.field(QStringLiteral("count")), FieldValue::integer(99));
        source.seed({portal});

        card.save();
        QTRY_VERIFY(!card.isSaving());
        QVERIFY(card.isEditing());
        QCOMPARE(card.formMessageLabel()->text(), QStringLiteral("Запись изменилась — обновите"));
        QVERIFY(!card.refreshButton()->isHidden());
        QCOMPARE(card.fieldErrorLabel(QStringLiteral("count"))->text(), QStringLiteral("Поле изменилось на портале"));
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("rating")), FieldValue::number(4.5));

        card.refreshButton()->click();
        QTRY_COMPARE(card.fieldEditor(QStringLiteral("count"))->value(), FieldValue::integer(99));
        QVERIFY(card.isEditing());
        // The count that changed on the portal is the portal's now; the rating typed stays.
        QCOMPARE(card.fieldEditor(QStringLiteral("rating"))->value(), FieldValue::number(5));
        QVERIFY(card.refreshButton()->isHidden());
        QVERIFY(card.fieldErrorLabel(QStringLiteral("count"))->isHidden());

        card.save();
        QTRY_VERIFY(!card.isEditing());
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("rating")), FieldValue::number(5));
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("count")), FieldValue::integer(99));
    }

    void refreshWhileEditingKeepsTyping()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordCard card(&source);
        card.open(QStringLiteral("1"));
        QTRY_COMPARE(card.state(), State::Ready);
        card.beginEdit();
        typeInto(lineOf(card, QStringLiteral("count")), QStringLiteral("13"));

        Record portal = *source.record(QStringLiteral("1"));
        portal.set(*schema.field(QStringLiteral("title")), FieldValue::text(QStringLiteral("Поставка самокатов"), FieldType::String));
        source.put(portal);
        QTRY_COMPARE(card.fieldEditor(QStringLiteral("title"))->value(),
                     FieldValue::text(QStringLiteral("Поставка самокатов"), FieldType::String));
        QVERIFY(card.isEditing());
        QCOMPARE(card.fieldEditor(QStringLiteral("count"))->value(), FieldValue::integer(13));
        QCOMPARE(lineOf(card, QStringLiteral("count"))->text(), QStringLiteral("13"));

        card.save();
        QTRY_VERIFY(!card.isEditing());
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("count")), FieldValue::integer(13));
        QCOMPARE(source.record(QStringLiteral("1"))->value(QStringLiteral("title")),
                 FieldValue::text(QStringLiteral("Поставка самокатов"), FieldType::String));
    }

    void saveFailureKeepsTheForm()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordCard card(&source);
        card.open(QStringLiteral("1"));
        source.answerSchema();
        source.answerRecord(0, demoRecord(demoRecords(schema), QStringLiteral("1")));
        card.beginEdit();
        typeInto(lineOf(card, QStringLiteral("count")), QStringLiteral("13"));
        card.save();
        source.failSave(0, RecordSourceErrorKind::Transport);
        QVERIFY(card.isEditing());
        QVERIFY(!card.isSaving());
        QCOMPARE(card.formMessageLabel()->text(), QStringLiteral("Не удалось сохранить: нет связи с порталом"));
        QVERIFY(card.saveButton()->isEnabled());
        // «Сохранить» is the retry: the same change goes again.
        card.save();
        QCOMPARE(source.saves.size(), 2);
        QCOMPARE(source.saves.at(1).patch.value(QStringLiteral("count")), FieldValue::integer(13));
    }

    void createsRecordThroughTheSameForm()
    {
        const EntitySchema schema = formSchema();
        MemoryRecordSource source(schema, 0);
        source.seed({formRecord(schema)});
        RecordCard card(&source);
        QSignalSpy created(&card, &RecordCard::recordCreated);
        Record defaults;
        defaults.set(*schema.field(QStringLiteral("stage")), FieldValue::reference(FieldType::Status, QStringLiteral("NEW")));
        card.beginCreate(defaults);
        QCOMPARE(card.state(), State::Loading);
        QTRY_VERIFY(card.isCreating());
        QVERIFY(card.isEditing());
        QCOMPARE(card.state(), State::Ready);
        QCOMPARE(card.titleLabel()->text(), QStringLiteral("Новая запись"));
        QVERIFY(card.recordId().isEmpty());
        // Every writable field is in the form, the immutable one too; defaults are filled.
        QVERIFY(card.fieldEditor(QStringLiteral("title")));
        QVERIFY(card.fieldEditor(QStringLiteral("code")));
        QCOMPARE(comboOf(card, QStringLiteral("stage"))->currentData().toString(), QStringLiteral("NEW"));

        // Required on creation even when untouched.
        card.save();
        QVERIFY(card.fieldErrors().contains(FieldError{QStringLiteral("title"), FieldErrorKind::Required, QString()}));

        typeInto(lineOf(card, QStringLiteral("title")), QStringLiteral("Новый лид"));
        typeInto(lineOf(card, QStringLiteral("code")), QStringLiteral("L-2"));
        card.save();
        QTRY_COMPARE(created.count(), 1);
        QCOMPARE(created.first().first().toString(), QStringLiteral("2"));
        QVERIFY(!card.isEditing());
        QVERIFY(!card.isCreating());
        QCOMPARE(card.recordId(), QStringLiteral("2"));
        QCOMPARE(card.titleLabel()->text(), QStringLiteral("Новый лид"));
        const Record *stored = source.record(QStringLiteral("2"));
        QVERIFY(stored);
        QCOMPARE(stored->value(QStringLiteral("stage")).toId(), QStringLiteral("NEW"));
        QCOMPARE(stored->value(QStringLiteral("code")), FieldValue::text(QStringLiteral("L-2"), FieldType::String));
    }

    void cancelledCreationReturnsToTheRecord()
    {
        const EntitySchema schema = formSchema();
        MemoryRecordSource source(schema, 0);
        source.seed({formRecord(schema)});
        RecordCard card(&source);
        card.open(QStringLiteral("1"));
        QTRY_COMPARE(card.state(), State::Ready);
        card.beginCreate();
        QVERIFY(card.isCreating());
        card.cancelEdit();
        QVERIFY(!card.isEditing());
        QTRY_COMPARE(card.state(), State::Ready);
        QCOMPARE(card.recordId(), QStringLiteral("1"));
        QCOMPARE(card.titleLabel()->text(), QStringLiteral("Звонок"));
        QVERIFY(!source.record(QStringLiteral("2")));

        // With nothing shown before, cancelling leaves the card idle.
        RecordCard empty(&source);
        empty.beginCreate();
        QTRY_VERIFY(empty.isCreating());
        empty.cancelEdit();
        QCOMPARE(empty.state(), State::Idle);
        QVERIFY(!empty.hasRecord());
    }

    void rightsDecideWhatIsEdited()
    {
        EntitySchema schema = demoRecordSchema();
        for (FieldDescriptor &field : schema.fields)
            if (field.code == QStringLiteral("due"))
                field.immutable = true;
        MemoryRecordSource source(schema, 0);
        Record record = demoRecord(demoRecords(schema), QStringLiteral("1"));
        record.rights.hiddenFields = {QStringLiteral("amount")};
        record.rights.lockedFields = {QStringLiteral("count")};
        source.seed({record});
        RecordCard card(&source);
        card.open(QStringLiteral("1"));
        QTRY_COMPARE(card.state(), State::Ready);
        card.beginEdit();
        QVERIFY(card.isEditing());
        // Locked: shown, not edited. Hidden: not even shown. Immutable: set only on creation.
        QVERIFY(!card.fieldEditor(QStringLiteral("count")));
        QVERIFY(card.fieldRow(QStringLiteral("count"))->property("readOnly").toBool());
        QVERIFY(!card.fieldEditor(QStringLiteral("amount")));
        QVERIFY(!card.fieldRow(QStringLiteral("amount")));
        QVERIFY(!card.fieldEditor(QStringLiteral("due")));
        QVERIFY(card.fieldRow(QStringLiteral("due"))->property("readOnly").toBool());
        QVERIFY(card.fieldEditor(QStringLiteral("rating")));
        QVERIFY(!card.fieldEditor(QStringLiteral("legacy")));
        // The booking has no editor yet: viewed in the form and marked so.
        QVERIFY(card.fieldEditor(QStringLiteral("booking")));
        QVERIFY(card.fieldEditor(QStringLiteral("booking"))->isReadOnly());
        QVERIFY(card.fieldRow(QStringLiteral("booking"))->property("readOnly").toBool());

        // Rights withdrawn while editing: the form closes, nothing is sent.
        Record viewOnly = record;
        viewOnly.rights.update = false;
        source.put(viewOnly);
        QTRY_VERIFY(!card.isEditing());
        QVERIFY(card.editButton()->isHidden());
        card.beginEdit();
        QVERIFY(!card.isEditing());

        // No update right at all: «Изменить» is not offered and editing does not start.
        Record readOnly = record;
        readOnly.id = QStringLiteral("2");
        readOnly.rights.update = false;
        source.seed({readOnly});
        card.open(QStringLiteral("2"));
        QTRY_COMPARE(card.state(), State::Ready);
        card.beginEdit();
        QVERIFY(!card.isEditing());
    }

    // Each way a read or a save fails reads as the user would say it; a record that is gone or closed takes
    // the open card with it; opening nothing leaves the card idle.
    void failureKindsReadAsTheUserSaysThem()
    {
        const EntitySchema schema = demoRecordSchema();
        ScriptedSource source(schema);
        RecordCard card(&source);
        card.setCulture(FieldCellCulture{});
        card.setAvatarSource({});
        card.setKeyFields({QStringLiteral("title")});
        card.open(QStringLiteral("1"));
        source.answerSchema();
        source.failRecord(0, RecordSourceErrorKind::Forbidden);
        QCOMPARE(card.errorText(), QStringLiteral("Нет прав на просмотр записи"));
        card.retry();
        source.failRecord(1, RecordSourceErrorKind::Portal);
        QCOMPARE(card.errorText(), QStringLiteral("Не удалось загрузить запись"));
        card.retry();
        source.answerRecord(2, demoRecord(demoRecords(schema), QStringLiteral("1")));
        QCOMPARE(card.state(), RecordCard::State::Ready);

        // Saves: forbidden, gone, a portal refusal without its own words.
        card.beginEdit();
        for (const auto &[kind, text] : {std::pair{RecordSourceErrorKind::Forbidden, QStringLiteral("Нет прав на изменение записи")},
                                         std::pair{RecordSourceErrorKind::NotFound, QStringLiteral("Запись не найдена или удалена")},
                                         std::pair{RecordSourceErrorKind::Portal, QStringLiteral("Не удалось сохранить запись")}}) {
            auto *title = dynamic_cast<TextLineFieldEditor *>(card.fieldEditor(QStringLiteral("title")));
            QVERIFY(title);
            title->lineEdit()->end(false);
            QTest::keyClick(title->lineEdit(), Qt::Key_X);
            const auto before = source.saves.size();
            card.save();
            QCOMPARE(source.saves.size(), before + 1);
            source.failSave(int(source.saves.size()) - 1, kind);
            QCOMPARE(card.formMessageLabel()->text(), text);
        }

        // Esc with changes moves to «Отмена» and keeps them.
        card.show();
        QApplication::setActiveWindow(&card);
        QTest::keyClick(card.fieldEditor(QStringLiteral("title"))->focusTarget(), Qt::Key_Escape);
        QVERIFY(card.isEditing());
        QVERIFY(card.cancelButton()->hasFocus() || card.hasUnsavedChanges());
        card.cancelEdit();

        // A re-read that fails with «gone» drops the shown record.
        source.changed(QStringLiteral("1"));
        source.failRecord(int(source.records.size()) - 1, RecordSourceErrorKind::NotFound);
        QVERIFY(!card.hasRecord());
        QCOMPARE(card.errorText(), QStringLiteral("Запись не найдена или удалена"));

        // A record without the right to read it.
        card.open(QStringLiteral("2"));
        Record closed = demoRecord(demoRecords(schema), QStringLiteral("2"));
        closed.rights.read = false;
        source.answerRecord(int(source.records.size()) - 1, closed);
        QCOMPARE(card.errorText(), QStringLiteral("Нет прав на просмотр записи"));

        // Nothing to open: idle; a retry then asks nothing.
        const auto asked = source.records.size();
        card.open(QString());
        QCOMPARE(card.state(), RecordCard::State::Idle);
        card.retry();
        QCOMPARE(source.records.size(), asked);

        // The schema fails first: a retry asks for the schema again.
        ScriptedSource failing(schema);
        RecordCard second(&failing);
        second.open(QStringLiteral("1"));
        failing.failSchema(RecordSourceErrorKind::Transport);
        QCOMPARE(second.errorText(), QStringLiteral("Нет связи с порталом"));
        second.retry();
        QCOMPARE(failing.schemaRequests.size(), 2);
        RecordCard none(nullptr);
        none.retry();
        none.open(QStringLiteral("1"));
        QCOMPARE(none.state(), RecordCard::State::Idle);
    }
};

QTEST_MAIN(UiRecordCardTest)
#include "tst_ui_record_card.moc"
