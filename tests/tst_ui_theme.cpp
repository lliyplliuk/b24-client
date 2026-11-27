#include "ui/theme.h"
#include "ui/widget_role.h"
#include "ui/workspace_theme.h"

#include <QApplication>
#include <QLabel>
#include <QRegularExpression>
#include <QTest>

using namespace bx;

class UiThemeTest : public QObject {
    Q_OBJECT

private slots:
    void expandReplacesEveryToken()
    {
        const auto sheet = workspace::styleSheet();
        QVERIFY(!sheet.contains(QRegularExpression(QStringLiteral("@[A-Za-z]+@"))));
        QVERIFY(sheet.contains(QStringLiteral("background: #f4f4ef")));
        QCOMPARE(theme::expand(QStringLiteral("a @accent@ @rPanel@px")), QStringLiteral("a #215c70 10px"));
    }

    void roleSelectorsStyleWidgets()
    {
        qApp->setStyleSheet(workspace::styleSheet());
        QLabel empty;
        theme::setRole(&empty, theme::Role::EmptyState);
        QLabel badge;
        theme::setRole(&badge, theme::Role::Badge);
        theme::setTone(&badge, theme::Tone::Alert);
        empty.ensurePolished();
        badge.ensurePolished();
        QCOMPARE(empty.palette().color(QPalette::WindowText), theme::palette().muted);
        QCOMPARE(badge.palette().color(QPalette::WindowText), theme::palette().onDanger);
        QCOMPARE(QString::fromLatin1(theme::roleName(theme::Role::KanbanColumn)), QStringLiteral("kanbanColumn"));
        qApp->setStyleSheet(QString());
    }
};

QTEST_MAIN(UiThemeTest)
#include "tst_ui_theme.moc"
