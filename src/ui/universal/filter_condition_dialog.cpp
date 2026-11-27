#include "ui/universal/filter_condition_dialog.h"

#include <QDialogButtonBox>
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
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_editor);
    m_error->setWordWrap(true);
    m_error->setAccessibleName(QStringLiteral("Ошибка фильтра"));
    m_error->hide();
    layout->addWidget(m_error);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &FilterConditionDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_editor, &FilterConditionEditor::changed, m_error, &QLabel::hide);
    setFocusProxy(m_editor);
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
