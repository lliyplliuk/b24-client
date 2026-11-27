#include "pilot_fixture.h"

#include "core/demo_backend.h"
#include "ui/calendar/calendar_panel.h"
#include "ui/calendar/calendar_section.h"
#include "ui/calendar/calendar_sidebar.h"
#include "ui/universal/time_grid.h"
#include "ui/workspace_theme.h"

#include <QAbstractButton>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTest>

using namespace bx;
using namespace bx::test;

namespace {

// Calendar domain that answers nothing by itself: the test hands in the calendars and the outcomes.
class StubCalendar final : public CalendarApi {
public:
    QString requestCalendars() override { return calendarRequests.emplaceBack(nextRequestId()); }
    QString requestEvents(const CalendarRange &) override { return nextRequestId(); }
    QString respondToInvitation(const CalendarEvent &, AttendeeStatus, RecurrenceScope) override { return nextRequestId(); }
    QString createEvent(const CalendarEvent &) override { return nextRequestId(); }
    QString updateEvent(const CalendarEvent &, const CalendarEvent &, RecurrenceScope) override { return nextRequestId(); }
    QString deleteEvent(const CalendarEvent &, RecurrenceScope) override { return nextRequestId(); }
    QString moveEvent(const CalendarEvent &, const QDateTime &, const QDateTime &, RecurrenceScope) override
    {
        return nextRequestId();
    }
    QString setCalendarVisible(const QString &, bool) override { return lastVisible = nextRequestId(); }
    QString trackUserCalendars(const QString &) override { return nextRequestId(); }
    QString untrackCalendar(const QString &) override { return nextRequestId(); }

    QStringList calendarRequests;
    QString lastVisible;
};

template<typename Widget>
Widget *named(const QWidget *root, const QString &name)
{
    return findAccessible<Widget>(root, name);
}

QCheckBox *shown(const QWidget *root, const QString &calendar)
{
    return named<QCheckBox>(root, QStringLiteral("Показывать: %1").arg(calendar));
}

QPushButton *button(const QWidget *root, const QString &name)
{
    return named<QPushButton>(root, name);
}

CalendarSection own(const QString &id, const QString &name)
{
    return {id, name, QStringLiteral("#215c70"), QStringLiteral("user"), QStringLiteral("1"), CalendarOwnership::Own,
            true, true};
}

QAction *menuAction(const QWidget *root, const QString &calendar, const QString &text)
{
    auto *more = button(root, QStringLiteral("Действия с календарём: %1").arg(calendar));
    if (!more || !more->menu())
        return nullptr;
    for (auto *action : more->menu()->actions())
        if (action->text() == text)
            return action;
    return nullptr;
}

void forgetCollapsedState()
{
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("bitrix24-client"),
                       QStringLiteral("bitrix24-client"));
    settings.remove(QStringLiteral("calendar/sidebarCollapsed"));
}

} // namespace

class UiCalendarSidebarTest final : public PilotFixture {
    Q_OBJECT
private slots:
    void calendarColorsAreClearlyDistinct()
    {
        const auto choices = ui::CalendarSidebar::colorChoices();
        QCOMPARE(choices.size(), 8);
        for (int i = 0; i < choices.size(); ++i) {
            for (int j = i + 1; j < choices.size(); ++j) {
                const QColor a(choices.at(i)), b(choices.at(j));
                const auto hue = [](const QColor &c) { return c.hslHue() < 0 ? 0.0 : c.hslHue(); };
                double dh = qAbs(hue(a) - hue(b));
                dh = qMin(dh, 360 - dh);
                const double dl = qAbs(a.lightnessF() - b.lightnessF()) * 100;
                const double ds = qAbs(a.hslSaturationF() - b.hslSaturationF()) * 100;
                QVERIFY2(dh >= 20 || dl >= 15 || ds >= 40, qPrintable(choices.at(i) + QLatin1Char(' ') + choices.at(j)));
            }
        }
    }

    void groupsCalendarsWithColorAndCheckbox()
    {
        DemoBackend backend;
        ui::CalendarSection section(ui::SectionContext{&backend, false, nullptr, nullptr});
        section.refresh(ui::SectionRefresh::Shown);
        QTRY_VERIFY(shown(section.widget(), QStringLiteral("Мой календарь")));
        for (const auto &group : {QStringLiteral("Мои календари"), QStringLiteral("Общие календари"),
                                  QStringLiteral("Переговорные"), QStringLiteral("Календари коллег")})
            QVERIFY2(named<QLabel>(section.widget(), group), qPrintable(group));
        auto *check = shown(section.widget(), QStringLiteral("Мой календарь"));
        QVERIFY(check->isChecked());
        QVERIFY(!check->icon().isNull()); // the colour dot
        QVERIFY(shown(section.widget(), QStringLiteral("Календарь компании")));
        QVERIFY(shown(section.widget(), QStringLiteral("Переговорная «Байкал»")));
        QVERIFY(button(section.widget(), QStringLiteral("Убрать календарь: Ирина Соколова")));
        QVERIFY(menuAction(section.widget(), QStringLiteral("Мой календарь"), QStringLiteral("Изменить")));
        QVERIFY(!button(section.widget(), QStringLiteral("Убрать календарь: Мой календарь")));
    }

    void visibilityHidesEventsAtOnce()
    {
        DemoBackend backend;
        ui::CalendarSection section(ui::SectionContext{&backend, false, nullptr, nullptr});
        section.widget()->resize(1200, 700);
        section.widget()->show();
        section.refresh(ui::SectionRefresh::Shown);
        QTRY_VERIFY(!section.panel()->events().isEmpty() && !section.panel()->calendars().isEmpty());
        const auto all = section.panel()->grid()->state().items.size();
        int mine = 0;
        for (const auto &event : section.panel()->events())
            if (event.sectionId == QStringLiteral("s-my"))
                ++mine;
        QVERIFY(mine > 0);
        shown(section.widget(), QStringLiteral("Мой календарь"))->click();
        QCOMPARE(section.panel()->grid()->state().items.size(), all - mine); // before the domain answers
        QTRY_VERIFY(!shown(section.widget(), QStringLiteral("Мой календарь"))->isChecked());
        QTest::qWait(50);
        QCOMPARE(section.panel()->grid()->state().items.size(), all - mine);
        shown(section.widget(), QStringLiteral("Мой календарь"))->click();
        QCOMPARE(section.panel()->grid()->state().items.size(), all);
    }

    void failedVisibilityPutsTheCalendarsBack()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        section.refresh(ui::SectionRefresh::Shown);
        emit api.calendarsLoaded(api.calendarRequests.last(), {own("s-a", "Работа")});
        auto *check = shown(section.widget(), QStringLiteral("Работа"));
        QVERIFY(check);
        check->click();
        QVERIFY(!section.panel()->calendars().first().visible);
        const auto reads = api.calendarRequests.size();
        emit api.actionFailed(api.lastVisible, CalendarAction::SetCalendarVisible, QStringLiteral("Нет связи"));
        QCOMPARE(api.calendarRequests.size(), reads + 1); // the panel reads the portal's state again
        emit api.calendarsLoaded(api.calendarRequests.last(), {own("s-a", "Работа")});
        QTRY_VERIFY(shown(section.widget(), QStringLiteral("Работа"))->isChecked());
        QCOMPARE(section.sidebar()->statusText(), QStringLiteral("Нет связи"));
    }

    void addsAndRemovesAColleaguesCalendar()
    {
        DemoBackend backend;
        ui::CalendarSection section(ui::SectionContext{&backend, false, nullptr, nullptr});
        section.widget()->resize(1200, 800);
        section.widget()->show();
        section.refresh(ui::SectionRefresh::Shown);
        QTRY_VERIFY(shown(section.widget(), QStringLiteral("Мой календарь")));
        QVERIFY(!shown(section.widget(), QStringLiteral("Тимлид")));
        button(section.widget(), QStringLiteral("Добавить календарь коллеги"))->click();
        auto *block = section.widget()->findChild<QFrame *>(QStringLiteral("calendarPeopleBlock"));
        QVERIFY(block && block->isVisible());
        QListWidget *list = block->findChild<QListWidget *>();
        QVERIFY(list);
        QTRY_VERIFY(list->count() > 0);
        QListWidgetItem *chosen = nullptr;
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->text().contains(QStringLiteral("Тимлид")))
                chosen = list->item(i);
        QVERIFY(chosen);
        list->setCurrentItem(chosen);
        emit list->itemClicked(chosen);
        QTRY_VERIFY(shown(section.widget(), QStringLiteral("Тимлид")));
        QVERIFY(!block->isVisible());
        button(section.widget(), QStringLiteral("Убрать календарь: Тимлид"))->click();
        QTRY_VERIFY(!shown(section.widget(), QStringLiteral("Тимлид")));
    }

    void createsRenamesRecolorsAndDeletesAnOwnCalendar()
    {
        DemoBackend backend;
        ui::CalendarSection section(ui::SectionContext{&backend, false, nullptr, nullptr});
        section.widget()->resize(1200, 800);
        section.widget()->show();
        section.refresh(ui::SectionRefresh::Shown);
        QTRY_VERIFY(shown(section.widget(), QStringLiteral("Мой календарь")));
        const auto *root = section.widget();

        button(root, QStringLiteral("Новый календарь"))->click();
        auto *editor = root->findChild<QFrame *>(QStringLiteral("calendarEditor"));
        QVERIFY(editor->isVisible());
        QVERIFY(!button(root, QStringLiteral("Сохранить"))->isEnabled()); // no name yet
        auto *name = named<QLineEdit>(root, QStringLiteral("Название календаря"));
        name->setText(QStringLiteral("Семья"));
        const auto colors = ui::CalendarSidebar::colorChoices();
        QVERIFY(colors.size() >= 2);
        button(root, QStringLiteral("Цвет %1").arg(colors.at(1)))->click();
        button(root, QStringLiteral("Сохранить"))->click();
        QVERIFY(!editor->isVisible());
        QTRY_VERIFY(shown(root, QStringLiteral("Семья")));
        QCOMPARE(section.panel()->calendars().last().color, colors.at(1));

        menuAction(root, QStringLiteral("Семья"), QStringLiteral("Изменить"))->trigger();
        QVERIFY(editor->isVisible());
        QCOMPARE(name->text(), QStringLiteral("Семья"));
        name->setText(QStringLiteral("Дом"));
        button(root, QStringLiteral("Цвет %1").arg(colors.at(2)))->click();
        button(root, QStringLiteral("Сохранить"))->click();
        QTRY_VERIFY(shown(root, QStringLiteral("Дом")));
        QVERIFY(!shown(root, QStringLiteral("Семья")));
        QCOMPARE(section.panel()->calendars().last().color, colors.at(2));

        menuAction(root, QStringLiteral("Дом"), QStringLiteral("Удалить"))->trigger();
        auto *confirm = root->findChild<QFrame *>(QStringLiteral("calendarDeleteConfirm"));
        QVERIFY(confirm->isVisible());
        button(root, QStringLiteral("Не удалять"))->click();
        QVERIFY(!confirm->isVisible());
        QVERIFY(shown(root, QStringLiteral("Дом")));
        menuAction(root, QStringLiteral("Дом"), QStringLiteral("Удалить"))->trigger();
        auto *really = confirm->findChild<QPushButton *>();
        QCOMPARE(really->accessibleName(), QStringLiteral("Удалить"));
        really->click();
        QTRY_VERIFY(!shown(root, QStringLiteral("Дом")));
    }

    void failedActionsShowTheReason()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api; // no own-calendar actions: the domain answers «не поддерживается»
        backend->domains().add(&api);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        section.refresh(ui::SectionRefresh::Shown);
        emit api.calendarsLoaded(api.calendarRequests.last(), {own("s-a", "Работа")});
        const auto *root = section.widget();
        QVERIFY(section.sidebar()->statusText().isEmpty());
        button(root, QStringLiteral("Новый календарь"))->click();
        named<QLineEdit>(root, QStringLiteral("Название календаря"))->setText(QStringLiteral("Семья"));
        button(root, QStringLiteral("Сохранить"))->click();
        QTRY_VERIFY(section.sidebar()->statusText().contains(QStringLiteral("не поддерживается")));
        QCOMPARE(section.panel()->calendars().size(), 1);
    }

    void collapsedStateIsKept()
    {
        forgetCollapsedState();
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        {
            ui::CalendarSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});
            section.widget()->show();
            QVERIFY(!section.sidebar()->isCollapsed());
            const auto expanded = section.sidebar()->width();
            button(section.widget(), QStringLiteral("Скрыть список календарей"))->click();
            QVERIFY(section.sidebar()->isCollapsed());
            QVERIFY(section.sidebar()->width() < expanded);
            QVERIFY(!named<QCalendarWidget>(section.widget(), QStringLiteral("Мини-календарь"))->isVisible());
        }
        ui::CalendarSection again(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        again.widget()->show();
        QVERIFY(again.sidebar()->isCollapsed());
        button(again.widget(), QStringLiteral("Показать список календарей"))->click();
        QVERIFY(named<QCalendarWidget>(again.widget(), QStringLiteral("Мини-календарь"))->isVisible());
        forgetCollapsedState();
    }

    void miniCalendarMovesThePeriod()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        auto *mini = named<QCalendarWidget>(section.widget(), QStringLiteral("Мини-календарь"));
        const auto date = QDate::currentDate().addDays(40);
        emit mini->clicked(date);
        const auto days = section.panel()->period().days();
        QVERIFY(std::find(days.begin(), days.end(), date) != days.end());
    }

    // With BX_SHOT_DIR set, saves the section with the sidebar as calendar-sidebar.png.
    void grabsTheSidebar()
    {
        const auto dir = qEnvironmentVariable("BX_SHOT_DIR");
        if (dir.isEmpty())
            QSKIP("BX_SHOT_DIR is not set");
        QDir().mkpath(dir);
        DemoBackend backend;
        ui::CalendarSection section(ui::SectionContext{&backend, false, nullptr, nullptr});
        section.widget()->setStyleSheet(workspace::styleSheet());
        section.widget()->resize(1180, 760);
        section.widget()->show();
        QVERIFY(QTest::qWaitForWindowExposed(section.widget()));
        section.refresh(ui::SectionRefresh::Shown);
        QTRY_VERIFY(shown(section.widget(), QStringLiteral("Мой календарь")));
        button(section.widget(), QStringLiteral("Новый календарь"))->click();
        QTest::qWait(100);
        QVERIFY(section.widget()->grab().save(QStringLiteral("%1/calendar-sidebar.png").arg(dir)));
    }
};

QTEST_MAIN(UiCalendarSidebarTest)
#include "tst_ui_calendar_sidebar.moc"
