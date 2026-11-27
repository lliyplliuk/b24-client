#include "ui/universal/choice_field_editor.h"

#include "ui/task_dialog_controls.h"

#include <QComboBox>
#include <QListWidget>
#include <QVBoxLayout>

namespace bx::ui {

namespace {

constexpr int TitleRole = Qt::UserRole + 1;

QString titleOf(const FieldDescriptor &field, const FieldReference &reference)
{
    if (const FieldOption *option = field.option(reference.id); option && !option->title.isEmpty())
        return option->title;
    return reference.title.isEmpty() ? reference.id : reference.title;
}

} // namespace

ChoiceFieldEditor::ChoiceFieldEditor(const FieldDescriptor &field, QWidget *parent) : FieldEditor(field, parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    if (field.multiple) {
        m_list = new QListWidget(this);
        m_list->setObjectName(QStringLiteral("fieldChoiceList"));
        m_list->setAccessibleName(accessibleTitle());
        layout->addWidget(m_list);
        setFocusProxy(m_list);
    } else {
        m_combo = new QComboBox(this);
        editor(m_combo);
        m_combo->setAccessibleName(accessibleTitle());
        layout->addWidget(m_combo);
        setFocusProxy(m_combo);
    }
    fill(initialValue());
    if (m_list)
        connect(m_list, &QListWidget::itemChanged, this, [this] { markEdited(); });
    else
        connect(m_combo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { markEdited(); });
}

void ChoiceFieldEditor::fill(const FieldValue &value)
{
    QVector<FieldReference> extra;
    for (int i = 0; i < value.count(); ++i)
        if (!field().option(value.toReference(i).id))
            extra.append(value.toReference(i));
    const QStringList chosen = value.ids();
    if (m_combo) {
        m_combo->clear();
        m_combo->addItem(QStringLiteral("Не выбрано"), QString());
        for (const FieldOption &option : field().options) {
            m_combo->addItem(option.title.isEmpty() ? option.id : option.title, option.id);
            m_combo->setItemData(m_combo->count() - 1, option.title, TitleRole);
        }
        for (const FieldReference &reference : extra) {
            m_combo->addItem(titleOf(field(), reference), reference.id);
            m_combo->setItemData(m_combo->count() - 1, reference.title, TitleRole);
        }
        const int index = chosen.isEmpty() ? 0 : m_combo->findData(chosen.first());
        m_combo->setCurrentIndex(index < 0 ? 0 : index);
        return;
    }
    m_list->clear();
    const auto add = [this, &chosen](const QString &id, const QString &shown, const QString &title) {
        auto *item = new QListWidgetItem(shown, m_list);
        item->setData(Qt::UserRole, id);
        item->setData(TitleRole, title);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
        item->setCheckState(chosen.contains(id) ? Qt::Checked : Qt::Unchecked);
    };
    for (const FieldOption &option : field().options)
        add(option.id, option.title.isEmpty() ? option.id : option.title, option.title);
    for (const FieldReference &reference : extra)
        add(reference.id, titleOf(field(), reference), reference.title);
}

void ChoiceFieldEditor::load(const FieldValue &value) { fill(value); }

FieldValue ChoiceFieldEditor::current() const
{
    QVector<FieldReference> chosen;
    if (m_combo) {
        const QString id = m_combo->currentData().toString();
        if (!id.isEmpty())
            chosen.append({id, m_combo->currentData(TitleRole).toString()});
        return chosen.isEmpty() ? FieldValue::empty(field().type) : FieldValue::reference(field().type, chosen.first());
    }
    for (int i = 0; i < m_list->count(); ++i) {
        const QListWidgetItem *item = m_list->item(i);
        if (item->checkState() == Qt::Checked)
            chosen.append({item->data(Qt::UserRole).toString(), item->data(TitleRole).toString()});
    }
    return FieldValue::references(field().type, chosen);
}

} // namespace bx::ui
