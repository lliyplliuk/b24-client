#include "ui/universal/people_field_editor.h"

#include "core/universal/entity_search.h"
#include "ui/entity_picker.h"

#include <QLineEdit>
#include <QPointer>
#include <QVBoxLayout>

namespace bx::ui {

PeopleFieldEditor::PeopleFieldEditor(const FieldDescriptor &field, const FieldEditorContext &context, QWidget *parent)
    : FieldEditor(field, parent), m_picker(new EntityPicker(field.displayTitle(), field.multiple, this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_picker);
    m_picker->setAvatarSource(context.avatars, {});
    if (EntitySearch *search = context.search) {
        QPointer<EntityPicker> picker = m_picker;
        m_picker->setSearchHandler([search, picker](const QString &request, const QString &query) {
            search->search({entityType()}, query, [picker, request](const QVector<EntitySearchHit> &hits,
                                                                     const QString &error) {
                if (!picker)
                    return;
                if (!error.isEmpty()) {
                    picker->showRequestError(request);
                    return;
                }
                QVector<Person> people;
                for (const EntitySearchHit &hit : hits)
                    if (hit.entityType.isEmpty() || hit.entityType == entityType())
                        people.append({hit.id, hit.title, hit.subtitle, hit.avatar});
                picker->setResults(request, people);
            });
        });
    } else {
        m_picker->input()->setPlaceholderText(QStringLiteral("Поиск недоступен"));
        m_picker->input()->setEnabled(false);
    }
    setFocusProxy(m_picker->input());
    m_picker->onChange = [this] { markEdited(); };
}

QWidget *PeopleFieldEditor::focusTarget() const { return m_picker->input(); }

void PeopleFieldEditor::load(const FieldValue &value)
{
    QVector<TaskPerson> people;
    for (int i = 0; i < value.count(); ++i) {
        const FieldReference person = value.toReference(i);
        people.append({person.id, person.title, person.avatar});
    }
    m_picker->setPeople(people);
}

FieldValue PeopleFieldEditor::current() const
{
    QVector<FieldReference> people;
    for (const TaskPerson &person : m_picker->people())
        if (!person.id.isEmpty())
            people.append({person.id, person.name, person.avatarUrl});
    if (field().multiple)
        return FieldValue::references(FieldType::User, people);
    return people.isEmpty() ? FieldValue::empty(FieldType::User) : FieldValue::reference(FieldType::User, people.first());
}

} // namespace bx::ui
