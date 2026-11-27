#pragma once

#include "core/universal/field_descriptor.h"
#include "ui/universal/field_editor_context.h"

#include <QHash>

#include <functional>

class QWidget;

namespace bx::ui {

class FieldEditor;

// The registry «field type → editor» of the record form. Every FieldType has an editor:
//   String, Url, Address            TextLineFieldEditor
//   Text                            RichTextFieldEditor (the task description editor)
//   Integer, Double                 NumberFieldEditor
//   Money                           MoneyFieldEditor (amount and currency)
//   Date, DateTime                  DateFieldEditor (user's zone)
//   Boolean                         BooleanFieldEditor
//   Enumeration, Status, Category   ChoiceFieldEditor
//   User                            PeopleFieldEditor (EntityPicker)
//   Department, EntityLink, Client,
//   IblockElement, IblockSection,
//   HlblockElement                  LinkFieldEditor (EntitySearch)
//   Multifield                      MultifieldFieldEditor
//   File                            FileFieldEditor
//   Composite                       CompositeFieldEditor (an editor per part)
//   ResourceBooking, Html, Opaque   ReadOnlyFieldEditor (only viewed; marked so)
// A multiple field of a type edited one item at a time (texts, numbers, money, dates, composites)
// gets a MultipleFieldEditor of single editors. A field that is not editable (readOnly, Opaque)
// always gets the read-only one. A section may replace the editor of one type (setCreator), for
// example with a booking editor; the replacement serves the multiple items and composite parts too.
class FieldEditorFactory {
public:
    using Creator = std::function<FieldEditor *(const FieldDescriptor &, const FieldEditorContext &, QWidget *)>;

    FieldEditorFactory() = default;

    void setCreator(FieldType type, Creator creator);
    void clearCreator(FieldType type);
    bool hasCreator(FieldType type) const { return m_creators.contains(int(type)); }
    FieldEditor *create(const FieldDescriptor &field, const FieldEditorContext &context, QWidget *parent) const;

    // Whether create() gives a read-only editor for the field with the built-in table.
    static bool viewOnly(const FieldDescriptor &field);
    // Whether a multiple field of the type is edited as a list of single editors.
    static bool editedItemByItem(FieldType type);

private:
    FieldEditor *createSingle(const FieldDescriptor &field, const FieldEditorContext &context, QWidget *parent) const;

    QHash<int, Creator> m_creators;
};

} // namespace bx::ui
