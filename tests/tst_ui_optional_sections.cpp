#include "app/sections.h"
#include "core/demo_backend.h"
#include "core/visible_areas.h"
#include "ui/main_window.h"
#include "ui/notifications_panel.h"
#include "ui/section_registry.h"

#include <QListWidget>
#include <QTest>

using namespace bx;

// The workspace must work with any of its four built-in sections absent from the registry.
class OptionalSectionsTest final : public QObject {
    Q_OBJECT
private:
    static QStringList allIds()
    {
        return {QString(area::chats), QString(area::projects), QString(area::notifications), QString(area::worktime)};
    }

    static ui::SectionRegistry registryOf(const QStringList &keep)
    {
        ui::SectionRegistry all;
        app::registerSections(all);
        ui::SectionRegistry subset;
        for (const auto &descriptor : all.descriptors()) {
            if (keep.contains(descriptor.id))
                subset.add(descriptor);
        }
        return subset;
    }

    static void exercise(const QStringList &keep)
    {
        DemoBackend backend;
        const auto registry = registryOf(keep);
        QCOMPARE(registry.descriptors().size(), keep.size());
        {
            MainWindow window(&backend, registry);
            window.show();
            auto *rail = window.findChild<QListWidget *>(QStringLiteral("sections"));
            QVERIFY(rail);
            QCOMPARE(rail->count(), keep.size());
            for (int i = 0; i < rail->count(); ++i)
                rail->setCurrentRow(i);
            for (int i = rail->count() - 1; i >= 0; --i)
                rail->setCurrentRow(i);

            // A notification arrives, then a click on each kind of target and on a task link.
            Notification notice;
            notice.id = QStringLiteral("n1");
            notice.title = QStringLiteral("Уведомление");
            notice.text = QStringLiteral("Текст");
            notice.createdAt = QDateTime::currentDateTime();
            for (const auto kind : {NotificationTargetKind::Chat, NotificationTargetKind::Task,
                                    NotificationTargetKind::Person, NotificationTargetKind::Project}) {
                NotificationTarget target;
                target.kind = kind;
                target.id = QStringLiteral("1");
                target.projectId = QStringLiteral("2");
                notice.targets.append(target);
            }
            emit backend.notificationsLoaded({notice});
            QCoreApplication::processEvents();
            if (auto *panel = window.findChild<NotificationsPanel *>()) {
                for (const auto &target : notice.targets)
                    emit panel->targetRequested(target);
            }
            window.openTaskCard(QStringLiteral("5"));
            window.openMessageLink(QStringLiteral("https://portal.example/company/personal/user/1/tasks/task/view/5/"));
            window.taskLinkFor(QStringLiteral("5"));
            emit backend.failed(QStringLiteral("unknown"), QStringLiteral("Ошибка"));
            emit backend.connectionChanged(false);
            emit backend.connectionChanged(true);
            emit backend.accountScopeChanged();
            window.setSessionRecoveryAvailable(true);
            window.setSessionRecoveryAvailable(false);
            QCoreApplication::processEvents();
            QVERIFY(window.confirmWorkspaceClose());
            window.close();
        }
        QCoreApplication::processEvents();
    }

private slots:
    void windowWorksWithoutEachSection_data()
    {
        QTest::addColumn<QStringList>("keep");
        for (const auto &missing : allIds()) {
            auto keep = allIds();
            keep.removeAll(missing);
            QTest::newRow(qPrintable(QStringLiteral("without %1").arg(missing))) << keep;
        }
        for (const auto &only : allIds())
            QTest::newRow(qPrintable(QStringLiteral("only %1").arg(only))) << QStringList{only};
    }

    void windowWorksWithoutEachSection()
    {
        QFETCH(QStringList, keep);
        exercise(keep);
    }
};

QTEST_MAIN(OptionalSectionsTest)
#include "tst_ui_optional_sections.moc"
