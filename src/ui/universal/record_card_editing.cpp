#include "ui/universal/record_card.h"

#include "ui/loading_indicator.h"
#include "ui/theme.h"
#include "ui/universal/field_editor.h"
#include "ui/universal/field_error_text.h"

#include <QAction>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>

namespace bx::ui {

namespace {

bool hasErrorFor(const QVector<FieldError> &errors, const QString &field)
{
    for (const FieldError &error : errors)
        if (error.field == field)
            return true;
    return false;
}

bool optioned(FieldType type)
{
    return type == FieldType::Enumeration || type == FieldType::Status || type == FieldType::Category;
}

// The options the portal marks as default, as the value of a new record.
FieldValue defaultOptions(const FieldDescriptor &field)
{
    if (!optioned(field.type))
        return FieldValue();
    QVector<FieldReference> chosen;
    for (const FieldOption &option : field.options)
        if (option.isDefault)
            chosen.append({option.id, option.title});
    if (chosen.isEmpty())
        return FieldValue();
    if (field.multiple)
        return FieldValue::references(field.type, chosen);
    return FieldValue::reference(field.type, chosen.first());
}

} // namespace

void RecordCard::setEditorFactory(const FieldEditorFactory &factory)
{
    m_factory = factory;
    if (m_editing)
        rebuild();
}

void RecordCard::setEntitySearch(EntitySearch *search)
{
    m_search = search;
    if (m_editing)
        rebuild();
}

FieldEditorContext RecordCard::editorContext() const { return {m_culture, m_avatars, m_search}; }

bool RecordCard::hasUnsavedChanges() const
{
    if (!m_editing)
        return false;
    for (auto it = m_drafts.cbegin(); it != m_drafts.cend(); ++it)
        if (!FieldValue::sameState(it.value(), m_editBase.value(it.key())))
            return true;
    for (const FieldEditor *editor : m_editors)
        if (!editor->isReadOnly() && editor->isEdited()
            && !FieldValue::sameState(editor->value(), m_editBase.value(editor->field().code)))
            return true;
    return false;
}

void RecordCard::beginEdit()
{
    if (m_editing || !m_hasRecord || !m_hasSchema || !m_record.rights.update)
        return;
    m_editing = true;
    m_creating = false;
    m_conflict = false;
    m_rebaseAll = false;
    m_editBase = m_record;
    m_drafts.clear();
    m_errors.clear();
    m_formNote.clear();
    rebuild();
    focusEditor(QString());
    emit editingChanged();
}

void RecordCard::beginCreate(const Record &defaults)
{
    if (!m_source)
        return;
    m_createDefaults = defaults;
    if (!m_hasSchema) {
        endEdit();
        m_createPending = true;
        if (!m_schemaRequest)
            m_schemaRequest = m_source->requestSchema();
        setState(State::Loading);
        return;
    }
    startCreate();
}

void RecordCard::startCreate()
{
    m_createPending = false;
    if (!m_creating)
        m_beforeCreate = m_id;
    endEdit();
    if (m_source && m_recordRequest)
        m_source->cancel(m_recordRequest);
    m_recordRequest = 0;
    for (Mounted &mounted : m_extensions)
        mounted.extension->clear();
    m_id.clear();
    m_collapsed.clear();
    // No record yet: the user may fill every field the schema lets the client write.
    m_record = Record{};
    m_record.rights.read = true;
    m_record.rights.update = true;
    m_hasRecord = true;
    m_editBase = m_record;
    m_drafts = m_createDefaults.values();
    for (const FieldDescriptor &field : m_schema.fields)
        if (!m_drafts.contains(field.code))
            if (const FieldValue preset = defaultOptions(field); !preset.isEmpty())
                m_drafts.insert(field.code, preset);
    m_editing = true;
    m_creating = true;
    rebuild();
    setState(State::Ready);
    focusEditor(QString());
    emit editingChanged();
}

void RecordCard::save()
{
    if (!m_editing || m_saveRequest || m_rebaseAll || !m_source)
        return;
    captureDrafts();
    QVector<FieldError> errors;
    Record after = m_editBase;
    for (auto it = m_editors.cbegin(); it != m_editors.cend(); ++it) {
        const FieldEditor *editor = it.value();
        const FieldDescriptor *field = m_schema.field(it.key());
        if (!field || editor->isReadOnly())
            continue;
        if (const QString input = editor->inputError(); !input.isEmpty()) {
            errors.append({it.key(), FieldErrorKind::Format, input});
            continue;
        }
        const FieldValue value = editor->value();
        if (!after.set(*field, value))
            errors.append({it.key(), value.check(*field), QString()});
    }
    const RecordPatch patch = RecordPatch::between(m_editBase, after);
    for (const FieldError &error : patch.validate(m_schema, m_editBase.rights, m_creating, m_editBase))
        if (!hasErrorFor(errors, error.field))
            errors.append(error);
    m_formNote.clear();
    m_conflict = false;
    m_errors = errors;
    if (!errors.isEmpty()) {
        applyErrors();
        focusFirstError();
        return;
    }
    if (!m_creating && !patch.hasChanges()) {
        endEdit();
        rebuild();
        return;
    }
    applyErrors();
    m_saveRequest = m_source->save(m_creating ? QString() : m_id, patch);
    refreshFormMessage();
    refreshEditControls();
}

void RecordCard::saveRejected(quint64 request, const QString &id, const QVector<FieldError> &errors)
{
    Q_UNUSED(id);
    if (request == 0 || request != m_saveRequest)
        return;
    m_saveRequest = 0;
    m_errors = errors;
    m_conflict = false;
    for (const FieldError &error : errors)
        m_conflict = m_conflict || error.kind == FieldErrorKind::Conflict;
    if (m_errors.isEmpty())
        m_formNote = QStringLiteral("Портал не принял изменения");
    applyErrors();
    refreshEditControls();
    if (m_conflict)
        m_refresh->setFocus();
    else
        focusFirstError();
}

void RecordCard::cancelEdit()
{
    if (!m_editing)
        return;
    const bool creating = m_creating;
    endEdit();
    if (!creating) {
        rebuild();
        if (m_edit->isVisible())
            m_edit->setFocus();
        return;
    }
    const QString previous = m_beforeCreate;
    m_beforeCreate.clear();
    if (!previous.isEmpty()) {
        open(previous);
        return;
    }
    m_id.clear();
    dropRecord();
    setState(State::Idle);
}

void RecordCard::refreshEdit()
{
    if (!m_editing || m_creating || m_saveRequest || m_id.isEmpty())
        return;
    m_rebaseAll = true;
    requestRecord();
    refreshFormMessage();
    refreshEditControls();
}

void RecordCard::endEdit()
{
    if (m_saveRequest && m_source)
        m_source->cancel(m_saveRequest);
    m_saveRequest = 0;
    const bool was = m_editing;
    m_editing = false;
    m_creating = false;
    m_conflict = false;
    m_rebaseAll = false;
    m_drafts.clear();
    m_errors.clear();
    m_formNote.clear();
    m_editBase = Record{};
    // The editors stay on screen until the next rebuild but are no longer read.
    m_editors.clear();
    m_errorLabels.clear();
    refreshFormMessage();
    refreshEditControls();
    if (was)
        emit editingChanged();
}

bool RecordCard::editableNow(const FieldDescriptor &field) const
{
    if (!field.editable())
        return false;
    if (m_creating)
        return true;
    return !field.immutable && m_editBase.rights.canEdit(field.code);
}

FieldValue RecordCard::editValue(const QString &code) const
{
    if (const auto it = m_drafts.constFind(code); it != m_drafts.cend())
        return *it;
    if (m_editBase.has(code))
        return m_editBase.value(code);
    const FieldDescriptor *field = m_schema.field(code);
    return field ? FieldValue::empty(field->type, field->multiple) : FieldValue();
}

bool RecordCard::requiredNow(const FieldDescriptor &field) const
{
    if (field.isRequired(m_creating))
        return true;
    for (const FieldRequirementRule &rule : m_schema.requirementRules) {
        if (rule.field != field.code)
            continue;
        for (const QString &id : editValue(rule.whenField).ids())
            if (rule.whenValues.contains(id))
                return true;
    }
    return false;
}

void RecordCard::captureDrafts()
{
    for (auto it = m_editors.cbegin(); it != m_editors.cend(); ++it)
        if (!it.value()->isReadOnly() && it.value()->isEdited())
            m_drafts.insert(it.key(), it.value()->value());
}

Record RecordCard::rebased(const Record &fresh) const
{
    Record base = fresh;
    for (auto it = m_drafts.cbegin(); it != m_drafts.cend(); ++it) {
        const FieldDescriptor *field = m_schema.field(it.key());
        if (!field)
            continue;
        // A field the user changed keeps expecting the value they started from: if the portal
        // changed it too, the save is refused as a conflict instead of overwriting it.
        base.remove(it.key());
        if (m_editBase.has(it.key()))
            base.set(*field, m_editBase.value(it.key()));
    }
    return base;
}

QVector<CardSection> RecordCard::shownSections() const
{
    QVector<CardSection> sections = m_layout.sections;
    if (!m_editing)
        return sections;
    // The title lives in the header while viewing; the form needs its editor.
    const FieldDescriptor *title = m_schema.field(m_schema.titleField);
    if (!title || !m_layout.sectionOf(title->code).isEmpty() || !editableNow(*title))
        return sections;
    if (sections.isEmpty())
        sections.append(CardSection{CardLayout::mainSectionId(), QStringLiteral("Основное")});
    sections.first().fields.prepend(title->code);
    return sections;
}

QWidget *RecordCard::buildEditorRow(const FieldDescriptor &field, QWidget *parent)
{
    const QString code = field.code;
    auto *row = new QWidget(parent);
    row->setObjectName(QStringLiteral("cardField_") + code);
    auto *layout = new QVBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    const bool required = requiredNow(field);
    QString caption = field.displayTitle();
    if (required)
        caption += QStringLiteral(" *");
    auto *title = new QLabel(caption, row);
    title->setObjectName(QStringLiteral("cardFieldTitle"));
    title->setTextFormat(Qt::PlainText);
    title->setStyleSheet(theme::expand(QStringLiteral("color: @muted@; font-size: 13px;")));
    FieldEditor *editor = m_factory.create(field, editorContext(), row);
    editor->setValue(editValue(code));
    if (QWidget *target = editor->focusTarget()) {
        title->setBuddy(target);
        if (required)
            target->setAccessibleDescription(QStringLiteral("Обязательное поле"));
    }
    auto *error = new QLabel(row);
    error->setObjectName(QStringLiteral("cardFieldError"));
    error->setTextFormat(Qt::PlainText);
    error->setWordWrap(true);
    error->setStyleSheet(theme::expand(QStringLiteral("color: @danger@; font-size: 12px;")));
    error->hide();
    layout->addWidget(title);
    layout->addWidget(editor);
    layout->addWidget(error);
    row->setProperty("readOnly", editor->isReadOnly());
    row->setProperty("editing", true);
    row->setProperty("required", required);
    row->setAccessibleName(field.displayTitle());
    if (editor->isReadOnly())
        row->setAccessibleDescription(QStringLiteral("Только чтение"));
    else if (required)
        row->setAccessibleDescription(QStringLiteral("Обязательное поле"));
    connect(editor, &FieldEditor::edited, this, [this, code] { forgetError(code); });
    m_editors.insert(code, editor);
    m_errorLabels.insert(code, error);
    return row;
}

void RecordCard::forgetError(const QString &code)
{
    if (!hasErrorFor(m_errors, code))
        return;
    m_errors.erase(std::remove_if(m_errors.begin(), m_errors.end(),
                                  [&code](const FieldError &error) { return error.field == code; }),
                   m_errors.end());
    applyErrors();
}

void RecordCard::applyErrors()
{
    for (auto it = m_errorLabels.cbegin(); it != m_errorLabels.cend(); ++it) {
        QStringList texts;
        for (const FieldError &error : m_errors)
            if (error.field == it.key())
                texts << fieldErrorText(error);
        texts.removeDuplicates();
        const QString text = texts.join(QStringLiteral("; "));
        QLabel *label = it.value();
        label->setText(text);
        label->setAccessibleName(text);
        label->setVisible(!text.isEmpty());
        if (QWidget *row = m_rows.value(it.key()))
            row->setProperty("invalid", !text.isEmpty());
        if (FieldEditor *editor = m_editors.value(it.key())) {
            editor->setErrorText(text);
            // The required mark comes back once the error is gone.
            if (text.isEmpty())
                if (QWidget *target = editor->focusTarget(); target && m_rows.value(it.key())
                    && m_rows.value(it.key())->property("required").toBool())
                    target->setAccessibleDescription(QStringLiteral("Обязательное поле"));
        }
    }
    refreshFormMessage();
}

void RecordCard::focusEditor(const QString &code)
{
    FieldEditor *editor = nullptr;
    if (!code.isEmpty()) {
        editor = m_editors.value(code);
    } else {
        for (const QString &shown : m_shown)
            if (FieldEditor *candidate = m_editors.value(shown); candidate && candidate->focusTarget()) {
                editor = candidate;
                break;
            }
    }
    if (!editor)
        return;
    if (QWidget *target = editor->focusTarget()) {
        m_scroll->ensureWidgetVisible(editor);
        target->setFocus(Qt::OtherFocusReason);
    }
}

void RecordCard::focusFirstError()
{
    for (const QString &code : m_shown)
        if (hasErrorFor(m_errors, code) && m_editors.contains(code)) {
            focusEditor(code);
            return;
        }
    if (m_formMessage->isVisible())
        m_formMessage->setFocus(Qt::OtherFocusReason);
}

void RecordCard::refreshFormMessage()
{
    if (!m_formMessage)
        return;
    QString text;
    bool loading = false;
    if (!m_editing) {
        text.clear();
    } else if (m_saveRequest) {
        text = QStringLiteral("Сохранение…");
        loading = true;
    } else if (m_rebaseAll) {
        text = QStringLiteral("Обновление записи…");
        loading = true;
    } else if (m_conflict) {
        text = QStringLiteral("Запись изменилась — обновите");
    } else {
        QStringList parts;
        if (!m_formNote.isEmpty())
            parts << m_formNote;
        // Errors that have no field shown in the form: the record as a whole, or a hidden field.
        for (const FieldError &error : m_errors) {
            if (m_errorLabels.contains(error.field))
                continue;
            const FieldDescriptor *field = m_schema.field(error.field);
            const QString message = fieldErrorText(error);
            parts << (field ? QStringLiteral("%1: %2").arg(field->displayTitle(), message) : message);
        }
        parts.removeDuplicates();
        text = parts.join(QLatin1Char('\n'));
    }
    m_formMessage->setText(text);
    m_formMessage->setAccessibleName(text);
    m_formMessage->setFocusPolicy(text.isEmpty() ? Qt::NoFocus : Qt::TabFocus);
    m_formMessage->setVisible(!text.isEmpty());
    setLoadingIndicator(m_formMessage, loading);
    if (m_refresh)
        m_refresh->setVisible(m_editing && m_conflict && !m_saveRequest && !m_rebaseAll);
}

void RecordCard::refreshEditControls()
{
    if (!m_save)
        return;
    const bool editing = m_editing && m_hasRecord;
    const bool busy = m_saveRequest != 0 || m_rebaseAll;
    m_save->setVisible(editing);
    m_save->setEnabled(editing && !busy);
    m_cancel->setVisible(editing);
    m_saveAction->setEnabled(editing && !busy);
    m_cancelAction->setEnabled(editing);
    if (m_refresh)
        m_refresh->setVisible(m_editing && m_conflict && !busy);
}

} // namespace bx::ui
