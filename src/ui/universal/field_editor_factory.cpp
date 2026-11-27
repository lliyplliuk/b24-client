#include "ui/universal/field_editor_factory.h"

#include "ui/universal/boolean_field_editor.h"
#include "ui/universal/choice_field_editor.h"
#include "ui/universal/composite_field_editor.h"
#include "ui/universal/date_field_editor.h"
#include "ui/universal/file_field_editor.h"
#include "ui/universal/link_field_editor.h"
#include "ui/universal/money_field_editor.h"
#include "ui/universal/multifield_field_editor.h"
#include "ui/universal/multiple_field_editor.h"
#include "ui/universal/number_field_editor.h"
#include "ui/universal/people_field_editor.h"
#include "ui/universal/read_only_field_editor.h"
#include "ui/universal/rich_text_field_editor.h"
#include "ui/universal/text_line_field_editor.h"

#include <utility>

namespace bx::ui {

namespace {

QString viewOnlyNote(const FieldDescriptor &field)
{
    if (field.readOnly)
        return QStringLiteral("Только чтение");
    switch (field.type) {
    case FieldType::ResourceBooking: return QStringLiteral("Только просмотр: бронирование пока меняется на портале");
    case FieldType::Html: return QStringLiteral("Только просмотр: разметка меняется на портале");
    case FieldType::Opaque: return QStringLiteral("Только просмотр: тип поля не поддерживается");
    case FieldType::Boolean: return QStringLiteral("Только просмотр");
    default: break;
    }
    return QStringLiteral("Только просмотр");
}

} // namespace

void FieldEditorFactory::setCreator(FieldType type, Creator creator) { m_creators.insert(int(type), std::move(creator)); }

void FieldEditorFactory::clearCreator(FieldType type) { m_creators.remove(int(type)); }

bool FieldEditorFactory::viewOnly(const FieldDescriptor &field)
{
    if (!field.editable())
        return true;
    switch (field.type) {
    case FieldType::ResourceBooking:
    case FieldType::Html:
    case FieldType::Opaque: return true;
    case FieldType::Boolean: return field.multiple;
    default: break;
    }
    return false;
}

bool FieldEditorFactory::editedItemByItem(FieldType type)
{
    switch (type) {
    case FieldType::String:
    case FieldType::Text:
    case FieldType::Url:
    case FieldType::Address:
    case FieldType::Integer:
    case FieldType::Double:
    case FieldType::Date:
    case FieldType::DateTime:
    case FieldType::Money:
    case FieldType::Composite: return true;
    default: break;
    }
    return false;
}

FieldEditor *FieldEditorFactory::create(const FieldDescriptor &field, const FieldEditorContext &context,
                                        QWidget *parent) const
{
    // A replacement creator decides for its type itself (a booking editor is the point of one).
    if (field.editable()) {
        if (const auto it = m_creators.constFind(int(field.type)); it != m_creators.cend() && *it)
            if (FieldEditor *editor = (*it)(field, context, parent))
                return editor;
    }
    if (viewOnly(field))
        return new ReadOnlyFieldEditor(field, context, viewOnlyNote(field), parent);
    if (field.multiple && editedItemByItem(field.type)) {
        FieldDescriptor single = field;
        single.multiple = false;
        // The list adds items later: it keeps its own copy of this factory.
        const FieldEditorFactory factory = *this;
        return new MultipleFieldEditor(
            field,
            [factory, single, context](QWidget *itemParent) { return factory.create(single, context, itemParent); },
            parent);
    }
    return createSingle(field, context, parent);
}

FieldEditor *FieldEditorFactory::createSingle(const FieldDescriptor &field, const FieldEditorContext &context,
                                              QWidget *parent) const
{
    switch (field.type) {
    case FieldType::String:
    case FieldType::Url:
    case FieldType::Address: return new TextLineFieldEditor(field, parent);
    case FieldType::Text: return new RichTextFieldEditor(field, parent);
    case FieldType::Integer:
    case FieldType::Double: return new NumberFieldEditor(field, parent);
    case FieldType::Money: return new MoneyFieldEditor(field, parent);
    case FieldType::Date:
    case FieldType::DateTime: return new DateFieldEditor(field, context.culture, parent);
    case FieldType::Boolean: return new BooleanFieldEditor(field, parent);
    case FieldType::Enumeration:
    case FieldType::Status:
    case FieldType::Category: return new ChoiceFieldEditor(field, parent);
    case FieldType::User: return new PeopleFieldEditor(field, context, parent);
    case FieldType::Department:
    case FieldType::EntityLink:
    case FieldType::Client:
    case FieldType::IblockElement:
    case FieldType::IblockSection:
    case FieldType::HlblockElement: return new LinkFieldEditor(field, context, parent);
    case FieldType::Multifield: return new MultifieldFieldEditor(field, parent);
    case FieldType::File: return new FileFieldEditor(field, parent);
    case FieldType::Composite: return new CompositeFieldEditor(field, context, *this, parent);
    case FieldType::ResourceBooking:
    case FieldType::Html:
    case FieldType::Opaque: break;
    }
    return new ReadOnlyFieldEditor(field, context, viewOnlyNote(field), parent);
}

} // namespace bx::ui
