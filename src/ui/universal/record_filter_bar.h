#pragma once

#include "core/universal/entity_schema.h"
#include "core/universal/filter_condition.h"
#include "ui/universal/field_editor_context.h"
#include "ui/universal/field_editor_factory.h"

#include <QVector>
#include <QWidget>

class QHBoxLayout;
class QWidget;
class QMenu;
class QToolButton;

namespace bx::ui {

class FilterChip;

// The filter row of the record list: «Фильтр» (adds a condition by the fields the schema marks
// filterable), a chip per active condition («×» removes it, the text edits it), «Сохранённые» (sets
// of conditions kept locally under the storage key: apply, save the current, rename, delete) and
// «Сбросить». «Фильтр» and «Сохранённые» are the bar's controls (takeControls hands them to the
// list's toolbar); the bar itself is then only the chip row and shows up when there is a chip. Values are typed with the record form's editors (FilterConditionEditor). The bar only
// holds conditions; the list turns them into FieldFilter (FilterCondition::toFilter) on every
// conditionsChanged. It hides itself when the schema has nothing to filter by.
class RecordFilterBar final : public QWidget {
    Q_OBJECT
public:
    explicit RecordFilterBar(QWidget *parent = nullptr);

    // Fields to filter by. Conditions on fields the schema does not offer are dropped.
    void setSchema(const EntitySchema &schema);
    // Zone, language, avatars and entity search the value editors and the chip texts need.
    void setContext(const FieldEditorContext &context);
    void setEditorFactory(const FieldEditorFactory &factory) { m_factory = factory; }
    // The signed-in user: «я» in people filters.
    void setCurrentUserId(const QString &id);
    // Where saved sets live; empty: no saved sets (no schema yet).
    void setStorageKey(const QString &key);

    const QVector<FilterCondition> &conditions() const { return m_conditions; }
    // Adds a condition; false when the field is not filterable here or a value is missing.
    bool addCondition(const FilterCondition &condition);
    // Replaces every condition; the ones that do not fit are skipped.
    void setConditions(const QVector<FilterCondition> &conditions);
    void removeCondition(int index);
    void reset();
    // The condition form in a dialog: a new one (index -1) or the chip's.
    void openEditor(int index = -1);

    // The «Фильтр» / «Сохранённые» pair as one widget, for the toolbar of the list. The caller puts it
    // into a layout; the bar then hides itself while it has no condition.
    QWidget *takeControls();

    int chipCount() const { return int(m_chips.size()); }
    FilterChip *chip(int index) const { return m_chips.at(index); }
    QToolButton *addButton() const { return m_add; }
    QToolButton *savedButton() const { return m_saved; }
    QToolButton *resetButton() const { return m_reset; }
    QMenu *savedMenu() const { return m_savedMenu; }

    // Saved sets. save replaces a set of the same name; apply puts a set in place of the conditions.
    QStringList savedNames() const;
    bool saveCurrent(const QString &name);
    bool applySaved(const QString &name);
    bool renameSaved(const QString &name, const QString &newName);
    bool deleteSaved(const QString &name);

signals:
    void conditionsChanged();

private:
    const FieldDescriptor *fieldOf(const QString &code) const;
    bool fits(const FilterCondition &condition) const;
    void refresh();
    void rebuildSavedMenu();
    void promptSave();
    void promptRename(const QString &name);

    EntitySchema m_schema;
    QVector<FieldDescriptor> m_fields;
    FieldEditorContext m_context;
    FieldEditorFactory m_factory;
    QString m_userId;
    QString m_storageKey;
    QVector<FilterCondition> m_conditions;
    QVector<FilterChip *> m_chips;
    QWidget *m_controls;
    bool m_controlsTaken = false;
    QToolButton *m_add;
    QToolButton *m_saved;
    QToolButton *m_reset;
    QMenu *m_savedMenu;
    QHBoxLayout *m_chipsLayout;
};

} // namespace bx::ui
