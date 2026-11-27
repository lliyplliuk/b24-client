#include "pilot_fixture.h"

using namespace bx;
using namespace bx::test;

// Visual-regression helper: with BX_SHOT_DIR set, saves a PNG of every main section (offscreen, fixed
// size). Run it before and after a theme change and compare the directories; skipped otherwise.
class UiThemeScreensTest : public PilotFixture {
    Q_OBJECT

private slots:
    void grabsEverySection()
    {
        const auto dir = qEnvironmentVariable("BX_SHOT_DIR");
        if (dir.isEmpty())
            QSKIP("BX_SHOT_DIR is not set");
        QDir().mkpath(dir);
        std::unique_ptr<FixtureBackend> backend(makeFixture());
        MainWindow window(backend.get(), bx::test::workspaceSections());
        window.resize(1280, 800);
        window.show();
        QApplication::setActiveWindow(&window);
        auto *sections = findAccessible<QListWidget>(&window, QStringLiteral("Разделы"));
        QVERIFY(sections);
        for (int row = 0; row < sections->count(); ++row) {
            sections->setCurrentRow(row);
            QTest::qWait(300);
            QVERIFY(window.grab().save(QStringLiteral("%1/section%2.png").arg(dir).arg(row)));
        }
    }
};

QTEST_MAIN(UiThemeScreensTest)
#include "tst_ui_theme_screens.moc"
