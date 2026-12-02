#include "ui/task_card_dialog.h"
#include "ui/task_description_view.h"

#include "pilot_fixture.h"

#include <QAbstractTextDocumentLayout>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QGuiApplication>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QTextBrowser>

using namespace bx;
using namespace bx::test;

namespace {

Task taskWithDescription()
{
    Task task;
    task.id = QStringLiteral("501");
    task.name = QStringLiteral("Починить кран");
    task.projectId = QStringLiteral("101");
    task.description = QStringLiteral("Первый абзац описания\n\nВторой абзац описания");
    return task;
}

ui::TaskDescriptionView *descriptionView(const ui::TaskCardDialog &card)
{
    return card.findChild<ui::TaskDescriptionView *>(QStringLiteral("taskDescriptionView"));
}

// The standard context menu of a text widget is translated by Qt; the test accepts both words.
bool menuHasAction(const QMenu *menu, const QString &russian, const QString &english)
{
    if (!menu)
        return false;
    for (const auto *action : menu->actions()) {
        auto text = action->text().section(QLatin1Char('\t'), 0, 0);
        text.remove(QLatin1Char('&'));
        if (text.compare(russian, Qt::CaseInsensitive) == 0 || text.compare(english, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

QMenu *visibleMenu()
{
    if (auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget()))
        return popup;
    for (auto *top : QApplication::topLevelWidgets()) {
        auto *menu = qobject_cast<QMenu *>(top);
        if (menu && menu->isVisible())
            return menu;
    }
    return nullptr;
}

QMenu *contextMenuOf(QWidget *target)
{
    QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(3, 3), target->mapToGlobal(QPoint(3, 3)));
    QApplication::sendEvent(target, &event);
    // The menu of the text control is popped up from the event loop: it shows up in the next turn.
    for (int i = 0; i < 100 && !visibleMenu(); ++i)
        QTest::qWait(10);
    return visibleMenu();
}

// The action of the menu that copies the selected text.
QAction *copyActionOf(const QMenu *menu)
{
    if (!menu)
        return nullptr;
    for (auto *action : menu->actions()) {
        auto text = action->text().section(QLatin1Char('\t'), 0, 0);
        text.remove(QLatin1Char('&'));
        if (text.compare(QStringLiteral("Копировать"), Qt::CaseInsensitive) == 0
            || text.compare(QStringLiteral("Copy"), Qt::CaseInsensitive) == 0)
            return action;
    }
    return nullptr;
}

// Qt 6.5 (the commit "QLabel: always show the context menu created by the control") gives a
// selectable label the standard menu of a text field. The older Qt gives it none.
bool labelMenuExpected()
{
    const auto parts = QString::fromLatin1(qVersion()).split(QLatin1Char('.'));
    const int major = parts.value(0).toInt();
    const int minor = parts.value(1).toInt();
    return major > 6 || (major == 6 && minor >= 5);
}

} // namespace

// The number, the name and the description of a task card are ordinary selectable text: the owner
// selects them with the mouse, copies them with Ctrl+C and gets the standard context menu of a
// text widget where the widget of Qt gives one.
class UiTaskCardCopyTest : public PilotFixture {
    Q_OBJECT

private slots:
    void taskNumberIsSelectableAndCopies();
    void taskNumberHasTheStandardCopyMenu();
    void taskNumberCopiesWithItsButton();
    void taskTitleIsSelectable();
    void taskTitleHasTheStandardCopyMenu();
    void descriptionIsSelectableAndCopies();
    void descriptionSelectsWordsAndParagraphs();
    void descriptionKeepsItsFormatting();
    void descriptionLinkOpens();
    void descriptionShowsThePlaceholderWithoutText();
    void descriptionHasNoOwnScrollBar();
    void descriptionMeasuresWithoutTouchingTheDocument();
};

void UiTaskCardCopyTest::taskNumberIsSelectableAndCopies()
{
    QWidget parent;
    ui::TaskCardDialog card(taskWithDescription(), QStringLiteral("101"), &parent);
    card.show();
    QApplication::setActiveWindow(&card);

    auto *number = findAccessible<QLabel>(&card, QStringLiteral("Номер задачи"));
    QVERIFY(number);
    QCOMPARE(number->text(), QStringLiteral("№501"));
    QVERIFY(number->textInteractionFlags().testFlag(Qt::TextSelectableByMouse));
    QVERIFY(number->textInteractionFlags().testFlag(Qt::TextSelectableByKeyboard));

    number->setFocus();
    QTest::keyClick(number, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(number, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("№501"));
}

void UiTaskCardCopyTest::taskNumberHasTheStandardCopyMenu()
{
    QWidget parent;
    ui::TaskCardDialog card(taskWithDescription(), QStringLiteral("101"), &parent);
    card.show();
    QApplication::setActiveWindow(&card);

    auto *number = findAccessible<QLabel>(&card, QStringLiteral("Номер задачи"));
    QVERIFY(number);
    number->setFocus();
    QTest::keyClick(number, Qt::Key_A, Qt::ControlModifier);
    QVERIFY(number->hasSelectedText());

    auto *menu = contextMenuOf(number);
    if (!labelMenuExpected()) {
        // The older Qt gives a plain label no menu: the copy goes through Ctrl+C.
        QVERIFY(!menu);
        return;
    }
    QVERIFY(menu);
    QVERIFY(menuHasAction(menu, QStringLiteral("Копировать"), QStringLiteral("Copy")));
    QVERIFY(menuHasAction(menu, QStringLiteral("Выделить всё"), QStringLiteral("Select All")));

    // The action of the menu copies the selected text.
    auto *copy = copyActionOf(menu);
    QVERIFY(copy);
    QGuiApplication::clipboard()->clear();
    copy->trigger();
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("№501"));
    menu->close();
}

void UiTaskCardCopyTest::taskNumberCopiesWithItsButton()
{
    QWidget parent;
    ui::TaskCardDialog card(taskWithDescription(), QStringLiteral("101"), &parent);
    QString copied;
    card.setOnCopy([&copied](const QString &text) { copied = text; });
    card.show();

    auto *button = findAccessible<QPushButton>(&card, QStringLiteral("Скопировать номер"));
    QVERIFY(button);
    QTest::mouseClick(button, Qt::LeftButton);
    QCOMPARE(copied, QStringLiteral("501"));
}

void UiTaskCardCopyTest::taskTitleIsSelectable()
{
    QWidget parent;
    ui::TaskCardDialog card(taskWithDescription(), QStringLiteral("101"), &parent);
    card.show();
    QApplication::setActiveWindow(&card);

    auto *title = findAccessible<QLabel>(&card, QStringLiteral("Название открытой задачи"));
    QVERIFY(title);
    QCOMPARE(title->text(), QStringLiteral("Починить кран"));
    QVERIFY(title->textInteractionFlags().testFlag(Qt::TextSelectableByMouse));
    QVERIFY(title->textInteractionFlags().testFlag(Qt::TextSelectableByKeyboard));

    title->setFocus();
    QTest::keyClick(title, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(title, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("Починить кран"));
}

void UiTaskCardCopyTest::taskTitleHasTheStandardCopyMenu()
{
    QWidget parent;
    ui::TaskCardDialog card(taskWithDescription(), QStringLiteral("101"), &parent);
    card.show();
    QApplication::setActiveWindow(&card);

    auto *title = findAccessible<QLabel>(&card, QStringLiteral("Название открытой задачи"));
    QVERIFY(title);
    title->setFocus();
    QTest::keyClick(title, Qt::Key_A, Qt::ControlModifier);
    QVERIFY(title->hasSelectedText());

    auto *menu = contextMenuOf(title);
    if (!labelMenuExpected()) {
        // The older Qt gives a plain label no menu: the copy goes through Ctrl+C.
        QVERIFY(!menu);
        return;
    }
    QVERIFY(menu);
    QVERIFY(menuHasAction(menu, QStringLiteral("Копировать"), QStringLiteral("Copy")));
    QVERIFY(menuHasAction(menu, QStringLiteral("Выделить всё"), QStringLiteral("Select All")));

    // The action of the menu copies the selected text.
    auto *copy = copyActionOf(menu);
    QVERIFY(copy);
    QGuiApplication::clipboard()->clear();
    copy->trigger();
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("Починить кран"));
    menu->close();
}

void UiTaskCardCopyTest::descriptionIsSelectableAndCopies()
{
    QWidget parent;
    ui::TaskCardDialog card(taskWithDescription(), QStringLiteral("101"), &parent);
    card.show();
    QApplication::setActiveWindow(&card);

    auto *view = descriptionView(card);
    QVERIFY(view);
    QCOMPARE(view->descriptionText(), QStringLiteral("Первый абзац описания\n\nВторой абзац описания"));

    view->setFocus();
    QTest::keyClick(view, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(view, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("Первый абзац описания\n\nВторой абзац описания"));

    auto *menu = contextMenuOf(view->viewport());
    QVERIFY(menu);
    QVERIFY(menuHasAction(menu, QStringLiteral("Копировать"), QStringLiteral("Copy")));
    QVERIFY(menuHasAction(menu, QStringLiteral("Выделить всё"), QStringLiteral("Select All")));
    menu->close();
}

void UiTaskCardCopyTest::descriptionSelectsWordsAndParagraphs()
{
    QWidget parent;
    ui::TaskCardDialog card(taskWithDescription(), QStringLiteral("101"), &parent);
    card.show();
    QApplication::setActiveWindow(&card);

    auto *view = descriptionView(card);
    QVERIFY(view);
    const auto point = QPoint(6, 6);

    // A double click selects the word.
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, point);
    QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, point);
    QTest::keyClick(view, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("Первый"));

    // A triple click selects the paragraph.
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, point);
    QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, point);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, point);
    QTest::keyClick(view, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("Первый абзац описания\n"));
}

void UiTaskCardCopyTest::descriptionKeepsItsFormatting()
{
    QWidget parent;
    Task task = taskWithDescription();
    task.description = QStringLiteral("[B]Жирный[/B] и [I]курсив[/I] текст");
    ui::TaskCardDialog card(task, QStringLiteral("101"), &parent);
    card.show();

    auto *view = descriptionView(card);
    QVERIFY(view);
    QCOMPARE(view->descriptionText(), QStringLiteral("Жирный и курсив текст"));
    bool bold = false;
    bool italic = false;
    for (auto block = view->document()->begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto format = it.fragment().charFormat();
            if (it.fragment().text() == QStringLiteral("Жирный"))
                bold = format.fontWeight() >= QFont::DemiBold;
            if (it.fragment().text() == QStringLiteral("курсив"))
                italic = format.fontItalic();
        }
    }
    QVERIFY(bold);
    QVERIFY(italic);
}

void UiTaskCardCopyTest::descriptionLinkOpens()
{
    QWidget parent;
    Task task = taskWithDescription();
    task.description = QStringLiteral("Ссылка на [URL=https://example.test/page/]страницу[/URL]");
    ui::TaskCardDialog card(task, QStringLiteral("101"), &parent);
    card.show();

    auto *view = descriptionView(card);
    QVERIFY(view);
    QStringList opened;
    card.setOnDescriptionLink([&opened](const QString &target) { opened.append(target); });
    const QString href = QStringLiteral("https://example.test/page/");
    QPoint link;
    for (int x = 0; x < view->viewport()->width() && link.isNull(); x += 3) {
        for (int y = 0; y < view->viewport()->height(); y += 3) {
            if (view->anchorAt(QPoint(x, y)) == href) {
                link = QPoint(x, y);
                break;
            }
        }
    }
    QVERIFY(!link.isNull());
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, link);
    QCOMPARE(opened, QStringList{href});
}

void UiTaskCardCopyTest::descriptionShowsThePlaceholderWithoutText()
{
    QWidget parent;
    Task task = taskWithDescription();
    task.description.clear();
    ui::TaskCardDialog card(task, QStringLiteral("101"), &parent);
    card.show();

    auto *view = descriptionView(card);
    QVERIFY(view);
    QCOMPARE(view->descriptionText(), QStringLiteral("Описание пока не добавлено"));
}

void UiTaskCardCopyTest::descriptionHasNoOwnScrollBar()
{
    QWidget parent;
    ui::TaskCardDialog card(taskWithDescription(), QStringLiteral("101"), &parent);
    card.show();

    auto *view = descriptionView(card);
    QVERIFY(view);
    // The text of the description is as long as it is: the pane of the card scrolls, the text
    // itself never does.
    QCOMPARE(view->verticalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
}

void UiTaskCardCopyTest::descriptionMeasuresWithoutTouchingTheDocument()
{
    QWidget parent;
    ui::TaskCardDialog card(taskWithDescription(), QStringLiteral("101"), &parent);
    card.show();
    QApplication::setActiveWindow(&card);

    auto *view = descriptionView(card);
    QVERIFY(view);
    QTRY_VERIFY(view->document()->textWidth() > 0);

    // The height for a width is measured on the copy of the text: the live document keeps the
    // width of the viewport and is not re-flowed by the measurement.
    QSignalSpy sizeSpy(view->document()->documentLayout(),
                       &QAbstractTextDocumentLayout::documentSizeChanged);
    const auto width = view->document()->textWidth();
    const auto height = view->heightForWidth(qMax(1, qCeil(width) / 2));
    QVERIFY(height > 0);
    QCOMPARE(view->document()->textWidth(), width);
    QCOMPARE(sizeSpy.count(), 0);
}

QTEST_MAIN(UiTaskCardCopyTest)
#include "tst_ui_task_card_copy.moc"
