#include "ui/universal/record_filter_bar.h"

#include "core/universal/saved_filter_store.h"
#include "ui/theme.h"
#include "ui/universal/filter_chip.h"
#include "ui/widget_role.h"
#include "ui/universal/filter_condition_dialog.h"
#include "ui/universal/filter_condition_editor.h"
#include "ui/universal/filter_condition_text.h"

#include <QAction>
#include <QHBoxLayout>
#include "ui/prompt_dialogs.h"
#include <QLineEdit>
#include <QMenu>
#include <QToolButton>

#include <utility>

namespace bx::ui {

RecordFilterBar::RecordFilterBar(QWidget *parent)
    : QWidget(parent), m_controls(new QWidget(this)), m_add(new QToolButton(m_controls)),
      m_saved(new QToolButton(m_controls)), m_reset(new QToolButton(this)), m_savedMenu(new QMenu(this)),
      m_chipsLayout(new QHBoxLayout)
{
    setObjectName(QStringLiteral("recordFilterBar"));
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(theme::space::S);
    auto *controls = new QHBoxLayout(m_controls);
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(theme::space::S);
    theme::setRole(m_add, theme::Role::ToolButton);
    theme::setRole(m_saved, theme::Role::ToolButton);
    theme::setRole(m_reset, theme::Role::ToolButton);
    m_add->setText(QStringLiteral("Фильтр"));
    m_add->setAccessibleName(QStringLiteral("Добавить фильтр"));
    m_add->setFocusPolicy(Qt::StrongFocus);
    controls->addWidget(m_add);
    layout->addWidget(m_controls);
    m_chipsLayout->setContentsMargins(0, 0, 0, 0);
    m_chipsLayout->setSpacing(theme::space::Xs);
    layout->addLayout(m_chipsLayout);
    layout->addStretch(1);
    m_saved->setText(QStringLiteral("Сохранённые"));
    m_saved->setAccessibleName(QStringLiteral("Сохранённые наборы фильтров"));
    m_saved->setPopupMode(QToolButton::InstantPopup);
    m_saved->setMenu(m_savedMenu);
    m_saved->setFocusPolicy(Qt::StrongFocus);
    controls->addWidget(m_saved);
    m_reset->setText(QStringLiteral("Сбросить"));
    m_reset->setAccessibleName(QStringLiteral("Сбросить фильтры"));
    m_reset->setFocusPolicy(Qt::StrongFocus);
    layout->addWidget(m_reset);

    connect(m_add, &QToolButton::clicked, this, [this] { openEditor(-1); });
    connect(m_reset, &QToolButton::clicked, this, &RecordFilterBar::reset);
    connect(m_savedMenu, &QMenu::aboutToShow, this, &RecordFilterBar::rebuildSavedMenu);
    setVisible(false);
    refresh();
}

const FieldDescriptor *RecordFilterBar::fieldOf(const QString &code) const
{
    for (const FieldDescriptor &field : m_fields)
        if (field.code == code)
            return &field;
    return nullptr;
}

bool RecordFilterBar::fits(const FilterCondition &condition) const
{
    if (!fieldOf(condition.field) || !condition.isComplete())
        return false;
    const FilterChoice own{condition.op, condition.period, QString()};
    for (const FilterChoice &choice : FilterCondition::choicesFor(*fieldOf(condition.field)))
        if (choice == own)
            return true;
    return false;
}

void RecordFilterBar::setSchema(const EntitySchema &schema)
{
    m_schema = schema;
    m_fields = FilterConditionEditor::filterableFields(schema);
    const qsizetype before = m_conditions.size();
    m_conditions.removeIf([this](const FilterCondition &condition) { return !fits(condition); });
    refresh();
    if (m_conditions.size() != before)
        emit conditionsChanged();
}

void RecordFilterBar::setContext(const FieldEditorContext &context)
{
    m_context = context;
    refresh();
}

void RecordFilterBar::setCurrentUserId(const QString &id)
{
    m_userId = id;
    refresh();
}

void RecordFilterBar::setStorageKey(const QString &key)
{
    m_storageKey = key;
    refresh();
}

bool RecordFilterBar::addCondition(const FilterCondition &condition)
{
    if (!fits(condition))
        return false;
    m_conditions.append(condition);
    refresh();
    emit conditionsChanged();
    return true;
}

void RecordFilterBar::setConditions(const QVector<FilterCondition> &conditions)
{
    QVector<FilterCondition> next;
    for (const FilterCondition &condition : conditions)
        if (fits(condition))
            next.append(condition);
    if (next == m_conditions)
        return;
    m_conditions = next;
    refresh();
    emit conditionsChanged();
}

void RecordFilterBar::removeCondition(int index)
{
    if (index < 0 || index >= m_conditions.size())
        return;
    m_conditions.removeAt(index);
    refresh();
    emit conditionsChanged();
}

void RecordFilterBar::reset()
{
    if (m_conditions.isEmpty())
        return;
    m_conditions.clear();
    refresh();
    emit conditionsChanged();
}

void RecordFilterBar::openEditor(int index)
{
    if (m_fields.isEmpty())
        return;
    const bool editing = index >= 0 && index < m_conditions.size();
    FilterConditionDialog dialog(m_fields, m_context, m_factory, m_userId,
                                 editing ? QStringLiteral("Изменить фильтр") : QStringLiteral("Добавить фильтр"), this);
    if (editing)
        dialog.editor()->setCondition(m_conditions.at(index));
    if (dialog.exec() != QDialog::Accepted)
        return;
    const FilterCondition made = dialog.condition();
    if (!editing) {
        addCondition(made);
        return;
    }
    if (!fits(made) || made == m_conditions.at(index))
        return;
    m_conditions[index] = made;
    refresh();
    emit conditionsChanged();
}

void RecordFilterBar::refresh()
{
    for (FilterChip *chip : std::as_const(m_chips)) {
        chip->hide();
        m_chipsLayout->removeWidget(chip);
        chip->deleteLater();
    }
    m_chips.clear();
    for (int i = 0; i < m_conditions.size(); ++i) {
        const FieldDescriptor *field = fieldOf(m_conditions.at(i).field);
        if (!field)
            continue;
        auto *chip = new FilterChip(filterConditionText(m_conditions.at(i), *field, m_context.culture, m_userId), this);
        connect(chip, &FilterChip::editRequested, this, [this, i] { openEditor(i); });
        connect(chip, &FilterChip::removeRequested, this, [this, i] { removeCondition(i); });
        m_chipsLayout->addWidget(chip);
        m_chips.append(chip);
    }
    m_reset->setVisible(!m_conditions.isEmpty());
    m_saved->setEnabled(!m_storageKey.isEmpty());
    // A list with nothing to filter by shows no filter controls at all; once the controls sit in the
    // list's toolbar this row is only for the chips.
    m_controls->setVisible(!m_fields.isEmpty());
    setVisible(!m_fields.isEmpty() && (!m_controlsTaken || !m_conditions.isEmpty()));
}

QWidget *RecordFilterBar::takeControls()
{
    layout()->removeWidget(m_controls);
    m_controlsTaken = true;
    refresh();
    return m_controls;
}

QStringList RecordFilterBar::savedNames() const { return SavedFilterStore(m_storageKey).names(); }

bool RecordFilterBar::saveCurrent(const QString &name) { return SavedFilterStore(m_storageKey).save(name, m_conditions); }

bool RecordFilterBar::applySaved(const QString &name)
{
    const SavedFilter set = SavedFilterStore(m_storageKey).find(name);
    if (set.name.isEmpty())
        return false;
    setConditions(set.conditions);
    return true;
}

bool RecordFilterBar::renameSaved(const QString &name, const QString &newName)
{
    return SavedFilterStore(m_storageKey).rename(name, newName);
}

bool RecordFilterBar::deleteSaved(const QString &name) { return SavedFilterStore(m_storageKey).remove(name); }

void RecordFilterBar::rebuildSavedMenu()
{
    // clear() deletes the actions but not the submenu objects: drop the previous ones.
    qDeleteAll(m_savedMenu->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly));
    m_savedMenu->clear();
    const QStringList names = savedNames();
    for (const QString &name : names) {
        QAction *apply = m_savedMenu->addAction(name);
        connect(apply, &QAction::triggered, this, [this, name] { applySaved(name); });
    }
    if (names.isEmpty())
        m_savedMenu->addAction(QStringLiteral("Нет сохранённых наборов"))->setEnabled(false);
    m_savedMenu->addSeparator();
    QAction *save = m_savedMenu->addAction(QStringLiteral("Сохранить текущие…"));
    save->setEnabled(!m_conditions.isEmpty());
    connect(save, &QAction::triggered, this, &RecordFilterBar::promptSave);
    QMenu *rename = m_savedMenu->addMenu(QStringLiteral("Переименовать"));
    QMenu *remove = m_savedMenu->addMenu(QStringLiteral("Удалить"));
    rename->setEnabled(!names.isEmpty());
    remove->setEnabled(!names.isEmpty());
    for (const QString &name : names) {
        connect(rename->addAction(name), &QAction::triggered, this, [this, name] { promptRename(name); });
        connect(remove->addAction(name), &QAction::triggered, this, [this, name] { deleteSaved(name); });
    }
}

void RecordFilterBar::promptSave()
{
    openTextPrompt(this, {QStringLiteral("Сохранить фильтры"), QStringLiteral("Название набора"),
                          QStringLiteral("Сохранить"), QStringLiteral("saveFiltersDialog")},
                   {}, nullptr, this, [this](const QString &name) { saveCurrent(name); });
}

void RecordFilterBar::promptRename(const QString &name)
{
    openTextPrompt(this, {QStringLiteral("Переименовать набор"), QStringLiteral("Новое название"),
                          QStringLiteral("Переименовать"), QStringLiteral("renameFiltersDialog")},
                   name, nullptr, this, [this, name](const QString &next) { renameSaved(name, next); });
}

} // namespace bx::ui
