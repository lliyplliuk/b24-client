#include "pilot_fixture.h"

#include "core/demo_backend.h"
#include "ui/calendar/calendar_panel.h"
#include "ui/calendar/calendar_section.h"
#include "ui/calendar/calendar_sidebar.h"
#include "ui/calendar/mini_calendar.h"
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
#include <QHBoxLayout>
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

bool hasReadableWidth(const QPushButton &button)
{
    return button.width() >= button.sizeHint().boundedTo(button.maximumSize()).width();
}

// A wide window leaves the sidebar room to spare: a few pixels above the width the section needs,
// so that the sidebar opens for good instead of exactly on the border, where a pixel of rounding
// would fold it again.
constexpr int kWideWindowMargin = 8;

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
        QString color;
        for (const auto &calendar : section.panel()->calendars())
            if (calendar.name == QStringLiteral("Мой календарь"))
                color = QColor(calendar.color).name();
        QVERIFY(!color.isEmpty());
        // The box takes the calendar's colour (its edge, clear of the tick).
        check->resize(check->sizeHint());
        const auto image = check->grab().toImage();
        QCOMPARE(image.pixelColor(2, image.height() / 2).name(), color);
        QVERIFY(check->icon().isNull()); // no separate dot beside it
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
            section.widget()->resize(1300, 600); // wide: nothing folds by itself
            section.widget()->show();
            QVERIFY(!section.sidebar()->isCollapsed());
            const auto expanded = section.sidebar()->width();
            button(section.widget(), QStringLiteral("Скрыть список календарей"))->click();
            QVERIFY(section.sidebar()->isCollapsed());
            QVERIFY(section.sidebar()->width() < expanded);
            QVERIFY(!named<QCalendarWidget>(section.widget(), QStringLiteral("Мини-календарь"))->isVisible());
        }
        ui::CalendarSection again(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        again.widget()->resize(1300, 600);
        again.widget()->show();
        QVERIFY(again.sidebar()->isCollapsed());
        button(again.widget(), QStringLiteral("Показать список календарей"))->click();
        QVERIFY(named<QCalendarWidget>(again.widget(), QStringLiteral("Мини-календарь"))->isVisible());
        forgetCollapsedState();
    }

    void miniCalendarMarksTheDateItIsGiven()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        StubCalendar api;
        backend->domains().add(&api);
        ui::CalendarSection section(ui::SectionContext{backend.get(), false, nullptr, nullptr});
        auto *mini = qobject_cast<ui::MiniCalendar *>(named<QCalendarWidget>(section.widget(), QStringLiteral("Мини-календарь")));
        QVERIFY(mini);
        const auto tomorrow = QDate::currentDate().addDays(1);
        section.sidebar()->setToday(tomorrow);
        QCOMPARE(mini->today(), tomorrow);
    }

    // A narrow window: the toolbar buttons keep their text, the sidebar folds by itself; a wide one
    // shows it again; the user's own choice beats the automatic one.
    void narrowWindowFoldsTheSidebarAndKeepsTheToolbarReadable()
    {
        forgetCollapsedState();
        DemoBackend backend;
        QWidget host;
        host.setMinimumSize(100, 100); // the shell's window is not held to the section's minimum either
        auto *layout = new QHBoxLayout(&host);
        layout->setContentsMargins(0, 0, 0, 0);
        ui::CalendarSection section(ui::SectionContext{&backend, false, &host, nullptr});
        layout->addWidget(section.widget());
        host.setStyleSheet(workspace::styleSheet());
        host.resize(780, 600); // a 900 px window less the rail
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        const auto *root = section.widget();
        const QStringList names{QStringLiteral("Создать событие"), QStringLiteral("Сегодня"), QStringLiteral("Назад"),
                                QStringLiteral("Вперёд"), QStringLiteral("День"), QStringLiteral("Неделя"),
                                QStringLiteral("Месяц"), QStringLiteral("Список")};
        const auto readable = [&] {
            for (const auto &name : names) {
                auto *toolbarButton = button(root, name);
                if (!toolbarButton || !hasReadableWidth(*toolbarButton))
                    return false;
            }
            return true;
        };
        QTRY_VERIFY(section.sidebar()->isCollapsed());
        QVERIFY(readable());
        // The period title gives way instead of the buttons.
        auto *title = named<QLabel>(root, QStringLiteral("Период"));
        QVERIFY(title->isVisible());
        QCOMPARE(title->text(), section.panel()->period().title()); // whole, not cut with «…»

        // A wide window: the sidebar unfolds again. The width follows the toolbar's own need, the way
        // the section decides it, so that the font does not decide whether the sidebar fits beside it.
        // The margin keeps the window clear of the threshold the section folds at.
        const auto wide = ui::CalendarSidebar::expandedWidth()
            + qMax(section.panel()->minimumSizeHint().width(), section.panel()->wholeToolbarWidth())
            + kWideWindowMargin;
        host.resize(wide, 600);
        QTRY_VERIFY(!section.sidebar()->isCollapsed());
        QVERIFY(readable());

        // The user opens it in a narrow window: it stays open; the user folds it in a wide one: it stays folded.
        host.resize(780, 600);
        QTRY_VERIFY(section.sidebar()->isCollapsed());
        button(root, QStringLiteral("Показать список календарей"))->click();
        QVERIFY(!section.sidebar()->isCollapsed());
        host.resize(790, 600);
        QTest::qWait(50);
        QVERIFY(!section.sidebar()->isCollapsed());
        host.resize(1160, 600);
        button(root, QStringLiteral("Скрыть список календарей"))->click();
        QVERIFY(section.sidebar()->isCollapsed());
        host.resize(1170, 600);
        QTest::qWait(50);
        QVERIFY(section.sidebar()->isCollapsed());
        forgetCollapsedState();
    }

    // Sweeping the width over the border and back: the title's place and the sidebar's state change
    // once each way, and the same width twice gives the same layout (no flapping at the border).
    void layoutDecisionsAreStableAcrossTheBorder()
    {
        int unstable = 0;
        forgetCollapsedState();
        DemoBackend backend;
        QWidget host;
        host.setMinimumSize(100, 100);
        auto *layout = new QHBoxLayout(&host);
        layout->setContentsMargins(0, 0, 0, 0);
        ui::CalendarSection section(ui::SectionContext{&backend, false, &host, nullptr});
        layout->addWidget(section.widget());
        host.setStyleSheet(workspace::styleSheet());
        host.resize(1300, 600);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        const auto *root = section.widget();
        auto *title = named<QLabel>(root, QStringLiteral("Период"));
        auto *today = button(root, QStringLiteral("Сегодня"));
        const auto state = [&] {
            for (int round = 0; round < 4; ++round) // the sidebar folds, then the panel is wider: let it settle
                QCoreApplication::processEvents();
            const bool below = title->mapTo(section.panel(), QPoint(0, 0)).y() > today->mapTo(section.panel(), QPoint(0, 0)).y();
            return QPair<bool, bool>(below, section.sidebar()->isCollapsed());
        };
        const auto sweep = [&](int from, int to) {
            int changesBelow = 0, changesFolded = 0;

            auto last = state();
            const int step = from < to ? 1 : -1;
            for (int width = from; width != to + step; width += step) {
                host.resize(width, 600);
                const auto now = state();
                const auto again = (host.resize(width, 600), state());
                unstable += again != now; // the same width twice must change nothing
                changesBelow += now.first != last.first;
                changesFolded += now.second != last.second;
                last = now;
            }
            return QPair<int, int>(changesBelow, changesFolded);
        };
        const auto down = sweep(1300, 600);
        QCOMPARE(unstable, 0);
        QVERIFY2(down.first <= 1 && down.second <= 1, qPrintable(QStringLiteral("down %1 %2").arg(down.first).arg(down.second)));
        const auto up = sweep(600, 1300);
        QCOMPARE(unstable, 0);
        QVERIFY2(up.first <= 1 && up.second <= 1, qPrintable(QStringLiteral("up %1 %2").arg(up.first).arg(up.second)));
        forgetCollapsedState();
    }

    // Below the width at which the buttons alone fit, the mode buttons go to the second line with the
    // title instead of being cut: at every width in the sweep every toolbar button keeps its text and
    // stays inside the panel, the mode buttons change place once each way, and the same width twice
    // gives the same place.
    void modeButtonsMoveToTheSecondLineWhenTheToolbarIsShort()
    {
        forgetCollapsedState();
        DemoBackend backend;
        QWidget host;
        host.setMinimumSize(100, 100);
        auto *layout = new QHBoxLayout(&host);
        layout->setContentsMargins(0, 0, 0, 0);
        ui::CalendarSection section(ui::SectionContext{&backend, false, &host, nullptr});
        layout->addWidget(section.widget());
        host.setStyleSheet(workspace::styleSheet());
        host.resize(1300, 600);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        const auto *root = section.widget();
        auto *today = button(root, QStringLiteral("Сегодня"));
        auto *month = button(root, QStringLiteral("Месяц"));
        const QStringList names{QStringLiteral("Создать событие"), QStringLiteral("Сегодня"), QStringLiteral("Назад"),
                                QStringLiteral("Вперёд"), QStringLiteral("День"), QStringLiteral("Неделя"),
                                QStringLiteral("Месяц"), QStringLiteral("Список")};
        int unreadable = 0;
        const auto below = [&] {
            for (int round = 0; round < 4; ++round)
                QCoreApplication::processEvents();
            const auto panel = section.panel();
            for (const auto &name : names) {
                auto *toolbarButton = button(root, name);
                const auto left = toolbarButton->mapTo(panel, QPoint(0, 0)).x();
                if (!hasReadableWidth(*toolbarButton) || left + toolbarButton->width() > panel->width())
                    ++unreadable;
            }
            return month->mapTo(section.panel(), QPoint(0, 0)).y() > today->mapTo(section.panel(), QPoint(0, 0)).y();
        };
        int unstable = 0;
        const auto sweep = [&](int from, int to) {
            int changes = 0;
            auto last = below();
            const int step = from < to ? 1 : -1;
            for (int width = from; width != to + step; width += step) {
                host.resize(width, 600);
                const bool now = below();
                host.resize(width, 600);
                unstable += below() != now;
                changes += now != last;
                last = now;
            }
            return changes;
        };
        QVERIFY(!below());
        QCOMPARE(sweep(1300, 640), 1);
        QVERIFY(below());
        QCOMPARE(sweep(640, 1300), 1);
        QVERIFY(!below());
        QCOMPARE(unstable, 0);
        QCOMPARE(unreadable, 0);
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
