#include "pilot_fixture.h"

#include "ui/section.h"
#include "ui/section_rail_painter.h"
#include "ui/section_registry.h"
#include "app/sections.h"
#include "core/visible_areas.h"

using namespace bx;
using namespace bx::test;

namespace {

struct ProbeLog {
    int activations = 0;
    int deactivations = 0;
    int shown = 0;
    QList<ui::SectionRefresh> refreshes;
    QList<bool> resets;
    QStringList failures;
};

class ProbeSection final : public ui::Section {
public:
    ProbeSection(ProbeLog &log, QWidget *parent) : m_log(log), m_widget(new QLabel(QStringLiteral("probe"), parent))
    {
        m_widget->setObjectName(QStringLiteral("probeSection"));
    }
    QWidget *widget() const override { return m_widget; }
    void activate() override { ++m_log.activations; }
    void deactivate() override { ++m_log.deactivations; }
    void shown() override { ++m_log.shown; }
    void refresh(ui::SectionRefresh kind) override { m_log.refreshes.append(kind); }
    void resetAccount(bool previousAccount) override { m_log.resets.append(previousAccount); }
    bool handleFailure(ui::SectionFailure &failure) override
    {
        if (!failure.operation.startsWith(QLatin1String("probe")))
            return false;
        m_log.failures.append(failure.operation);
        return true;
    }
    ui::SectionRailState railState() const override { return m_rail; }
    void setRail(const ui::SectionRailState &state)
    {
        m_rail = state;
        emit railStateChanged();
    }

private:
    ProbeLog &m_log;
    QWidget *m_widget;
    ui::SectionRailState m_rail;
};

ui::SectionDescriptor probe(const QString &id, ProbeLog &log, ProbeSection **created = nullptr)
{
    ui::SectionDescriptor descriptor;
    descriptor.id = id;
    descriptor.title = QStringLiteral("Проба");
    descriptor.icon = ui::Glyph::Task;
    descriptor.create = [&log, created](const ui::SectionContext &context) {
        auto *section = new ProbeSection(log, context.parent);
        if (created)
            *created = section;
        return section;
    };
    return descriptor;
}

} // namespace

class UiSectionsTest : public PilotFixture {
    Q_OBJECT

private slots:
    void registryKeepsOrderAndRejectsDuplicates()
    {
        ProbeLog log;
        ui::SectionRegistry registry;
        QVERIFY(registry.add(probe(QStringLiteral("a"), log)));
        QVERIFY(registry.add(probe(QStringLiteral("b"), log)));
        QVERIFY(!registry.add(probe(QStringLiteral("a"), log)));
        QVERIFY(!registry.add(probe(QString(), log)));
        auto missingFactory = probe(QStringLiteral("c"), log);
        missingFactory.create = {};
        QVERIFY(!registry.add(missingFactory));
        QCOMPARE(registry.descriptors().size(), 2);
        QCOMPARE(registry.indexOf(QStringLiteral("b")), 1);
        QCOMPARE(registry.indexOf(QStringLiteral("c")), -1);
    }

    void shortcutsCoverOnlyTheFirstNineSections()
    {
        QCOMPARE(ui::SectionRegistry::shortcut(0), QStringLiteral("Alt+1"));
        QCOMPARE(ui::SectionRegistry::shortcut(8), QStringLiteral("Alt+9"));
        QVERIFY(ui::SectionRegistry::shortcut(9).isEmpty());
        QVERIFY(ui::SectionRegistry::shortcut(-1).isEmpty());
    }

    void builtInSectionsKeepTheirRailOrder()
    {
        ui::SectionRegistry registry;
        app::registerSections(registry);
        QStringList ids;
        for (const auto &descriptor : registry.descriptors())
            ids.append(descriptor.id);
        QCOMPARE(ids, (QStringList{QStringLiteral("chats"), QStringLiteral("projects"),
                                   QStringLiteral("notifications"), QStringLiteral("worktime")}));
    }

    void reportsTheShownSectionAsAVisibleAreaById()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        ProbeLog log;
        ui::SectionRegistry registry;
        QVERIFY(registry.add(probe(QStringLiteral("probe"), log)));
        app::registerSections(registry);

        MainWindow window(backend.get(), registry);
        // The rail opens on the first registered section, whatever it is.
        QCOMPARE(backend->visibleAreaChanges, (QList<QSet<QString>>{{QStringLiteral("probe")}}));
        window.show();
        QApplication::setActiveWindow(&window);
        QVERIFY(QTest::qWaitForWindowActive(&window));

        QTest::keyClick(&window, Qt::Key_3, Qt::AltModifier);
        QCOMPARE(backend->visibleAreaChanges.last(), QSet<QString>{area::projects});
        QTest::keyClick(&window, Qt::Key_2, Qt::AltModifier);
        QCOMPARE(backend->visibleAreaChanges.last(), QSet<QString>{area::chats});
    }

    void sectionsStopFollowingTheBackendWithTheirPanels()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        auto window = std::make_unique<MainWindow>(backend.get(), bx::test::workspaceSections());
        window->show();
        auto *stack = window->findChild<QStackedWidget *>();
        QVERIFY(stack && stack->count() == 4);
        bool emitted = false;
        // The rail is already gone when the stack goes down; no section may still update it.
        connect(stack, &QObject::destroyed, backend.get(), [&backend, &emitted] {
            emit backend->workdayLoaded(backend->workdayStatus);
            emit backend->workdayChanged(backend->workdayStatus);
            emit qApp->applicationStateChanged(Qt::ApplicationActive);
            emitted = true;
        });
        window.reset();
        QVERIFY(emitted);
        emit backend->workdayLoaded(backend->workdayStatus);
        emit qApp->applicationStateChanged(Qt::ApplicationInactive);
    }

    void addsARegisteredSectionWithoutShellChanges()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        ProbeLog log;
        ProbeSection *section = nullptr;
        ui::SectionRegistry registry;
        app::registerSections(registry);
        QVERIFY(registry.add(probe(QStringLiteral("probe"), log, &section)));

        MainWindow window(backend.get(), registry);
        window.show();
        QApplication::setActiveWindow(&window);
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *sections = findAccessible<QListWidget>(&window, QStringLiteral("Разделы"));
        QVERIFY(sections && section);
        QCOMPARE(sections->count(), 5);
        QCOMPARE(sections->item(4)->text(), QStringLiteral("Проба"));
        QCOMPARE(sections->item(4)->toolTip(), QStringLiteral("Проба (Alt+5)"));
        QCOMPARE(sections->item(4)->data(ui::SectionGlyph).toInt(), int(ui::Glyph::Task));
        QCOMPARE(log.activations, 0);

        QTest::keyClick(&window, Qt::Key_5, Qt::AltModifier);
        QCOMPARE(sections->currentRow(), 4);
        QCOMPARE(log.activations, 1);
        QCOMPARE(log.shown, 1);
        QCOMPARE(log.refreshes, (QList<ui::SectionRefresh>{ui::SectionRefresh::Shown}));
        auto *stack = window.findChild<QStackedWidget *>();
        QVERIFY(stack);
        QCOMPARE(stack->currentWidget()->objectName(), QStringLiteral("probeSection"));

        QTest::keyClick(&window, Qt::Key_F5);
        QCOMPARE(log.refreshes.last(), ui::SectionRefresh::Full);

        emit backend->failed(QStringLiteral("probe:1"), QStringLiteral("сбой"));
        QCOMPARE(log.failures, QStringList{QStringLiteral("probe:1")});

        ui::SectionRailState rail;
        rail.unreadCount = 3;
        rail.detail = QStringLiteral("Новых · 3");
        section->setRail(rail);
        QCOMPARE(sections->item(4)->data(ui::SectionUnreadCount).toLongLong(), 3);
        QCOMPARE(sections->item(4)->data(Qt::AccessibleDescriptionRole).toString(), rail.detail);
        QCOMPARE(sections->item(4)->toolTip(), QStringLiteral("Проба (Alt+5) · Новых · 3"));

        backend->accountScope = QStringLiteral("account-1");
        emit backend->accountScopeChanged();
        backend->accountScope = QStringLiteral("account-2");
        emit backend->accountScopeChanged();
        QCOMPARE(log.resets, (QList<bool>{false, true}));

        QTest::keyClick(&window, Qt::Key_1, Qt::AltModifier);
        QCOMPARE(sections->currentRow(), 0);
        QVERIFY(log.deactivations >= 1);
    }
};

QTEST_MAIN(UiSectionsTest)
#include "tst_ui_sections.moc"
