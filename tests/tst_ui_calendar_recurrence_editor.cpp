#include "ui/calendar/recurrence_editor.h"

#include <QApplication>
#include <QComboBox>
#include <QDateEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTest>

using namespace bx;
using namespace bx::ui;

Q_DECLARE_METATYPE(bx::RecurrenceRule)

namespace {

const QTimeZone kMoscow("Europe/Moscow");
// Tuesday, the fourth one of the month.
const QDateTime kStart(QDate(2026, 11, 24), QTime(10, 0), kMoscow);

RecurrenceRule ruleOf(RecurrenceFrequency frequency, int interval = 1, QVector<WeekdayOccurrence> days = {})
{
    RecurrenceRule rule;
    rule.frequency = frequency;
    rule.interval = interval;
    rule.byDay = std::move(days);
    return rule;
}

template<typename Widget>
Widget *child(const QWidget &editor, const char *name)
{
    return editor.findChild<Widget *>(QString::fromLatin1(name));
}

void choose(QComboBox *box, int data)
{
    const int index = box->findData(data);
    QVERIFY(index >= 0);
    box->setCurrentIndex(index);
}

} // namespace

class TstRecurrenceEditor : public QObject {
    Q_OBJECT
private slots:
    void largeCountAndIntervalAreNotCut()
    {
        auto rule = ruleOf(RecurrenceFrequency::Daily, 150);
        rule.count = 500;
        RecurrenceEditor editor;
        editor.setRule(rule, kStart);
        QCOMPARE(child<QSpinBox>(editor, "recurrenceInterval")->value(), 150);
        QCOMPARE(child<QSpinBox>(editor, "recurrenceCount")->value(), 500);
        QCOMPARE(editor.rule(), rule);
        QCOMPARE(editor.fieldsRule(), rule);
    }

    void everyRuleRoundTrips_data()
    {
        QTest::addColumn<RecurrenceRule>("rule");
        QTest::newRow("none") << RecurrenceRule{};
        QTest::newRow("daily") << ruleOf(RecurrenceFrequency::Daily);
        QTest::newRow("every 3 days") << ruleOf(RecurrenceFrequency::Daily, 3);
        QTest::newRow("weekly mo we fr, every 2 weeks")
            << ruleOf(RecurrenceFrequency::Weekly, 2, {{Qt::Monday, 0}, {Qt::Wednesday, 0}, {Qt::Friday, 0}});
        QTest::newRow("weekly sunday") << ruleOf(RecurrenceFrequency::Weekly, 1, {{Qt::Sunday, 0}});
        QTest::newRow("monthly on the date") << ruleOf(RecurrenceFrequency::Monthly);
        QTest::newRow("monthly second tuesday") << ruleOf(RecurrenceFrequency::Monthly, 1, {{Qt::Tuesday, 2}});
        QTest::newRow("monthly last friday, every 3 months")
            << ruleOf(RecurrenceFrequency::Monthly, 3, {{Qt::Friday, -1}});
        QTest::newRow("yearly") << ruleOf(RecurrenceFrequency::Yearly);
        auto counted = ruleOf(RecurrenceFrequency::Daily);
        counted.count = 5;
        QTest::newRow("5 times") << counted;
        auto until = ruleOf(RecurrenceFrequency::Weekly, 1, {{Qt::Tuesday, 0}});
        until.until = QDateTime(QDate(2026, 12, 31), QTime(23, 59, 59), kMoscow);
        QTest::newRow("until a date") << until;
    }

    void everyRuleRoundTrips()
    {
        QFETCH(RecurrenceRule, rule);
        RecurrenceEditor editor;
        editor.setRule(rule, kStart);
        QVERIFY(!editor.isTouched());
        QCOMPARE(editor.rule(), rule);
        // The fields describe the same rule, not only the kept copy.
        QCOMPARE(editor.fieldsRule(), rule);
    }

    void fieldsShowTheRule()
    {
        RecurrenceEditor editor;
        auto rule = ruleOf(RecurrenceFrequency::Monthly, 3, {{Qt::Friday, -1}});
        rule.count = 4;
        editor.setRule(rule, kStart);
        QCOMPARE(child<QComboBox>(editor, "recurrenceFrequency")->currentData().toInt(), int(RecurrenceFrequency::Monthly));
        QCOMPARE(child<QSpinBox>(editor, "recurrenceInterval")->value(), 3);
        QCOMPARE(child<QComboBox>(editor, "recurrenceMonthMode")->currentData().toInt(), int(RecurrenceEditor::ByWeekday));
        QCOMPARE(child<QComboBox>(editor, "recurrenceOrdinal")->currentData().toInt(), -1);
        QCOMPARE(child<QComboBox>(editor, "recurrenceWeekday")->currentData().toInt(), int(Qt::Friday));
        QCOMPARE(child<QComboBox>(editor, "recurrenceEnd")->currentData().toInt(), int(RecurrenceEditor::AfterCount));
        QCOMPARE(child<QSpinBox>(editor, "recurrenceCount")->value(), 4);
        QVERIFY(!child<QSpinBox>(editor, "recurrenceCount")->isHidden());
        QVERIFY(child<QDateEdit>(editor, "recurrenceUntil")->isHidden());
        QVERIFY(!child<QComboBox>(editor, "recurrenceOrdinal")->isHidden());

        editor.setRule({}, kStart);
        QVERIFY(child<QSpinBox>(editor, "recurrenceInterval")->isVisibleTo(&editor) == false);
    }

    void editingEveryPart()
    {
        RecurrenceEditor editor;
        editor.setRule({}, kStart);
        QSignalSpy changed(&editor, &RecurrenceEditor::changed);
        auto *frequency = child<QComboBox>(editor, "recurrenceFrequency");

        choose(frequency, int(RecurrenceFrequency::Daily));
        QVERIFY(editor.isTouched());
        QVERIFY(changed.count() >= 1);
        QCOMPARE(editor.rule(), ruleOf(RecurrenceFrequency::Daily));
        child<QSpinBox>(editor, "recurrenceInterval")->setValue(3);
        QCOMPARE(editor.rule(), ruleOf(RecurrenceFrequency::Daily, 3));

        // A weekly rule starts on the start's weekday (Tuesday); days are added and removed.
        child<QSpinBox>(editor, "recurrenceInterval")->setValue(1);
        choose(frequency, int(RecurrenceFrequency::Weekly));
        QCOMPARE(editor.rule(), ruleOf(RecurrenceFrequency::Weekly, 1, {{Qt::Tuesday, 0}}));
        child<QPushButton>(editor, "recurrenceDay1")->click();
        child<QPushButton>(editor, "recurrenceDay5")->click();
        child<QPushButton>(editor, "recurrenceDay2")->click();
        QCOMPARE(editor.rule(), ruleOf(RecurrenceFrequency::Weekly, 1, {{Qt::Monday, 0}, {Qt::Friday, 0}}));

        // Monthly: on the start's date, or on its weekday of the month (24.11 is the fourth Tuesday).
        choose(frequency, int(RecurrenceFrequency::Monthly));
        QCOMPARE(editor.rule(), ruleOf(RecurrenceFrequency::Monthly));
        QVERIFY(child<QComboBox>(editor, "recurrenceMonthMode")->itemText(0).contains(QStringLiteral("24")));
        choose(child<QComboBox>(editor, "recurrenceMonthMode"), RecurrenceEditor::ByWeekday);
        QCOMPARE(editor.rule(), ruleOf(RecurrenceFrequency::Monthly, 1, {{Qt::Tuesday, 4}}));
        choose(child<QComboBox>(editor, "recurrenceOrdinal"), -1);
        choose(child<QComboBox>(editor, "recurrenceWeekday"), int(Qt::Friday));
        QCOMPARE(editor.rule(), ruleOf(RecurrenceFrequency::Monthly, 1, {{Qt::Friday, -1}}));
        choose(child<QComboBox>(editor, "recurrenceOrdinal"), 2);
        QCOMPARE(editor.rule(), ruleOf(RecurrenceFrequency::Monthly, 1, {{Qt::Friday, 2}}));

        choose(frequency, int(RecurrenceFrequency::Yearly));
        QCOMPARE(editor.rule(), ruleOf(RecurrenceFrequency::Yearly));

        // The end: a date (the end of that day in the event's zone), a number of times, or none.
        auto *end = child<QComboBox>(editor, "recurrenceEnd");
        choose(end, RecurrenceEditor::UntilDate);
        child<QDateEdit>(editor, "recurrenceUntil")->setDate(QDate(2027, 3, 1));
        auto expected = ruleOf(RecurrenceFrequency::Yearly);
        expected.until = QDateTime(QDate(2027, 3, 1), QTime(23, 59, 59), kMoscow);
        QCOMPARE(editor.rule(), expected);
        choose(end, RecurrenceEditor::AfterCount);
        child<QSpinBox>(editor, "recurrenceCount")->setValue(7);
        expected.until = {};
        expected.count = 7;
        QCOMPARE(editor.rule(), expected);
        choose(end, RecurrenceEditor::Never);
        QCOMPARE(editor.rule(), ruleOf(RecurrenceFrequency::Yearly));

        choose(frequency, int(RecurrenceFrequency::None));
        QVERIFY(!editor.rule().isRecurring());
    }

    void anUntouchedEditorFollowsTheStart()
    {
        RecurrenceEditor editor;
        editor.setRule({}, kStart);
        editor.setStart(kStart.addDays(2)); // Thursday
        choose(child<QComboBox>(editor, "recurrenceFrequency"), int(RecurrenceFrequency::Weekly));
        QCOMPARE(editor.rule(), ruleOf(RecurrenceFrequency::Weekly, 1, {{Qt::Thursday, 0}}));
    }

    void whatTheFieldsDoNotShowIsKeptForTheSameFrequency()
    {
        RecurrenceEditor editor;
        auto rule = ruleOf(RecurrenceFrequency::Monthly);
        rule.byMonthDay = {15};
        editor.setRule(rule, kStart);
        child<QSpinBox>(editor, "recurrenceInterval")->setValue(2);
        auto expected = rule;
        expected.interval = 2;
        QCOMPARE(editor.rule(), expected);
        // Another frequency starts afresh.
        choose(child<QComboBox>(editor, "recurrenceFrequency"), int(RecurrenceFrequency::Daily));
        QVERIFY(editor.rule().byMonthDay.isEmpty());
    }
};

QTEST_MAIN(TstRecurrenceEditor)
#include "tst_ui_calendar_recurrence_editor.moc"
