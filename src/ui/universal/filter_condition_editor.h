#pragma once

#include "core/universal/entity_schema.h"
#include "core/universal/filter_condition.h"
#include "ui/universal/field_editor_context.h"
#include "ui/universal/field_editor_factory.h"

#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QVBoxLayout;

namespace bx::ui {

class FieldEditor;

// The form of one filter condition: the field, the operator the field offers (FilterCondition::choicesFor)
// and the value inputs. The values are typed with the same editors as the record form
// (FieldEditorFactory), made for a filter: a text field gets a text line, a moment field gets dates
// (a filter works in days), a list or people field takes several values for «один из». For a people
// field «Я» adds the signed-in user.
class FilterConditionEditor final : public QWidget {
    Q_OBJECT
public:
    FilterConditionEditor(const QVector<FieldDescriptor> &fields, const FieldEditorContext &context,
                          const FieldEditorFactory &factory, const QString &currentUserId, QWidget *parent);

    // The fields of the schema a user can filter by: filterable, in schema order.
    static QVector<FieldDescriptor> filterableFields(const EntitySchema &schema);

    QComboBox *fieldBox() const { return m_field; }
    QComboBox *operatorBox() const { return m_operator; }
    QCheckBox *meBox() const { return m_me; }
    // The value editors of the current operator: none, one, or two (from, to).
    const QVector<FieldEditor *> &valueEditors() const { return m_editors; }

    void setCondition(const FilterCondition &condition);
    // What the form holds now; may be incomplete (see FilterCondition::isComplete).
    FilterCondition condition() const;
    // Why a typed value is not a value ("12a" in a number); empty when all inputs are fine.
    QString inputError() const;

signals:
    void changed();

private:
    const FieldDescriptor *currentField() const;
    FilterChoice currentChoice() const;
    void fillOperators();
    void rebuildValues();
    FieldDescriptor valueField(const FieldDescriptor &field, FilterOp op) const;

    QVector<FieldDescriptor> m_fields;
    FieldEditorContext m_context;
    FieldEditorFactory m_factory;
    QString m_userId;
    QVector<FilterChoice> m_choices;
    QComboBox *m_field;
    QComboBox *m_operator;
    QVBoxLayout *m_values;
    QCheckBox *m_me;
    QVector<FieldEditor *> m_editors;
};

} // namespace bx::ui
