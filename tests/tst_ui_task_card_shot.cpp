#include "ui/task_card_dialog.h"
#include "ui/task_description_view.h"
#include "ui/task_dialog_controls.h"
#include "ui/theme.h"
#include "ui/typography.h"
#include "ui/workspace_style.h"
#include "ui/workspace_theme.h"

#include "pilot_fixture.h"

#include <QDir>

using namespace bx;
using namespace bx::test;

// Visual-regression helper: with BX_SHOT_DIR set, saves a PNG of the task card (offscreen, fixed
// size) with the number selected. Run it before and after a change of the card and compare.
class UiTaskCardShotTest : public PilotFixture {
    Q_OBJECT

private slots:
    void grabsTheCard()
    {
        const auto dir = qEnvironmentVariable("BX_SHOT_DIR");
        if (dir.isEmpty())
            QSKIP("BX_SHOT_DIR is not set");
        QDir().mkpath(dir);
        theme::installPalette(*qApp);
        ui::installApplicationTypography(*qApp);
        qApp->setStyleSheet(workspace::styleSheet() + ui::editorStyles());

        Task task;
        task.id = QStringLiteral("501");
        task.name = QStringLiteral("Починить кран");
        task.projectId = QStringLiteral("101");
        task.description = QStringLiteral("Течёт кран на кухне.\n\n"
            "[B]Проверить[/B] санитарный узел и заменить прокладку.\n\n"
            "[URL=https://example.bitrix24.ru/]Инструкция[/URL]");
        QWidget parent;
        ui::TaskCardDialog card(task, QStringLiteral("101"), &parent);
        card.resize(900, 630);
        card.show();
        QApplication::setActiveWindow(&card);
        QCoreApplication::processEvents();

        auto *number = findAccessible<QLabel>(&card, QStringLiteral("Номер задачи"));
        QVERIFY(number);
        const auto line = QPoint(1, number->rect().height() / 2);
        QTest::mousePress(number, Qt::LeftButton, {}, line);
        QTest::mouseMove(number, QPoint(number->rect().width() - 1, line.y()));
        QTest::mouseRelease(number, Qt::LeftButton, {}, QPoint(number->rect().width() - 1, line.y()));
        QCoreApplication::processEvents();

        QVERIFY(card.grab().save(QStringLiteral("%1/task-card-copy.png").arg(dir)));
    }
};

QTEST_MAIN(UiTaskCardShotTest)
#include "tst_ui_task_card_shot.moc"
