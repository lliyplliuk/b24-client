#pragma once

#include "ui/universal/filter_condition_editor.h"

#include <QDialog>

class QDialogButtonBox;
class QLabel;

namespace bx::ui {

// «Добавить фильтр» / «Изменить фильтр»: a FilterConditionEditor with OK and Cancel. OK is refused,
// with the reason shown, while a value is missing or is not a value.
class FilterConditionDialog final : public QDialog {
    Q_OBJECT
public:
    FilterConditionDialog(const QVector<FieldDescriptor> &fields, const FieldEditorContext &context,
                          const FieldEditorFactory &factory, const QString &currentUserId, const QString &title,
                          QWidget *parent);

    FilterConditionEditor *editor() const { return m_editor; }
    FilterCondition condition() const { return m_editor->condition(); }
    QLabel *errorLabel() const { return m_error; }

    void accept() override;

private:
    FilterConditionEditor *m_editor;
    QLabel *m_error;
};

} // namespace bx::ui
