#include "pilot_fixture.h"

#include "core/function_link_resolver.h"
#include "ui/section.h"
#include "ui/section_rail_painter.h"
#include "core/notification_targets.h"
#include "ui/navigator.h"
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
    QList<NavTarget> opened;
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
    bool open(const NavTarget &target) override
    {
        if (target.entityType != QLatin1String("item"))
            return false;
        m_log.opened.append(target);
        return true;
    }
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
    descriptor.registerLinks = [id](LinkResolvers &resolvers) {
        resolvers.add(std::make_unique<FunctionLinkResolver>(
            [id](const QUrl &, const QUrl &url) -> std::optional<NavTarget> {
                static const QRegularExpression pattern(QStringLiteral("^/%1/([0-9]+)/?$").arg(QStringLiteral("probe")));
                const auto match = pattern.match(url.path());
                if (!match.hasMatch())
                    return std::nullopt;
                return NavTarget{id, QStringLiteral("item"), match.captured(1), {{QStringLiteral("tab"), 2}}};
            }));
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
                                   QStringLiteral("notifications"), QStringLiteral("worktime"),
                                   QStringLiteral("calendar"), QStringLiteral("employees")}));
    }

    void registryKeepsOnlySectionsTheBackendOffers()
    {
        ProbeLog log;
        ui::SectionRegistry registry;
        auto offered = probe(QStringLiteral("offered"), log);
        offered.available = [](Backend &) { return true; };
        auto missing = probe(QStringLiteral("missing"), log);
        missing.available = [](Backend &) { return false; };
        QVERIFY(registry.add(probe(QStringLiteral("always"), log)));
        QVERIFY(registry.add(missing));
        QVERIFY(registry.add(offered));
        FixtureBackend backend;
        const auto shown = registry.availableFor(backend);
        QCOMPARE(shown.descriptors().size(), 2);
        QCOMPARE(shown.indexOf(QStringLiteral("always")), 0);
        QCOMPARE(shown.indexOf(QStringLiteral("offered")), 1);
        QCOMPARE(shown.indexOf(QStringLiteral("missing")), -1);
    }

    void backendWithoutWorktimeShowsNoWorktimeSection()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture(false));
        QVERIFY(!backend->domains().get<WorktimeApi>());
        MainWindow window(backend.get(), workspaceSections());
        window.show();
        QApplication::setActiveWindow(&window);
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *rail = window.findChild<QListWidget *>(QStringLiteral("sections"));
        auto *stack = window.findChild<QStackedWidget *>();
        QVERIFY(rail && stack);
        QCOMPARE(rail->count(), 3);
        QCOMPARE(stack->count(), 3);
        QVERIFY(!window.findChild<QWidget *>(QStringLiteral("worktimePanel")));
        QCOMPARE(rail->item(2)->toolTip(), rail->item(2)->text() + QStringLiteral(" (Alt+3)"));
        QTest::keyClick(&window, Qt::Key_3, Qt::AltModifier);
        QCOMPARE(rail->currentRow(), 2);
        QCOMPARE(backend->visibleAreaChanges.last(), QSet<QString>{area::notifications});
        QTest::keyClick(&window, Qt::Key_4, Qt::AltModifier);
        QCOMPARE(rail->currentRow(), 2);
        QTest::keyClick(&window, Qt::Key_1, Qt::AltModifier);
        QCOMPARE(backend->visibleAreaChanges.last(), QSet<QString>{area::chats});
        QCOMPARE(backend->worktime->workdayRequests, 0);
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
            emit backend->worktime->workdayLoaded(backend->worktime->workdayStatus);
            emit backend->worktime->workdayChanged(backend->worktime->workdayStatus);
            emit qApp->applicationStateChanged(Qt::ApplicationActive);
            emitted = true;
        });
        window.reset();
        QVERIFY(emitted);
        emit backend->worktime->workdayLoaded(backend->worktime->workdayStatus);
        emit qApp->applicationStateChanged(Qt::ApplicationInactive);
    }

    void aRegisteredSectionOpensByPortalLinkWithoutShellChanges()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        ProbeLog log;
        ui::SectionRegistry registry;
        app::registerSections(registry);
        QVERIFY(registry.add(probe(QStringLiteral("probe"), log)));
        MainWindow window(backend.get(), registry);
        window.show();
        auto *sections = findAccessible<QListWidget>(&window, QStringLiteral("Разделы"));
        QVERIFY(sections);
        QCOMPARE(sections->currentRow(), 0);

        window.openMessageLink(QStringLiteral("https://example.bitrix24.ru/probe/42/"));
        QCOMPARE(log.opened.size(), 1);
        QCOMPARE(log.opened.first().entityId, QStringLiteral("42"));
        QCOMPARE(log.opened.first().params.value(QStringLiteral("tab")).toInt(), 2);
        QCOMPARE(sections->currentRow(), 4);
    }

    void linkResolversTakeTheFirstMatchAndNavigatorReportsUnknownTargets()
    {
        LinkResolvers resolvers;
        QVERIFY(!resolvers.resolve(QUrl(QStringLiteral("https://p.example")), QUrl(QStringLiteral("/x"))));
        resolvers.add(std::make_unique<FunctionLinkResolver>([](const QUrl &, const QUrl &) {
            return std::optional<NavTarget>(NavTarget{QStringLiteral("a"), {}, QStringLiteral("1"), {}});
        }));
        resolvers.add(std::make_unique<FunctionLinkResolver>([](const QUrl &, const QUrl &) {
            return std::optional<NavTarget>(NavTarget{QStringLiteral("b"), {}, QStringLiteral("2"), {}});
        }));
        const auto target = resolvers.resolve(QUrl(QStringLiteral("https://p.example")), QUrl(QStringLiteral("/x")));
        QVERIFY(target);
        QCOMPARE(target->sectionId, QStringLiteral("a"));

        ui::Navigator navigator([](const QString &) -> ui::Section * { return nullptr; }, {});
        QVERIFY(!navigator.open(*target));
        QString handled;
        navigator.addHandler(QStringLiteral("a"), QString(), [&handled](const NavTarget &t, const ui::Navigator::Context &) {
            handled = t.entityId;
            return true;
        });
        QVERIFY(navigator.open(*target));
        QCOMPARE(handled, QStringLiteral("1"));
    }

    void builtInResolversRecogniseTasksPeopleProjectsAndChats()
    {
        LinkResolvers resolvers;
        registerPortalLinkResolvers(resolvers);
        const QUrl portal(QStringLiteral("https://example.bitrix24.ru"));
        const auto resolve = [&](const char *path) {
            return resolvers.resolve(portal, QUrl(QStringLiteral("https://example.bitrix24.ru") + QLatin1String(path)));
        };
        const auto task = resolve("/company/personal/user/1/tasks/task/view/501/");
        QVERIFY(task);
        QCOMPARE(task->entityType, QStringLiteral("task"));
        QCOMPARE(task->entityId, QStringLiteral("501"));
        QCOMPARE(resolve("/company/personal/user/19/")->entityType, QStringLiteral("person"));
        QCOMPARE(resolve("/workgroups/group/7/")->entityType, QStringLiteral("project"));
        QCOMPARE(resolve("/online/?IM_DIALOG=chat5&IM_MESSAGE=9")->params.value(QStringLiteral("messageId")).toString(),
                 QStringLiteral("9"));
        QVERIFY(!resolve("/crm/deal/1/"));
        QVERIFY(!resolvers.resolve(portal, QUrl(QStringLiteral("https://evil.example/online/?IM_DIALOG=1"))));
    }

    void navTargetsRoundTripAndUnknownEntityTypesAreRejected()
    {
        NotificationTarget chat{NotificationTargetKind::Chat, QStringLiteral("chat5"), QStringLiteral("9"), {},
                                QStringLiteral("Сообщение"), true};
        const auto back = notificationTargetOf(navTargetOf(chat));
        QVERIFY(back);
        QCOMPARE(back->kind, NotificationTargetKind::Chat);
        QCOMPARE(back->messageId, QStringLiteral("9"));
        QVERIFY(back->taskChat);
        QVERIFY(!notificationTargetOf(NavTarget{QStringLiteral("x"), QStringLiteral("deal"), QStringLiteral("1"), {}}));
        QVERIFY(!notificationTargetOf(NavTarget{}));
    }

    void resolversKeepExtranetPathsAndTaskChats()
    {
        LinkResolvers resolvers;
        registerPortalLinkResolvers(resolvers);
        const QUrl portal(QStringLiteral("https://example.bitrix24.ru"));
        const auto task = resolvers.resolve(
            portal, QUrl(QStringLiteral("https://example.bitrix24.ru/extranet/workgroups/group/3/tasks/task/view/77/")));
        QVERIFY(task);
        QCOMPARE(task->entityType, QStringLiteral("task"));
        QCOMPARE(task->entityId, QStringLiteral("77"));
        QCOMPARE(task->params.value(QStringLiteral("projectId")).toString(), QStringLiteral("3"));
        const auto person = resolvers.resolve(
            portal, QUrl(QStringLiteral("https://example.bitrix24.ru/extranet/company/personal/user/19/")));
        QVERIFY(person);
        QCOMPARE(person->entityType, QStringLiteral("person"));
        const auto chat = resolvers.resolve(
            portal, QUrl(QStringLiteral("https://example.bitrix24.ru/online/?IM_TASK=chat154&IM_MESSAGE=5")));
        QVERIFY(chat);
        QVERIFY(chat->params.value(QStringLiteral("taskChat")).toBool());
        QCOMPARE(chat->entityId, QStringLiteral("chat154"));
    }

    void messageLinksOpenThroughTheShellAndOnlyRealSectionsComeForward()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        auto *sections = findAccessible<QListWidget>(&window, QStringLiteral("Разделы"));
        QVERIFY(sections);
        sections->setCurrentRow(2);
        window.openMessageLink(QStringLiteral("/online/?IM_DIALOG=chat5"));
        QCOMPARE(sections->currentRow(), 0);
        sections->setCurrentRow(2);
        window.openMessageLink(QStringLiteral("/company/personal/user/19/tasks/task/view/501/"));
        QCOMPARE(sections->currentRow(), 2);   // the task card is a dialog; no section comes forward
        QVERIFY(window.findChild<QDialog *>(QStringLiteral("taskCardDialog")));
        sections->setCurrentRow(2);
        window.openMessageLink(QStringLiteral("/company/personal/user/19/"));
        QVERIFY(window.findChild<QDialog *>(QStringLiteral("personProfileDialog")));
    }

    void aTaskLinkCancelsAPendingProjectLink()
    {
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        Project later;
        later.id = QStringLiteral("5");
        later.name = QStringLiteral("Дальняя страница");
        backend->moreProjects = {later};
        backend->holdProjectMore = true;
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.show();
        window.openMessageLink(QStringLiteral("/workgroups/group/5/"));
        QCOMPARE(backend->projectMoreRequests, 1);
        window.openMessageLink(QStringLiteral("/company/personal/user/19/tasks/task/view/501/"));
        emit backend->projectsMoreAvailable(false);
        emit backend->projectsLoaded(backend->projects + backend->moreProjects);
        auto *projects = findAccessible<QListWidget>(&window, QStringLiteral("Проекты"));
        QVERIFY(projects);
        QVERIFY(!projects->currentItem() || projects->currentItem()->data(workspace::Id).toString() != QStringLiteral("5"));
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
