#include "ui/universal/filter_condition_editor.h"

#include "ui/universal/field_editor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <utility>

namespace bx::ui {

FilterConditionEditor::FilterConditionEditor(const QVector<FieldDescriptor> &fields, const FieldEditorContext &context,
                                             const FieldEditorFactory &factory, const QString &currentUserId,
                                             QWidget *parent)
    : QWidget(parent), m_fields(fields), m_context(context), m_factory(factory), m_userId(currentUserId),
      m_field(new QComboBox(this)), m_operator(new QComboBox(this)), m_values(new QVBoxLayout),
      m_me(new QCheckBox(QStringLiteral("Я"), this))
{
    setObjectName(QStringLiteral("filterConditionEditor"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *form = new QFormLayout;
    m_field->setAccessibleName(QStringLiteral("Поле фильтра"));
    m_operator->setAccessibleName(QStringLiteral("Условие фильтра"));
    for (const FieldDescriptor &field : m_fields)
        m_field->addItem(field.displayTitle(), field.code);
    form->addRow(QStringLiteral("Поле"), m_field);
    form->addRow(QStringLiteral("Условие"), m_operator);
    layout->addLayout(form);
    m_values->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(m_values);
    m_me->setAccessibleName(QStringLiteral("Я: добавить меня к выбранным"));
    m_me->hide();
    layout->addWidget(m_me);
    setFocusProxy(m_field);

    connect(m_field, &QComboBox::currentIndexChanged, this, [this] {
        fillOperators();
        rebuildValues();
        emit changed();
    });
    connect(m_operator, &QComboBox::currentIndexChanged, this, [this] {
        rebuildValues();
        emit changed();
    });
    connect(m_me, &QCheckBox::toggled, this, &FilterConditionEditor::changed);
    fillOperators();
    rebuildValues();
}

QVector<FieldDescriptor> FilterConditionEditor::filterableFields(const EntitySchema &schema)
{
    QVector<FieldDescriptor> out;
    for (const FieldDescriptor &field : schema.fields)
        if (field.filterable)
            out.append(field);
    return out;
}

const FieldDescriptor *FilterConditionEditor::currentField() const
{
    const int at = m_field->currentIndex();
    return at >= 0 && at < m_fields.size() ? &m_fields.at(at) : nullptr;
}

FilterChoice FilterConditionEditor::currentChoice() const
{
    const int at = m_operator->currentIndex();
    return at >= 0 && at < m_choices.size() ? m_choices.at(at) : FilterChoice();
}

void FilterConditionEditor::fillOperators()
{
    const QSignalBlocker block(m_operator);
    m_operator->clear();
    m_choices.clear();
    if (const FieldDescriptor *field = currentField())
        m_choices = FilterCondition::choicesFor(*field);
    for (const FilterChoice &choice : std::as_const(m_choices))
        m_operator->addItem(choice.title);
    if (!m_choices.isEmpty())
        m_operator->setCurrentIndex(0);
}

// The descriptor an editor is made from: the field as a filter sees it. Nothing here is required or
// read-only; lines of text and days stand for rich text and moments.
FieldDescriptor FilterConditionEditor::valueField(const FieldDescriptor &field, FilterOp op) const
{
    FieldDescriptor out = field;
    out.readOnly = false;
    out.immutable = false;
    out.hidden = false;
    out.required = FieldRequirement::Optional;
    out.multiple = false;
    switch (field.type) {
    case FieldType::Text:
    case FieldType::Html: out.type = FieldType::String; break;
    case FieldType::DateTime: out.type = FieldType::Date; break;
    case FieldType::Enumeration:
    case FieldType::Status:
    case FieldType::Category:
    case FieldType::User:
    case FieldType::Department:
    case FieldType::EntityLink:
    case FieldType::Client:
    case FieldType::IblockElement:
    case FieldType::IblockSection:
    case FieldType::HlblockElement: out.multiple = op == FilterOp::AnyOf; break;
    default: break;
    }
    return out;
}

void FilterConditionEditor::rebuildValues()
{
    while (QLayoutItem *item = m_values->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    m_editors.clear();
    m_me->setChecked(false);
    const FieldDescriptor *field = currentField();
    const FilterChoice choice = currentChoice();
    m_me->setVisible(field && field->type == FieldType::User && choice.op == FilterOp::AnyOf && !m_userId.isEmpty());
    if (!field)
        return;
    FilterCondition probe;
    probe.op = choice.op;
    probe.period = choice.period;
    const int inputs = probe.inputCount();
    for (int i = 0; i < inputs; ++i) {
        if (inputs == 2)
            m_values->addWidget(new QLabel(i == 0 ? QStringLiteral("от") : QStringLiteral("до"), this));
        const FieldDescriptor wanted = valueField(*field, choice.op);
        FieldEditor *editor = m_factory.create(wanted, m_context, this);
        // A flag filter starts at «Да»: the check box has no third state.
        editor->setValue(wanted.type == FieldType::Boolean ? FieldValue::boolean(true)
                                                           : FieldValue::empty(wanted.type, wanted.multiple));
        connect(editor, &FieldEditor::edited, this, &FilterConditionEditor::changed);
        m_values->addWidget(editor);
        m_editors.append(editor);
    }
}

void FilterConditionEditor::setCondition(const FilterCondition &condition)
{
    int fieldAt = -1;
    for (int i = 0; i < m_fields.size(); ++i)
        if (m_fields.at(i).code == condition.field)
            fieldAt = i;
    if (fieldAt < 0)
        return;
    {
        const QSignalBlocker blockField(m_field);
        const QSignalBlocker blockOperator(m_operator);
        m_field->setCurrentIndex(fieldAt);
        fillOperators();
        for (int i = 0; i < m_choices.size(); ++i)
            if (m_choices.at(i).op == condition.op && m_choices.at(i).period == condition.period)
                m_operator->setCurrentIndex(i);
        rebuildValues();
    }
    FieldValue first = condition.value;
    if (!m_me->isHidden() && first.type() == FieldType::User) {
        QVector<FieldReference> others;
        bool me = false;
        for (int i = 0; i < first.count(); ++i) {
            if (first.toId(i) == m_userId)
                me = true;
            else
                others.append(first.toReference(i));
        }
        m_me->setChecked(me);
        first = FieldValue::references(FieldType::User, others);
    }
    if (m_editors.size() > 0 && !first.isEmpty())
        m_editors.at(0)->setValue(first);
    if (m_editors.size() > 1 && !condition.upper.isEmpty())
        m_editors.at(1)->setValue(condition.upper);
}

FilterCondition FilterConditionEditor::condition() const
{
    FilterCondition out;
    const FieldDescriptor *field = currentField();
    if (!field)
        return out;
    const FilterChoice choice = currentChoice();
    out.field = field->code;
    out.op = choice.op;
    out.period = choice.period;
    if (m_editors.size() > 0)
        out.value = m_editors.at(0)->value();
    if (m_editors.size() > 1)
        out.upper = m_editors.at(1)->value();
    if (!m_me->isHidden() && m_me->isChecked()) {
        QVector<FieldReference> people;
        bool present = false;
        for (int i = 0; i < out.value.count(); ++i) {
            people.append(out.value.toReference(i));
            present = present || out.value.toId(i) == m_userId;
        }
        if (!present)
            people.append({m_userId, QStringLiteral("Я")});
        out.value = FieldValue::references(FieldType::User, people);
    }
    return out;
}

QString FilterConditionEditor::inputError() const
{
    for (const FieldEditor *editor : m_editors)
        if (const QString error = editor->inputError(); !error.isEmpty())
            return error;
    return QString();
}

} // namespace bx::ui
