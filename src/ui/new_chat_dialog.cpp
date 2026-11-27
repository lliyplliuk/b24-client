#include "ui/new_chat_dialog.h"

#include "core/backend.h"
#include "ui/task_people_input.h"

#include <QDialogButtonBox>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace bx::ui {

NewChatDialog::NewChatDialog(Backend *backend, QWidget *parent)
    : QDialog(parent),
      m_people(new TaskPeopleInput(QStringLiteral("Участники чата"), true, this)),
      m_title(new QLineEdit(this))
{
    setWindowTitle(QStringLiteral("Новый чат"));
    setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_people);
    m_title->setAccessibleName(QStringLiteral("Название группы"));
    m_title->setPlaceholderText(QStringLiteral("Название группы (необязательно)"));
    layout->addWidget(m_title);
    auto *buttons = new QDialogButtonBox(this);
    auto *submit = buttons->addButton(QStringLiteral("Открыть чат"), QDialogButtonBox::AcceptRole);
    buttons->addButton(QStringLiteral("Отмена"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_people->onChange = [this, submit] {
        const bool group = people().size() > 1;
        m_title->setVisible(group);
        submit->setEnabled(!people().isEmpty());
        submit->setText(group ? QStringLiteral("Создать чат") : QStringLiteral("Открыть чат"));
        submit->setAccessibleName(submit->text());
    };
    m_people->onChange();
    m_people->setSearchHandler([backend](const QString &id, const QString &query) {
        backend->searchPeople(id, query);
    });
    connect(backend, &Backend::peopleFound, m_people, &TaskPeopleInput::setResults);
    connect(backend, &Backend::failed, this, [this](const QString &key, const QString &) {
        const auto op = parseOperation(key);
        if (op.kind == OperationKind::SearchPeople)
            m_people->showRequestError(op.ids.value(0));
    });
}

const QVector<TaskPerson> &NewChatDialog::people() const
{
    return m_people->people();
}

QString NewChatDialog::groupTitle() const
{
    return m_title->text().trimmed();
}

void NewChatDialog::showSuggestions()
{
    m_people->input()->setFocus();
    m_people->showInitialSuggestions();
}

} // namespace bx::ui
