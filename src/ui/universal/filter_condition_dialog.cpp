#include "ui/universal/filter_condition_dialog.h"

#include "ui/theme.h"
#include "ui/widget_role.h"

#include <QDialogButtonBox>
#include <QPushButton>
#include <QTimer>
#include <QLabel>
#include <QVBoxLayout>

namespace bx::ui {

FilterConditionDialog::FilterConditionDialog(const QVector<FieldDescriptor> &fields, const FieldEditorContext &context,
                                             const FieldEditorFactory &factory, const QString &currentUserId,
                                             const QString &title, QWidget *parent)
    : QDialog(parent), m_editor(new FilterConditionEditor(fields, context, factory, currentUserId, this)),
      m_error(new QLabel(this))
{
    setWindowTitle(title);
    setModal(true);
    setProperty("workspaceDialog", true);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(theme::space::Xl, theme::space::Xl, theme::space::Xl, theme::space::Xl);
    layout->setSpacing(theme::space::M);
    layout->addWidget(m_editor);
    theme::setTextRole(m_error, theme::TextRole::Error);
    m_error->setWordWrap(true);
    m_error->setAccessibleName(QStringLiteral("Ошибка фильтра"));
    m_error->hide();
    layout->addWidget(m_error);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    // Own captions: the button box would take Qt's translations, which the application does not ship.
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Применить"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Отмена"));
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &FilterConditionDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_editor, &FilterConditionEditor::changed, m_error, &QLabel::hide);
    setFocusProxy(m_editor);
    // The width follows the content: the form grows with the field or operator chosen, never shrinks
    // under the user's hand.
    resize(sizeHint());
    connect(m_editor, &FilterConditionEditor::changed, this, [this] {
        QTimer::singleShot(0, this, [this] { resize(size().expandedTo(sizeHint())); });
    });
}

void FilterConditionDialog::accept()
{
    QString problem = m_editor->inputError();
    if (problem.isEmpty() && !m_editor->condition().isComplete())
        problem = QStringLiteral("Укажите значение");
    if (!problem.isEmpty()) {
        m_error->setText(problem);
        m_error->setAccessibleName(QStringLiteral("Ошибка фильтра: %1").arg(problem));
        m_error->show();
        return;
    }
    QDialog::accept();
}

} // namespace bx::ui
