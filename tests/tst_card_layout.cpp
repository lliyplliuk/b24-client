#include "core/universal/card_layout.h"
#include "core/universal/static_schema.h"

#include <QTest>

using namespace bx;

namespace {

EntitySchema schema()
{
    StaticSchema schema({QStringLiteral("demo"), QStringLiteral("deal"), QString()});
    schema.add(QStringLiteral("title"), QStringLiteral("Название"), FieldType::String);
    schema.add(QStringLiteral("stage"), QStringLiteral("Стадия"), FieldType::Status);
    schema.add(QStringLiteral("amount"), QStringLiteral("Сумма"), FieldType::Money);
    schema.add(QStringLiteral("owner"), QStringLiteral("Ответственный"), FieldType::User);
    schema.add(QStringLiteral("phone"), QStringLiteral("Телефон"), FieldType::Multifield).hidden = true;
    schema.add(QStringLiteral("note"), QStringLiteral("Заметка"), FieldType::Text);
    schema.setTitleField(QStringLiteral("title"));
    return schema.schema();
}

QStringList codes(std::initializer_list<const char *> list)
{
    QStringList out;
    for (const char *code : list)
        out << QString::fromLatin1(code);
    return out;
}

} // namespace

class CardLayoutTest final : public QObject {
    Q_OBJECT

private slots:
    void defaultLayoutHasEveryFieldInSchemaOrder()
    {
        const CardLayout layout = CardLayout::fromSchema(schema());
        QCOMPARE(int(layout.sections.size()), 1);
        const CardSection &main = layout.sections.first();
        QCOMPARE(main.id, CardLayout::mainSectionId());
        QCOMPARE(main.title, QStringLiteral("Основное"));
        QVERIFY(!main.collapsed);
        // Hidden-by-default fields are on the card too; the title is in the header, not a section.
        QCOMPARE(main.fields, codes({"stage", "amount", "owner", "phone", "note"}));
        QCOMPARE(layout.resolved(schema()), layout);
    }

    void defaultLayoutOfEmptySchemaIsEmpty()
    {
        EntitySchema empty;
        QVERIFY(CardLayout::fromSchema(empty).isEmpty());
        QVERIFY(CardLayout().resolved(empty).isEmpty());
    }

    void givenLayoutKeepsItsSectionsAndOrder()
    {
        CardLayout given;
        given.sections = {
            {QStringLiteral("money"), QStringLiteral("Деньги"), codes({"amount", "stage"}), false},
            {QStringLiteral("people"), QStringLiteral("Люди"), codes({"owner"}), true},
        };
        const CardLayout layout = given.resolved(schema());
        QCOMPARE(int(layout.sections.size()), 3);
        QCOMPARE(layout.sections.at(0).id, QStringLiteral("money"));
        QCOMPARE(layout.sections.at(0).fields, codes({"amount", "stage"}));
        QCOMPARE(layout.sections.at(1).title, QStringLiteral("Люди"));
        QVERIFY(layout.sections.at(1).collapsed);
        QCOMPARE(layout.sectionOf(QStringLiteral("owner")), QStringLiteral("people"));
    }

    void fieldsMissingFromLayoutGoToOther()
    {
        CardLayout given;
        given.sections = {{QStringLiteral("money"), QStringLiteral("Деньги"), codes({"amount"})}};
        const CardLayout layout = given.resolved(schema());
        QCOMPARE(int(layout.sections.size()), 2);
        const CardSection &other = layout.sections.last();
        QCOMPARE(other.id, CardLayout::otherSectionId());
        QCOMPARE(other.title, QStringLiteral("Прочее"));
        QCOMPARE(other.fields, codes({"stage", "owner", "phone", "note"}));
        QCOMPARE(layout.sectionOf(QStringLiteral("title")), QString());
    }

    void layoutNamingOtherReceivesTheRestAtItsPlace()
    {
        CardLayout given;
        given.sections = {
            {CardLayout::otherSectionId(), QStringLiteral("Дополнительно"), codes({"note"})},
            {QStringLiteral("money"), QStringLiteral("Деньги"), codes({"amount"})},
        };
        const CardLayout layout = given.resolved(schema());
        QCOMPARE(int(layout.sections.size()), 2);
        QCOMPARE(layout.sections.at(0).id, CardLayout::otherSectionId());
        QCOMPARE(layout.sections.at(0).title, QStringLiteral("Дополнительно"));
        QCOMPARE(layout.sections.at(0).fields, codes({"note", "stage", "owner", "phone"}));
        QCOMPARE(layout.sections.at(1).fields, codes({"amount"}));
    }

    void unknownRepeatedAndEmptyAreDropped()
    {
        CardLayout given;
        given.sections = {
            {QStringLiteral("a"), QStringLiteral("А"), codes({"bogus", "amount", "amount"})},
            {QStringLiteral("b"), QStringLiteral("Б"), codes({"amount", "nothing"})},
            {QStringLiteral("c"), QStringLiteral("В"), {}},
            {QStringLiteral("d"), QStringLiteral("Г"), codes({"title"})},
        };
        const CardLayout layout = given.resolved(schema());
        QCOMPARE(int(layout.sections.size()), 3);
        QCOMPARE(layout.sections.at(0).fields, codes({"amount"}));
        QVERIFY(!layout.section(QStringLiteral("b")));
        QVERIFY(!layout.section(QStringLiteral("c")));
        // Named explicitly, the title field is placed where the layout says.
        QCOMPARE(layout.section(QStringLiteral("d"))->fields, codes({"title"}));
        QCOMPARE(layout.sections.at(2).id, CardLayout::otherSectionId());
        QCOMPARE(layout.sections.at(2).fields, codes({"stage", "owner", "phone", "note"}));
    }

    void completeLayoutHasNoOther()
    {
        CardLayout given;
        given.sections = {{QStringLiteral("all"), QStringLiteral("Всё"),
                           codes({"note", "phone", "owner", "amount", "stage"})}};
        const CardLayout layout = given.resolved(schema());
        QCOMPARE(int(layout.sections.size()), 1);
        QVERIFY(!layout.section(CardLayout::otherSectionId()));
        QCOMPARE(layout.sections.first().fields, codes({"note", "phone", "owner", "amount", "stage"}));
    }
};

QTEST_GUILESS_MAIN(CardLayoutTest)
#include "tst_card_layout.moc"
