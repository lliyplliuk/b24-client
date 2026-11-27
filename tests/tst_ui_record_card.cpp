#include "core/universal/card_layout.h"
#include "core/universal/demo_records.h"
#include "core/universal/memory_record_source.h"
#include "core/universal/static_schema.h"
#include "ui/task_description_editor.h"
#include "ui/universal/card_extension.h"
#include "ui/universal/card_extension_registry.h"
#include "ui/universal/record_card.h"

#include <QApplication>
#include <QCheckBox>
#include <QLabel>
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
    quint64 save(const QString &, const RecordPatch &) override { return beginRequest(); }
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
        QTRY_VERIFY(card.editButton()->isHidden());
        QVERIFY(card.fieldRow(QStringLiteral("rating"))->property("readOnly").toBool());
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
};

QTEST_MAIN(UiRecordCardTest)
#include "tst_ui_record_card.moc"
