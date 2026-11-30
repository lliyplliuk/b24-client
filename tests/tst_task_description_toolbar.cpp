#include "ui/task_description_editor.h"

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QPushButton>
#include <QTest>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>

using namespace Qt::StringLiterals;

// The toolbar of the task description: each format button changes the text the way the BBCode then
// carries it, list buttons make and remove lists, and «Ссылка» asks for an address in a small dialog
// (only a usable address can be accepted) and links the selection or inserts the address.

namespace {

QToolButton *button(bx::ui::TaskDescriptionEditor &editor, const QString &name)
{
    for (auto *tool : editor.findChildren<QToolButton *>()) {
        if (tool->accessibleName() == name)
            return tool;
    }
    return nullptr;
}

// Answers the link dialog once it is open: types the address and accepts, or cancels.
void answerLinkDialog(const QString &address, bool accept, bool *okWasEnabled = nullptr)
{
    QTimer::singleShot(0, [address, accept, okWasEnabled] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *field = dialog->findChild<QLineEdit *>();
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        field->setText(address);
        auto *ok = buttons->button(QDialogButtonBox::Ok);
        if (okWasEnabled)
            *okWasEnabled = ok->isEnabled();
        if (accept && ok->isEnabled())
            ok->click();
        else
            buttons->button(QDialogButtonBox::Cancel)->click();
    });
}

} // namespace

class TaskDescriptionToolbarTest final : public QObject {
    Q_OBJECT

private slots:
    void formatButtonsMarkTheSelection();
    void listButtonsMakeAndRemoveLists();
    void linkDialogLinksTheSelectionOrInsertsTheAddress();
};

void TaskDescriptionToolbarTest::formatButtonsMarkTheSelection()
{
    bx::ui::TaskDescriptionEditor editor;
    editor.show();
    auto *input = editor.findChild<QTextEdit *>(u"taskDescriptionInput"_s);
    editor.setBbCode(u"слово"_s);
    for (const auto &[name, tag] : {std::pair{u"Полужирный"_s, u"[b]"_s}, std::pair{u"Курсив"_s, u"[i]"_s},
                                    std::pair{u"Подчёркнутый"_s, u"[u]"_s}, std::pair{u"Зачёркнутый"_s, u"[s]"_s}}) {
        input->selectAll();
        auto *tool = button(editor, name);
        QVERIFY2(tool, qPrintable(name));
        tool->click();
        QVERIFY2(tool->isChecked(), qPrintable(name));
        QVERIFY2(editor.bbCode().contains(tag), qPrintable(editor.bbCode()));
        input->selectAll();
        tool->click(); // off again
        QVERIFY2(!editor.bbCode().contains(tag), qPrintable(editor.bbCode()));
    }
}

void TaskDescriptionToolbarTest::listButtonsMakeAndRemoveLists()
{
    bx::ui::TaskDescriptionEditor editor;
    editor.show();
    auto *input = editor.findChild<QTextEdit *>(u"taskDescriptionInput"_s);
    editor.setBbCode(u"первый\nвторой\nтретий"_s);
    input->selectAll();
    button(editor, u"Маркированный список"_s)->click();
    QVERIFY(editor.bbCode().contains(u"[list]"));
    input->selectAll();
    button(editor, u"Маркированный список"_s)->click();
    QVERIFY(!editor.bbCode().contains(u"[list"));

    // Without a selection the list is made and removed for the block of the cursor.
    input->moveCursor(QTextCursor::Start);
    button(editor, u"Нумерованный список"_s)->click();
    QVERIFY(editor.bbCode().contains(u"[list=1]"));
    QVERIFY(button(editor, u"Нумерованный список"_s)->isChecked());
    button(editor, u"Нумерованный список"_s)->click();
    QVERIFY(!editor.bbCode().contains(u"[list"));
}

void TaskDescriptionToolbarTest::linkDialogLinksTheSelectionOrInsertsTheAddress()
{
    bx::ui::TaskDescriptionEditor editor;
    editor.show();
    auto *input = editor.findChild<QTextEdit *>(u"taskDescriptionInput"_s);
    auto *link = button(editor, u"Вставить ссылку"_s);
    QVERIFY(link);
    editor.setBbCode(u"сайт"_s);

    // Not an address: the dialog cannot be accepted.
    bool okEnabled = true;
    input->selectAll();
    answerLinkDialog(u"просто текст"_s, true, &okEnabled);
    link->click();
    QVERIFY(!okEnabled);
    QCOMPARE(editor.bbCode(), u"сайт"_s);

    input->selectAll();
    answerLinkDialog(u"https://example.test/page"_s, true);
    link->click();
    QVERIFY2(editor.bbCode().contains(u"[url=https://example.test/page]сайт[/url]"), qPrintable(editor.bbCode()));

    // Without a selection the address itself is inserted; typing afterwards is plain text again.
    input->moveCursor(QTextCursor::End);
    input->insertPlainText(u" "_s);
    answerLinkDialog(u"https://example.test/second"_s, true);
    link->click();
    input->insertPlainText(u" хвост"_s);
    QVERIFY2(editor.bbCode().contains(u"[url=https://example.test/second]https://example.test/second[/url] хвост"),
             qPrintable(editor.bbCode()));

    // Cancelled: nothing changes.
    const auto before = editor.bbCode();
    answerLinkDialog(u"https://example.test/third"_s, false);
    link->click();
    QCOMPARE(editor.bbCode(), before);
}

QTEST_MAIN(TaskDescriptionToolbarTest)
#include "tst_task_description_toolbar.moc"
