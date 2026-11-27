#include "core/keyboard_buttons.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

using namespace bx;

class TestKeyboardButtons : public QObject {
    Q_OBJECT

private slots:
    void decodesRawNotificationButtons()
    {
        const QJsonArray raw{QJsonObject{{"TITLE", "Принять"}, {"VALUE", "Y"}, {"TYPE", "accept"}},
                             QJsonObject{{"TITLE", "Отказаться"}, {"VALUE", "N"}, {"TYPE", "cancel"}}};
        const auto buttons = decodeKeyboardButtons(raw);
        QCOMPARE(buttons.size(), 2);
        QCOMPARE(buttons.at(0).title, QStringLiteral("Принять"));
        QCOMPARE(buttons.at(0).value, QStringLiteral("Y"));
        QCOMPARE(buttons.at(0).type, QStringLiteral("accept"));
        QCOMPARE(buttons.at(1).value, QStringLiteral("N"));
    }

    void decodesBotKeyboardJsonString()
    {
        const QJsonArray keyboard{
            QJsonObject{{"TEXT", "Принять"}, {"COMMAND", "notifyConfirm"}, {"COMMAND_PARAMS", "55123|Y"},
                        {"BG_COLOR", "#29619b"}, {"TEXT_COLOR", "#fff"}, {"DISABLED", "N"}},
            QJsonObject{{"TYPE", "NEWLINE"}},
            QJsonObject{{"TEXT", "Позже"}, {"COMMAND", "later"}, {"DISABLED", "Y"}}};
        const auto json = QString::fromUtf8(QJsonDocument(keyboard).toJson(QJsonDocument::Compact));
        const auto buttons = decodeKeyboardButtons(json);
        QCOMPARE(buttons.size(), 2);
        QVERIFY(buttons.at(0).value.isEmpty()); // command rules belong to the caller
        QCOMPARE(buttons.at(0).command, QStringLiteral("notifyConfirm"));
        QCOMPARE(buttons.at(0).commandParams, QStringLiteral("55123|Y"));
        QVERIFY(!buttons.at(0).newRow);
        QVERIFY(buttons.at(1).newRow);
        QCOMPARE(buttons.at(0).background, QStringLiteral("#29619b"));
        QVERIFY(!buttons.at(0).disabled);
        QVERIFY(buttons.at(1).disabled);
        QVERIFY(buttons.at(1).value.isEmpty());
    }

    void decodesLowercaseKeysAndWrappedRows()
    {
        const QJsonObject wrapped{{"buttons", QJsonArray{QJsonArray{
            QJsonObject{{"title", "Да"}, {"value", "Y"}}, QJsonObject{{"title", "Нет"}, {"value", "N"}}}}}};
        const auto buttons = decodeKeyboardButtons(wrapped);
        QCOMPARE(buttons.size(), 2);
        QCOMPARE(buttons.at(1).title, QStringLiteral("Нет"));
    }

    void marksRowsAndAcceptsBooleans()
    {
        const QJsonArray rows{QJsonArray{QJsonObject{{"TEXT", "A"}, {"DISABLED", true}}, QJsonObject{{"TEXT", "B"}}},
                              QJsonArray{QJsonObject{{"TEXT", "C"}}}};
        const auto buttons = decodeKeyboardButtons(rows);
        QCOMPARE(buttons.size(), 3);
        QVERIFY(buttons.at(0).disabled);
        QVERIFY(!buttons.at(1).newRow);
        QVERIFY(buttons.at(2).newRow);
        const auto nested = decodeKeyboardButtons(QJsonObject{{"BUTTONS", QJsonArray{QJsonObject{{"TEXT", "X"}}}}});
        QCOMPARE(nested.size(), 1);
        // A string is parsed once; a string inside a parsed string is not parsed again.
        QVERIFY(decodeKeyboardButtons(QStringLiteral("\"[{\\\"TEXT\\\":\\\"X\\\"}]\"")).isEmpty());
    }

    void ignoresGarbage()
    {
        QVERIFY(decodeKeyboardButtons({}).isEmpty());
        QVERIFY(decodeKeyboardButtons(QStringLiteral("not json")).isEmpty());
        QVERIFY(decodeKeyboardButtons(QJsonArray{1, QStringLiteral("x"), QJsonObject{{"VALUE", "Y"}}}).isEmpty());
    }
};

QTEST_MAIN(TestKeyboardButtons)
#include "tst_keyboard_buttons.moc"
