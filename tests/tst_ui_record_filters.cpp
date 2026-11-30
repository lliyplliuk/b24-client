#include "core/universal/demo_records.h"
#include "core/universal/memory_record_source.h"
#include "core/universal/static_schema.h"
#include "ui/universal/boolean_field_editor.h"
#include "ui/universal/choice_field_editor.h"
#include "ui/universal/filter_chip.h"
#include "ui/universal/filter_condition_dialog.h"
#include "ui/universal/filter_condition_editor.h"
#include "ui/universal/filter_condition_text.h"
#include "ui/universal/number_field_editor.h"
#include "ui/universal/record_filter_bar.h"
#include "ui/universal/record_list_model.h"
#include "ui/universal/record_list_view.h"

#include <QAction>
#include <QTimer>
#include <QPointer>
#include <QInputDialog>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

using namespace bx;
using namespace bx::ui;

namespace {

using State = RecordListModel::State;

FilterCondition condition(const QString &field, FilterOp op, const FieldValue &value = FieldValue(),
                          const FieldValue &upper = FieldValue(), FilterPeriod period = FilterPeriod::None)
{
    FilterCondition out;
    out.field = field;
    out.op = op;
    out.period = period;
    out.value = value;
    out.upper = upper;
    return out;
}

QStringList ids(const RecordListModel &model)
{
    QStringList out;
    for (int row = 0; row < model.rowCount(); ++row)
        out << model.recordAt(row).id;
    return out;
}

QStringList chipTexts(const RecordFilterBar &bar)
{
    QStringList out;
    for (int i = 0; i < bar.chipCount(); ++i)
        out << bar.chip(i)->text();
    return out;
}

FieldCellCulture moscowCulture()
{
    FieldCellCulture culture;
    culture.zone = QTimeZone(3 * 3600);
    return culture;
}

int operatorIndex(const FilterConditionEditor &editor, const QString &title)
{
    return editor.operatorBox()->findText(title);
}

void chooseField(FilterConditionEditor &editor, const QString &code)
{
    const int at = editor.fieldBox()->findData(code);
    QVERIFY(at >= 0);
    editor.fieldBox()->setCurrentIndex(at);
}

void chooseOperator(FilterConditionEditor &editor, const QString &title)
{
    const int at = operatorIndex(editor, title);
    QVERIFY2(at >= 0, qPrintable(title));
    editor.operatorBox()->setCurrentIndex(at);
}

void type(FieldEditor *editor, const QString &text)
{
    auto *number = dynamic_cast<NumberFieldEditor *>(editor);
    QVERIFY(number);
    QTest::keyClicks(number->lineEdit(), text);
}

QVector<FieldDescriptor> demoFilterFields() { return FilterConditionEditor::filterableFields(demoRecordSchema()); }

struct EditorFixture {
    FieldEditorContext context{};
    FieldEditorFactory factory{};
    FilterConditionEditor editor{demoFilterFields(), context, factory, QStringLiteral("10"), nullptr};
};

} // namespace

class UiRecordFiltersTest final : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QVERIFY(m_settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
    }

    // --- the condition form ---

    void onlyFilterableFieldsAreOffered()
    {
        EditorFixture f;
        QStringList offered;
        for (int i = 0; i < f.editor.fieldBox()->count(); ++i)
            offered << f.editor.fieldBox()->itemData(i).toString();
        QVERIFY(offered.contains(QStringLiteral("title")));
        QVERIFY(offered.contains(QStringLiteral("owner")));
        QVERIFY(!offered.contains(QStringLiteral("description"))); // not filterable in the demo schema
        QVERIFY(!offered.contains(QStringLiteral("legacy")));
    }

    void operatorsFollowTheFieldType()
    {
        EditorFixture f;
        chooseField(f.editor, QStringLiteral("title"));
        QStringList titles;
        for (int i = 0; i < f.editor.operatorBox()->count(); ++i)
            titles << f.editor.operatorBox()->itemText(i);
        QCOMPARE(titles, (QStringList{"содержит", "равно", "не равно", "пусто", "не пусто"}));

        chooseField(f.editor, QStringLiteral("count"));
        titles.clear();
        for (int i = 0; i < f.editor.operatorBox()->count(); ++i)
            titles << f.editor.operatorBox()->itemText(i);
        QCOMPARE(titles, (QStringList{"равно", "не равно", "диапазон", "пусто", "не пусто"}));

        chooseField(f.editor, QStringLiteral("due"));
        QVERIFY(operatorIndex(f.editor, QStringLiteral("сегодня")) >= 0);
        QVERIFY(operatorIndex(f.editor, QStringLiteral("эта неделя")) >= 0);
        QVERIFY(operatorIndex(f.editor, QStringLiteral("этот месяц")) >= 0);
        QVERIFY(operatorIndex(f.editor, QStringLiteral("за период")) >= 0);

        chooseField(f.editor, QStringLiteral("stage"));
        QCOMPARE(f.editor.operatorBox()->itemText(0), QStringLiteral("один из"));
    }

    void valueInputsFollowTheOperator()
    {
        EditorFixture f;
        chooseField(f.editor, QStringLiteral("count"));
        chooseOperator(f.editor, QStringLiteral("равно"));
        QCOMPARE(f.editor.valueEditors().size(), 1);
        chooseOperator(f.editor, QStringLiteral("диапазон"));
        QCOMPARE(f.editor.valueEditors().size(), 2);
        chooseOperator(f.editor, QStringLiteral("пусто"));
        QCOMPARE(f.editor.valueEditors().size(), 0);
        chooseField(f.editor, QStringLiteral("due"));
        chooseOperator(f.editor, QStringLiteral("сегодня"));
        QCOMPARE(f.editor.valueEditors().size(), 0);
        QVERIFY(f.editor.condition().isComplete());
        chooseOperator(f.editor, QStringLiteral("за период"));
        QCOMPARE(f.editor.valueEditors().size(), 2);
        QVERIFY(!f.editor.condition().isComplete()); // both bounds are empty
    }

    void valuesAreTypedInTheRecordFormEditors()
    {
        EditorFixture f;
        chooseField(f.editor, QStringLiteral("count"));
        chooseOperator(f.editor, QStringLiteral("диапазон"));
        QVERIFY(dynamic_cast<NumberFieldEditor *>(f.editor.valueEditors().at(0)));
        type(f.editor.valueEditors().at(0), QStringLiteral("10"));
        type(f.editor.valueEditors().at(1), QStringLiteral("20"));
        const FilterCondition made = f.editor.condition();
        QCOMPARE(made.field, QStringLiteral("count"));
        QCOMPARE(made.op, FilterOp::Range);
        QCOMPARE(made.value.toInteger(), qint64(10));
        QCOMPARE(made.upper.toInteger(), qint64(20));
        QVERIFY(made.isComplete());
        QVERIFY(f.editor.inputError().isEmpty());

        type(f.editor.valueEditors().at(1), QStringLiteral("x"));
        QVERIFY(!f.editor.inputError().isEmpty());
    }

    void choiceValuesAreChecked()
    {
        EditorFixture f;
        chooseField(f.editor, QStringLiteral("priority"));
        auto *choice = dynamic_cast<ChoiceFieldEditor *>(f.editor.valueEditors().at(0));
        QVERIFY(choice);
        QVERIFY(choice->listWidget()); // «один из»: several values
        for (int i = 0; i < choice->listWidget()->count(); ++i)
            if (choice->listWidget()->item(i)->text() == QStringLiteral("Высокий"))
                choice->listWidget()->item(i)->setCheckState(Qt::Checked);
        const FilterCondition made = f.editor.condition();
        QCOMPARE(made.op, FilterOp::AnyOf);
        QCOMPARE(made.value.ids(), (QStringList{"high"}));
    }

    void booleanStartsAtYes()
    {
        EditorFixture f;
        chooseField(f.editor, QStringLiteral("paid"));
        QCOMPARE(f.editor.operatorBox()->count(), 1);
        QVERIFY(f.editor.condition().value.toBool());
        auto *box = f.editor.valueEditors().at(0)->findChild<QCheckBox *>();
        QVERIFY(box);
        box->click();
        QVERIFY(f.editor.condition().isComplete());
        QVERIFY(!f.editor.condition().value.toBool());
    }

    void meAddsTheSignedInUser()
    {
        EditorFixture f;
        chooseField(f.editor, QStringLiteral("owner"));
        QVERIFY(!f.editor.meBox()->isHidden());
        QVERIFY(f.editor.meBox()->isEnabled());
        f.editor.meBox()->setChecked(true);
        QCOMPARE(f.editor.condition().value.ids(), (QStringList{"10"}));
        chooseOperator(f.editor, QStringLiteral("пусто")); // «я» only makes sense with «один из»
        QVERIFY(f.editor.meBox()->isHidden());
    }

    void noMeWithoutAUser()
    {
        FieldEditorContext context;
        FieldEditorFactory factory;
        FilterConditionEditor editor(demoFilterFields(), context, factory, QString(), nullptr);
        chooseField(editor, QStringLiteral("owner"));
        QVERIFY(editor.meBox()->isHidden());
    }

    void aConditionCanBeLoadedBackIntoTheForm()
    {
        EditorFixture f;
        const FilterCondition range = condition(QStringLiteral("count"), FilterOp::Range, FieldValue::integer(5), FieldValue::integer(9));
        f.editor.setCondition(range);
        QCOMPARE(f.editor.condition(), range);
        const FilterCondition week = condition(QStringLiteral("due"), FilterOp::Range, FieldValue(), FieldValue(), FilterPeriod::ThisWeek);
        f.editor.setCondition(week);
        QCOMPARE(f.editor.condition(), week);
        const FilterCondition people = condition(
            QStringLiteral("owner"), FilterOp::AnyOf,
            FieldValue::references(FieldType::User, QVector<FieldReference>{{QStringLiteral("10"), QStringLiteral("Я")},
                                                                            {QStringLiteral("11"), QStringLiteral("Борис")}}));
        f.editor.setCondition(people);
        QVERIFY(f.editor.meBox()->isChecked());
        QCOMPARE(f.editor.condition().value.ids(), (QStringList{"11", "10"}));
    }

    void dialogButtonsSpeakRussianWithoutQtTranslations()
    {
        FieldEditorContext context;
        FieldEditorFactory factory;
        FilterConditionDialog dialog(demoFilterFields(), context, factory, QStringLiteral("10"), QStringLiteral("Фильтр"), nullptr);
        QStringList texts;
        for (QAbstractButton *button : dialog.findChildren<QAbstractButton *>())
            if (button->parentWidget() && button->parentWidget()->inherits("QDialogButtonBox"))
                texts << button->text();
        texts.sort();
        QCOMPARE(texts, (QStringList{QStringLiteral("Отмена"), QStringLiteral("Применить")}));
        QVERIFY(dialog.property("workspaceDialog").toBool());
    }

    void dialogRefusesAMissingValue()
    {
        FieldEditorContext context;
        FieldEditorFactory factory;
        FilterConditionDialog dialog(demoFilterFields(), context, factory, QStringLiteral("10"), QStringLiteral("Фильтр"), nullptr);
        chooseField(*dialog.editor(), QStringLiteral("count"));
        chooseOperator(*dialog.editor(), QStringLiteral("равно"));
        dialog.accept();
        QVERIFY(!dialog.errorLabel()->isHidden());
        QVERIFY(dialog.result() != QDialog::Accepted);
        type(dialog.editor()->valueEditors().at(0), QStringLiteral("5"));
        QVERIFY(dialog.errorLabel()->isHidden());
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
    }

    // --- chips ---

    void chipsTellTheConditions()
    {
        const EntitySchema schema = demoRecordSchema();
        RecordFilterBar bar;
        bar.setSchema(schema);
        bar.setCurrentUserId(QStringLiteral("10"));
        QVERIFY(bar.addCondition(condition(QStringLiteral("count"), FilterOp::Equals, FieldValue::integer(5))));
        QVERIFY(bar.addCondition(condition(QStringLiteral("count"), FilterOp::Range, FieldValue::integer(1), FieldValue::integer(9))));
        QVERIFY(bar.addCondition(condition(QStringLiteral("count"), FilterOp::Range, FieldValue::integer(3))));
        QVERIFY(bar.addCondition(condition(QStringLiteral("due"), FilterOp::Range, FieldValue(), FieldValue(), FilterPeriod::Today)));
        QVERIFY(bar.addCondition(condition(QStringLiteral("title"), FilterOp::Contains, FieldValue::text(QStringLiteral("вело"), FieldType::String))));
        QVERIFY(bar.addCondition(condition(QStringLiteral("amount"), FilterOp::Empty)));
        QVERIFY(bar.addCondition(condition(QStringLiteral("owner"), FilterOp::AnyOf,
                                           FieldValue::references(FieldType::User,
                                                                  QVector<FieldReference>{{QStringLiteral("10"), QStringLiteral("Анна")},
                                                                                          {QStringLiteral("11"), QStringLiteral("Борис Орлов")}}))));
        QVERIFY(bar.addCondition(condition(QStringLiteral("due"), FilterOp::Range, FieldValue::date(QDate(2026, 12, 1)),
                                           FieldValue::date(QDate(2026, 12, 31)))));
        QCOMPARE(chipTexts(bar),
                 (QStringList{"Количество = 5", "Количество: от 1 до 9", "Количество: от 3", "Срок: сегодня",
                              "Название содержит «вело»", "Сумма: пусто", "Ответственный: я, Борис Орлов",
                              "Срок: от 01.12.2026 до 31.12.2026"}));
    }

    void aChipRemovesItsConditionAndItsX()
    {
        const EntitySchema schema = demoRecordSchema();
        RecordFilterBar bar;
        bar.setSchema(schema);
        QSignalSpy changed(&bar, &RecordFilterBar::conditionsChanged);
        bar.addCondition(condition(QStringLiteral("count"), FilterOp::Equals, FieldValue::integer(5)));
        bar.addCondition(condition(QStringLiteral("amount"), FilterOp::Empty));
        QCOMPARE(bar.chipCount(), 2);
        QCOMPARE(changed.size(), 2);

        bar.chip(0)->removeButton()->click();
        QCOMPARE(bar.chipCount(), 1);
        QCOMPARE(bar.conditions().size(), 1);
        QCOMPARE(bar.conditions().first().field, QStringLiteral("amount"));
        QCOMPARE(changed.size(), 3);
    }

    void resetClearsEverything()
    {
        const EntitySchema schema = demoRecordSchema();
        RecordFilterBar bar;
        bar.setSchema(schema);
        QVERIFY(bar.resetButton()->isHidden());
        bar.addCondition(condition(QStringLiteral("count"), FilterOp::Equals, FieldValue::integer(5)));
        bar.addCondition(condition(QStringLiteral("amount"), FilterOp::Empty));
        QVERIFY(!bar.resetButton()->isHidden());
        QSignalSpy changed(&bar, &RecordFilterBar::conditionsChanged);
        bar.resetButton()->click();
        QCOMPARE(bar.chipCount(), 0);
        QVERIFY(bar.conditions().isEmpty());
        QCOMPARE(changed.size(), 1);
        QVERIFY(bar.resetButton()->isHidden());
        bar.reset(); // nothing to clear: no signal
        QCOMPARE(changed.size(), 1);
    }

    void conditionsThatDoNotFitAreRefused()
    {
        const EntitySchema schema = demoRecordSchema();
        RecordFilterBar bar;
        bar.setSchema(schema);
        QVERIFY(!bar.addCondition(condition(QStringLiteral("count"), FilterOp::Equals)));                 // no value
        QVERIFY(!bar.addCondition(condition(QStringLiteral("count"), FilterOp::Contains, FieldValue::integer(1)))); // not for numbers
        QVERIFY(!bar.addCondition(condition(QStringLiteral("description"), FilterOp::Empty)));              // not filterable
        QVERIFY(!bar.addCondition(condition(QStringLiteral("nothing"), FilterOp::Empty)));
        QVERIFY(bar.conditions().isEmpty());
    }

    void barHidesWithoutFilterableFields()
    {
        StaticSchema plain({QStringLiteral("demo"), QStringLiteral("plain"), {}});
        plain.add(QStringLiteral("name"), QStringLiteral("Имя"), FieldType::String);
        RecordFilterBar bar;
        bar.setSchema(plain.schema());
        QVERIFY(bar.isHidden());
        bar.setSchema(demoRecordSchema());
        QVERIFY(!bar.isHidden());
    }

    void aNewSchemaDropsConditionsOnFieldsItLacks()
    {
        RecordFilterBar bar;
        bar.setSchema(demoRecordSchema());
        bar.addCondition(condition(QStringLiteral("count"), FilterOp::Equals, FieldValue::integer(5)));
        QSignalSpy changed(&bar, &RecordFilterBar::conditionsChanged);
        bar.setSchema(demoRecordSchema()); // the same fields: nothing changes
        QCOMPARE(changed.size(), 0);
        QCOMPARE(bar.conditions().size(), 1);
        bar.setSchema(EntitySchema());
        QCOMPARE(changed.size(), 1);
        QVERIFY(bar.conditions().isEmpty());
        QCOMPARE(bar.chipCount(), 0);
    }

    void aChipIsReachableFromTheKeyboard()
    {
        RecordFilterBar bar;
        bar.setSchema(demoRecordSchema());
        bar.addCondition(condition(QStringLiteral("count"), FilterOp::Equals, FieldValue::integer(5)));
        bar.addCondition(condition(QStringLiteral("amount"), FilterOp::Empty));
        QCOMPARE(bar.addButton()->focusPolicy(), Qt::StrongFocus);
        QCOMPARE(bar.savedButton()->focusPolicy(), Qt::StrongFocus);
        QCOMPARE(bar.resetButton()->focusPolicy(), Qt::StrongFocus);
        FilterChip *first = bar.chip(0);
        QCOMPARE(first->label()->focusPolicy(), Qt::StrongFocus);
        QCOMPARE(first->removeButton()->focusPolicy(), Qt::StrongFocus);
        QVERIFY(first->label()->accessibleName().contains(QStringLiteral("Количество = 5")));
        QVERIFY(first->removeButton()->accessibleName().startsWith(QStringLiteral("Убрать фильтр")));
        QVERIFY(!bar.addButton()->accessibleName().isEmpty());
        QTest::keyClick(first->label(), Qt::Key_Delete);
        QCOMPARE(bar.chipCount(), 1);
        QCOMPARE(bar.conditions().first().field, QStringLiteral("amount"));
    }

    // --- saved sets ---

    void savedSetsAreSavedChosenRenamedAndDeleted()
    {
        RecordFilterBar bar;
        bar.setSchema(demoRecordSchema());
        bar.setStorageKey(QStringLiteral("test/bar/filters"));
        const FilterCondition five = condition(QStringLiteral("count"), FilterOp::Equals, FieldValue::integer(5));
        const FilterCondition empty = condition(QStringLiteral("amount"), FilterOp::Empty);
        QVERIFY(!bar.saveCurrent(QStringLiteral("Ничего"))); // no conditions to keep
        bar.addCondition(five);
        bar.addCondition(empty);
        QVERIFY(bar.saveCurrent(QStringLiteral("Мои")));
        QCOMPARE(bar.savedNames(), (QStringList{"Мои"}));

        bar.reset();
        QVERIFY(bar.conditions().isEmpty());
        QSignalSpy changed(&bar, &RecordFilterBar::conditionsChanged);
        QVERIFY(bar.applySaved(QStringLiteral("мои")));
        QCOMPARE(bar.conditions(), (QVector<FilterCondition>{five, empty}));
        QCOMPARE(bar.chipCount(), 2);
        QCOMPARE(changed.size(), 1);
        QVERIFY(!bar.applySaved(QStringLiteral("Нет такого")));

        QVERIFY(bar.renameSaved(QStringLiteral("Мои"), QStringLiteral("Рабочие")));
        QCOMPARE(bar.savedNames(), (QStringList{"Рабочие"}));
        QVERIFY(bar.deleteSaved(QStringLiteral("Рабочие")));
        QVERIFY(bar.savedNames().isEmpty());
        QVERIFY(!bar.applySaved(QStringLiteral("Рабочие")));
    }

    void savedMenuListsTheSets()
    {
        RecordFilterBar bar;
        bar.setSchema(demoRecordSchema());
        bar.setStorageKey(QStringLiteral("test/menu/filters"));
        bar.addCondition(condition(QStringLiteral("amount"), FilterOp::Empty));
        QVERIFY(bar.saveCurrent(QStringLiteral("Без суммы")));
        emit bar.savedMenu()->aboutToShow();
        QStringList texts;
        for (const QAction *action : bar.savedMenu()->actions())
            texts << action->text();
        QVERIFY(texts.contains(QStringLiteral("Без суммы")));
        QVERIFY(texts.contains(QStringLiteral("Сохранить текущие…")));
        QVERIFY(texts.contains(QStringLiteral("Переименовать")));
        QVERIFY(texts.contains(QStringLiteral("Удалить")));
        // Choosing a set from the menu applies it.
        bar.reset();
        for (QAction *action : bar.savedMenu()->actions())
            if (action->text() == QStringLiteral("Без суммы"))
                action->trigger();
        QCOMPARE(bar.conditions().size(), 1);
        // Opening the menu again does not pile up entries.
        emit bar.savedMenu()->aboutToShow();
        QCOMPARE(bar.savedMenu()->actions().size(), texts.size());
    }

    void savedSetPromptsOpenAfterTheMenuActivation()
    {
        QWidget host;
        auto *bar = new RecordFilterBar(&host);
        bar->setSchema(demoRecordSchema());
        bar->setStorageKey(QStringLiteral("test/prompt/filters"));
        bar->addCondition(condition(QStringLiteral("amount"), FilterOp::Empty));
        QVERIFY(bar->saveCurrent(QStringLiteral("Мои")));
        host.resize(600, 200);
        host.show();
        QApplication::setActiveWindow(&host);
        const auto prompt = [&host](const QString &title) -> QInputDialog * {
            for (auto *dialog : host.findChildren<QInputDialog *>())
                if (dialog->isVisible() && dialog->windowTitle() == title)
                    return dialog;
            return nullptr;
        };
        // A prompt with its own event loop inside the menu activation outlived what the menu acts on: the
        // bar (and its menu) could be gone when the prompt returned.
        const auto choose = [&host](QMenu *menu, const QString &text) {
            bool shownInsideMenu = false;
            bool returned = false;
            QTimer guard;
            guard.setInterval(10);
            QObject::connect(&guard, &QTimer::timeout, &host, [&] {
                for (auto *dialog : host.findChildren<QInputDialog *>())
                    if (dialog->isVisible() && !returned) {
                        shownInsideMenu = true;
                        dialog->reject();
                    }
            });
            guard.start();
            for (auto *action : menu->actions())
                if (action->text() == text)
                    menu->setActiveAction(action);
            QTest::keyClick(menu, Qt::Key_Return);
            returned = true;
            return !shownInsideMenu;
        };
        const auto unselectedModal = [](QInputDialog *dialog) {
            QCoreApplication::processEvents();
            if (dialog->windowModality() != Qt::WindowModal)
                return false;
            for (auto *field : dialog->findChildren<QLineEdit *>())
                if (field->hasSelectedText())
                    return false;
            return true;
        };

        auto *menu = bar->savedMenu();
        menu->popup(host.mapToGlobal(QPoint(10, 10)));
        QTRY_VERIFY(menu->isVisible());
        QVERIFY2(choose(menu, QStringLiteral("Сохранить текущие…")), "the save prompt ran inside the menu");
        QTRY_VERIFY(prompt(QStringLiteral("Сохранить фильтры")));
        auto *save = prompt(QStringLiteral("Сохранить фильтры"));
        QVERIFY(unselectedModal(save));
        save->setTextValue(QStringLiteral(" Рабочие "));
        save->accept();
        QCOMPARE(bar->savedNames(), (QStringList{QStringLiteral("Мои"), QStringLiteral("Рабочие")}));

        menu->popup(host.mapToGlobal(QPoint(10, 10)));
        QTRY_VERIFY(menu->isVisible());
        QMenu *rename = nullptr;
        for (auto *action : menu->actions())
            if (action->text() == QStringLiteral("Переименовать"))
                rename = action->menu();
        QVERIFY(rename);
        rename->popup(host.mapToGlobal(QPoint(40, 40)));
        QTRY_VERIFY(rename->isVisible());
        QVERIFY2(choose(rename, QStringLiteral("Мои")), "the rename prompt ran inside the menu");
        menu->close();
        QTRY_VERIFY(prompt(QStringLiteral("Переименовать набор")));
        const QPointer<QInputDialog> renaming(prompt(QStringLiteral("Переименовать набор")));
        QCOMPARE(renaming->textValue(), QStringLiteral("Мои"));
        QVERIFY(unselectedModal(renaming));
        // The list is rebuilt while the prompt is open: the prompt goes with the bar, nothing is renamed.
        delete bar;
        QVERIFY(renaming.isNull());
        RecordFilterBar reopened;
        reopened.setSchema(demoRecordSchema());
        reopened.setStorageKey(QStringLiteral("test/prompt/filters"));
        QCOMPARE(reopened.savedNames(), (QStringList{QStringLiteral("Мои"), QStringLiteral("Рабочие")}));
    }

    void savedSetsWaitForAStorageKey()
    {
        RecordFilterBar bar;
        bar.setSchema(demoRecordSchema());
        QVERIFY(!bar.savedButton()->isEnabled());
        bar.addCondition(condition(QStringLiteral("amount"), FilterOp::Empty));
        QVERIFY(!bar.saveCurrent(QStringLiteral("Набор")));
        bar.setStorageKey(QStringLiteral("test/late/filters"));
        QVERIFY(bar.savedButton()->isEnabled());
        QVERIFY(bar.saveCurrent(QStringLiteral("Набор")));
    }

    // --- the list ---

    void theListAsksTheSourceForTheFilters()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordListView view(&source);
        view.setAccountScope(QStringLiteral("filters-a"));
        QTRY_COMPARE(view.model()->state(), State::Ready);
        QCOMPARE(view.model()->rowCount(), 5);
        QVERIFY(!view.filterBar()->addButton()->isHidden());
        QVERIFY(view.filterBar()->isHidden()); // the chip row waits for a condition

        view.filterBar()->addCondition(condition(QStringLiteral("priority"), FilterOp::AnyOf,
                                                 FieldValue::reference(FieldType::Enumeration, QStringLiteral("high"))));
        QTRY_COMPARE(ids(*view.model()), (QStringList{"1"}));
        QCOMPARE(view.model()->query().filters.size(), 1);

        view.filterBar()->addCondition(condition(QStringLiteral("amount"), FilterOp::NotEmpty));
        QTRY_COMPARE(view.model()->query().filters.size(), 2);
        QTRY_COMPARE(ids(*view.model()), (QStringList{"1"}));

        view.filterBar()->resetButton()->click();
        QTRY_COMPARE(ids(*view.model()), (QStringList{"1", "2", "3", "4", "5"}));
        QVERIFY(view.model()->query().filters.isEmpty());
    }

    void noMatchesSaysSo()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordListView view(&source);
        view.setAccountScope(QStringLiteral("filters-b"));
        QTRY_COMPARE(view.model()->state(), State::Ready);
        view.filterBar()->addCondition(condition(QStringLiteral("title"), FilterOp::Contains,
                                                 FieldValue::text(QStringLiteral("zzz"), FieldType::String)));
        QTRY_COMPARE(view.model()->state(), State::Empty);
        QCOMPARE(view.stateLabel()->text(), QStringLiteral("Ничего не найдено"));
    }

    void filtersAndSearchCombine()
    {
        const EntitySchema schema = demoRecordSchema();
        MemoryRecordSource source(schema, 0);
        source.seed(demoRecords(schema));
        RecordListView view(&source);
        view.setAccountScope(QStringLiteral("filters-c"));
        QTRY_COMPARE(view.model()->state(), State::Ready);
        view.filterBar()->addCondition(condition(QStringLiteral("count"), FilterOp::Range, FieldValue::integer(8)));
        QTRY_COMPARE(ids(*view.model()), (QStringList{"1", "4", "5"}));
        view.model()->setSearch(QStringLiteral("договор"));
        QTRY_COMPARE(ids(*view.model()), (QStringList{"5"}));
        QCOMPARE(view.model()->query().filters.size(), 1);
    }

    void relativeDatesUseTheUsersZone()
    {
        const EntitySchema schema = demoRecordSchema();
        const FieldDescriptor &created = *schema.field(QStringLiteral("createdAt"));
        MemoryRecordSource source(schema, 0);
        Record now;
        now.id = QStringLiteral("100");
        now.set(created, FieldValue::dateTime(QDateTime::currentDateTimeUtc()));
        Record old;
        old.id = QStringLiteral("101");
        old.set(created, FieldValue::dateTime(QDateTime::currentDateTimeUtc().addDays(-3)));
        Record never;
        never.id = QStringLiteral("102");
        source.seed({now, old, never});
        RecordListView view(&source);
        view.setCulture(moscowCulture());
        view.setAccountScope(QStringLiteral("filters-d"));
        QTRY_COMPARE(view.model()->state(), State::Ready);
        QCOMPARE(view.model()->rowCount(), 3);

        view.filterBar()->addCondition(condition(QStringLiteral("createdAt"), FilterOp::Range, FieldValue(), FieldValue(), FilterPeriod::Today));
        QTRY_COMPARE(ids(*view.model()), (QStringList{"100"}));
        // The request carries days of the user's zone, not the period itself.
        const FieldFilter sent = view.model()->query().filters.first();
        QCOMPARE(sent.op, FilterOp::Range);
        QCOMPARE(sent.value.toDateTime().offsetFromUtc(), 3 * 3600);
        QCOMPARE(sent.value.toDateTime().time(), QTime(0, 0));
        QCOMPARE(sent.upper.toDateTime().time(), QTime(23, 59, 59, 999));
    }

    void reloadKeepsTheFilterAndResolvesThePeriodAgain()
    {
        const EntitySchema schema = demoRecordSchema();
        const FieldDescriptor &due = *schema.field(QStringLiteral("due"));
        const QDate today = QDateTime::currentDateTimeUtc().toTimeZone(QTimeZone(3 * 3600)).date();
        MemoryRecordSource source(schema, 0);
        Record thisMonth;
        thisMonth.id = QStringLiteral("100");
        thisMonth.set(due, FieldValue::date(today));
        Record lastYear;
        lastYear.id = QStringLiteral("101");
        lastYear.set(due, FieldValue::date(today.addYears(-1)));
        source.seed({thisMonth, lastYear});
        RecordListView view(&source);
        view.setCulture(moscowCulture());
        view.setAccountScope(QStringLiteral("filters-e"));
        QTRY_COMPARE(view.model()->state(), State::Ready);
        view.filterBar()->addCondition(condition(QStringLiteral("due"), FilterOp::Range, FieldValue(), FieldValue(), FilterPeriod::ThisMonth));
        QTRY_COMPARE(ids(*view.model()), (QStringList{"100"}));
        view.load();
        QTRY_COMPARE(ids(*view.model()), (QStringList{"100"}));
        QCOMPARE(view.filterBar()->conditions().size(), 1);
    }

    void savedSetsBelongToTheAccountAndTheEntity()
    {
        const EntitySchema schema = demoRecordSchema();
        {
            MemoryRecordSource source(schema, 0);
            source.seed(demoRecords(schema));
            RecordListView view(&source);
            view.setAccountScope(QStringLiteral("portal-a"));
            QTRY_COMPARE(view.model()->state(), State::Ready);
            view.filterBar()->addCondition(condition(QStringLiteral("amount"), FilterOp::NotEmpty));
            QVERIFY(view.filterBar()->saveCurrent(QStringLiteral("С суммой")));
        }
        {
            MemoryRecordSource source(schema, 0);
            source.seed(demoRecords(schema));
            RecordListView view(&source);
            view.setAccountScope(QStringLiteral("portal-a"));
            QTRY_COMPARE(view.model()->state(), State::Ready);
            QCOMPARE(view.filterBar()->savedNames(), (QStringList{"С суммой"}));
            QVERIFY(view.filterBar()->conditions().isEmpty());
            QVERIFY(view.filterBar()->applySaved(QStringLiteral("С суммой")));
            QTRY_COMPARE(ids(*view.model()), (QStringList{"1", "2", "3", "5"}));

            // Another account does not see it, and forgets the filters of the first one.
            view.setAccountScope(QStringLiteral("portal-b"));
            QVERIFY(view.filterBar()->conditions().isEmpty());
            QTRY_COMPARE(view.model()->state(), State::Ready);
            QVERIFY(view.filterBar()->savedNames().isEmpty());
            QCOMPARE(view.model()->rowCount(), 5);
        }
    }

private:
    QTemporaryDir m_settings;
};

QTEST_MAIN(UiRecordFiltersTest)
#include "tst_ui_record_filters.moc"
