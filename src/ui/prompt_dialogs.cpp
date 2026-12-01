#include "ui/prompt_dialogs.h"

#include "core/backend.h"

#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>

namespace bx::ui {
namespace {

QInputDialog *createPrompt(QWidget *parent, const PromptText &text, Backend *backend)
{
    auto *prompt = new QInputDialog(parent);
    prompt->setAttribute(Qt::WA_DeleteOnClose);
    if (!text.objectName.isEmpty())
        prompt->setObjectName(text.objectName);
    prompt->setWindowTitle(text.title);
    prompt->setLabelText(text.label);
    prompt->setOkButtonText(text.accept);
    prompt->setCancelButtonText(QStringLiteral("Отмена"));
    if (backend)
        QObject::connect(backend, &Backend::accountScopeChanged, prompt, &QDialog::reject);
    return prompt;
}

QInputDialog *openPrompt(QInputDialog *prompt, QObject *receiver, std::function<void(const QString &)> accepted)
{
    QObject::connect(prompt, &QInputDialog::textValueSelected, receiver,
                     [accepted = std::move(accepted)](const QString &value) {
        const auto chosen = value.trimmed();
        if (!chosen.isEmpty())
            accepted(chosen);
    });
    prompt->open();
    // QInputDialog selects its text when shown.
    for (auto *field : prompt->findChildren<QLineEdit *>()) {
        field->deselect();
        field->end(false);
    }
    return prompt;
}

QPushButton *addConfirmationButtons(QMessageBox &box, const QString &acceptText, const QString &cancelText)
{
    auto *accept = box.addButton(acceptText, QMessageBox::AcceptRole);
    accept->setAccessibleName(acceptText);
    auto *cancel = box.addButton(cancelText, QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    return accept;
}

} // namespace

bool confirmSecondInstance()
{
    QMessageBox box(QMessageBox::Warning, QStringLiteral("Битрикс24 уже запущен"),
                    QStringLiteral("Вторая копия может показывать уведомления и счётчики дважды."),
                    QMessageBox::NoButton);
    auto *ignore = addConfirmationButtons(box, QStringLiteral("Игнорировать"), QStringLiteral("Прервать"));
    box.exec();
    return box.clickedButton() == ignore;
}

QInputDialog *openTextPrompt(QWidget *parent, const PromptText &text, const QString &initial, Backend *backend,
                             QObject *receiver, std::function<void(const QString &)> accepted)
{
    auto *prompt = createPrompt(parent, text, backend);
    prompt->setTextValue(initial);
    return openPrompt(prompt, receiver, std::move(accepted));
}

QInputDialog *openItemPrompt(QWidget *parent, const PromptText &text, const QStringList &items, Backend *backend,
                             QObject *receiver, std::function<void(const QString &)> accepted)
{
    auto *prompt = createPrompt(parent, text, backend);
    prompt->setComboBoxEditable(true);
    prompt->setComboBoxItems(items);
    prompt->setTextValue(items.value(0));
    return openPrompt(prompt, receiver, std::move(accepted));
}

QMessageBox *openConfirmation(QWidget *parent, const PromptText &text, Backend *backend, QObject *receiver,
                              std::function<void()> accepted)
{
    auto *confirm = new QMessageBox(QMessageBox::Warning, text.title, text.label, QMessageBox::NoButton, parent);
    confirm->setAttribute(Qt::WA_DeleteOnClose);
    if (!text.objectName.isEmpty())
        confirm->setObjectName(text.objectName);
    confirm->setTextFormat(Qt::PlainText);
    auto *accept = addConfirmationButtons(*confirm, text.accept, QStringLiteral("Отмена"));
    if (backend)
        QObject::connect(backend, &Backend::accountScopeChanged, confirm, &QDialog::reject);
    QObject::connect(confirm, &QMessageBox::buttonClicked, receiver,
                     [accept, accepted = std::move(accepted)](QAbstractButton *button) {
        if (button == accept)
            accepted();
    });
    confirm->open();
    return confirm;
}

} // namespace bx::ui
