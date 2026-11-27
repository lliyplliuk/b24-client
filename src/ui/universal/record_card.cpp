#include "ui/universal/record_card.h"

#include "ui/loading_indicator.h"
#include "ui/theme.h"
#include "ui/universal/card_extension_registry.h"
#include "ui/universal/card_value_view.h"
#include "ui/universal/field_cell_renderer.h"
#include "ui/widget_role.h"

#include <QAction>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace bx::ui {

namespace {

QString failureText(const RecordSourceError &error)
{
    switch (error.kind) {
    case RecordSourceErrorKind::Transport: return QStringLiteral("Нет связи с порталом");
    case RecordSourceErrorKind::Forbidden: return QStringLiteral("Нет прав на просмотр записи");
    case RecordSourceErrorKind::NotFound: return QStringLiteral("Запись не найдена или удалена");
    case RecordSourceErrorKind::InvalidCursor:
    case RecordSourceErrorKind::InvalidQuery:
    case RecordSourceErrorKind::Portal: break;
    }
    return error.detail.isEmpty() ? QStringLiteral("Не удалось загрузить запись") : error.detail;
}

QString saveFailureText(const RecordSourceError &error)
{
    switch (error.kind) {
    case RecordSourceErrorKind::Transport: return QStringLiteral("Не удалось сохранить: нет связи с порталом");
    case RecordSourceErrorKind::Forbidden: return QStringLiteral("Нет прав на изменение записи");
    case RecordSourceErrorKind::NotFound: return QStringLiteral("Запись не найдена или удалена");
    case RecordSourceErrorKind::InvalidCursor:
    case RecordSourceErrorKind::InvalidQuery:
    case RecordSourceErrorKind::Portal: break;
    }
    return error.detail.isEmpty() ? QStringLiteral("Не удалось сохранить запись") : error.detail;
}

bool gone(const RecordSourceError &error)
{
    return error.kind == RecordSourceErrorKind::NotFound || error.kind == RecordSourceErrorKind::Forbidden;
}

// Drops a widget of the previous build at once from the widget tree (lookups no longer find it) and
// deletes it later, so a slot of one of its children may still be running.
void discard(QWidget *widget)
{
    widget->hide();
    widget->setParent(nullptr);
    widget->deleteLater();
}

} // namespace

RecordCard::RecordCard(RecordSource *source, QWidget *parent)
    : QWidget(parent), m_source(source), m_title(new QLabel(this)), m_keys(new QLabel(this)),
      m_edit(new QPushButton(QStringLiteral("Изменить"), this)),
      m_showEmptyBox(new QCheckBox(QStringLiteral("Показать пустые"), this)), m_header(new QWidget(this)),
      m_stateLabel(new QLabel(this)), m_retry(new QPushButton(QStringLiteral("Повторить"), this)),
      m_tabs(new QTabWidget(this)), m_scroll(new QScrollArea), m_body(new QWidget), m_bodyLayout(new QVBoxLayout(m_body))
{
    theme::setRole(this, theme::Role::Card);
    setAccessibleName(QStringLiteral("Карточка записи"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    auto *headerLayout = new QVBoxLayout(m_header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(4);
    auto *top = new QHBoxLayout;
    top->setContentsMargins(0, 0, 0, 0);
    m_title->setObjectName(QStringLiteral("recordCardTitle"));
    m_title->setTextFormat(Qt::PlainText);
    m_title->setWordWrap(true);
    m_title->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    m_title->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: 600;"));
    top->addWidget(m_title, 1);
    m_showEmptyBox->setAccessibleName(QStringLiteral("Показать пустые поля"));
    top->addWidget(m_showEmptyBox, 0, Qt::AlignTop);
    m_edit->setAccessibleName(QStringLiteral("Изменить запись"));
    m_edit->setAutoDefault(false);
    top->addWidget(m_edit, 0, Qt::AlignTop);
    m_cancel = new QPushButton(QStringLiteral("Отмена"), this);
    m_cancel->setAccessibleName(QStringLiteral("Отменить изменения записи"));
    m_cancel->setAutoDefault(false);
    m_cancel->hide();
    top->addWidget(m_cancel, 0, Qt::AlignTop);
    m_save = new QPushButton(QStringLiteral("Сохранить"), this);
    m_save->setObjectName(QStringLiteral("primary"));
    m_save->setAccessibleName(QStringLiteral("Сохранить запись"));
    m_save->setToolTip(QStringLiteral("Сохранить (Ctrl+S)"));
    m_save->setAutoDefault(false);
    m_save->hide();
    top->addWidget(m_save, 0, Qt::AlignTop);
    headerLayout->addLayout(top);
    m_keys->setObjectName(QStringLiteral("recordCardKeys"));
    m_keys->setTextFormat(Qt::PlainText);
    m_keys->setWordWrap(true);
    m_keys->setStyleSheet(theme::expand(QStringLiteral("color: @muted@;")));
    headerLayout->addWidget(m_keys);
    auto *message = new QHBoxLayout;
    message->setContentsMargins(0, 0, 0, 0);
    m_formMessage = new QLabel(this);
    m_formMessage->setObjectName(QStringLiteral("recordCardFormMessage"));
    m_formMessage->setTextFormat(Qt::PlainText);
    m_formMessage->setWordWrap(true);
    m_formMessage->setStyleSheet(theme::expand(QStringLiteral("color: @danger@;")));
    m_formMessage->hide();
    message->addWidget(m_formMessage, 1);
    m_refresh = new QPushButton(QStringLiteral("Обновить"), this);
    m_refresh->setAccessibleName(QStringLiteral("Обновить запись с портала"));
    m_refresh->setAutoDefault(false);
    m_refresh->hide();
    message->addWidget(m_refresh, 0, Qt::AlignTop);
    headerLayout->addLayout(message);
    layout->addWidget(m_header);

    auto *status = new QHBoxLayout;
    status->setContentsMargins(0, 0, 0, 0);
    theme::setRole(m_stateLabel, theme::Role::EmptyState);
    m_stateLabel->setAlignment(Qt::AlignCenter);
    m_stateLabel->setWordWrap(true);
    status->addWidget(m_stateLabel, 1);
    m_retry->setAccessibleName(QStringLiteral("Повторить загрузку записи"));
    status->addWidget(m_retry);
    layout->addLayout(status);

    m_bodyLayout->setContentsMargins(0, 0, 0, 0);
    m_bodyLayout->setSpacing(12);
    m_scroll->setWidget(m_body);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setAccessibleName(QStringLiteral("Поля записи"));
    m_tabs->setTabBarAutoHide(true);
    m_tabs->setDocumentMode(true);
    m_tabs->addTab(m_scroll, QStringLiteral("Поля"));
    layout->addWidget(m_tabs, 1);

    auto *refresh = new QAction(this);
    refresh->setShortcut(QKeySequence::Refresh);
    refresh->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(refresh, &QAction::triggered, this, &RecordCard::reload);
    addAction(refresh);
    m_saveAction = new QAction(this);
    m_saveAction->setShortcut(QKeySequence::Save);
    m_saveAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    m_saveAction->setEnabled(false);
    connect(m_saveAction, &QAction::triggered, this, &RecordCard::save);
    addAction(m_saveAction);
    m_cancelAction = new QAction(this);
    m_cancelAction->setShortcut(QKeySequence(Qt::Key_Escape));
    m_cancelAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    m_cancelAction->setEnabled(false);
    connect(m_cancelAction, &QAction::triggered, this, [this] {
        // Esc never throws away what the user typed: with changes it only moves to «Отмена».
        if (hasUnsavedChanges())
            m_cancel->setFocus();
        else
            cancelEdit();
    });
    addAction(m_cancelAction);

    connect(m_edit, &QPushButton::clicked, this, [this] {
        if (!m_hasRecord)
            return;
        emit editRequested(m_id);
        beginEdit();
    });
    connect(m_save, &QPushButton::clicked, this, &RecordCard::save);
    connect(m_cancel, &QPushButton::clicked, this, &RecordCard::cancelEdit);
    connect(m_refresh, &QPushButton::clicked, this, &RecordCard::refreshEdit);
    connect(m_showEmptyBox, &QCheckBox::toggled, this, &RecordCard::setShowEmpty);
    connect(m_retry, &QPushButton::clicked, this, &RecordCard::retry);

    if (source) {
        connect(source, &RecordSource::schemaLoaded, this, &RecordCard::schemaLoaded);
        connect(source, &RecordSource::recordLoaded, this, &RecordCard::recordLoaded);
        connect(source, &RecordSource::recordSaved, this, &RecordCard::recordSaved);
        connect(source, &RecordSource::saveRejected, this, &RecordCard::saveRejected);
        connect(source, &RecordSource::recordRemoved, this, &RecordCard::recordRemoved);
        connect(source, &RecordSource::recordChanged, this, &RecordCard::recordChanged);
        connect(source, &RecordSource::failed, this, &RecordCard::requestFailed);
    }

    rebuild();
    setState(State::Idle);
}

RecordCard::~RecordCard() { unmountExtensions(); }

void RecordCard::setCulture(const FieldCellCulture &culture)
{
    m_culture = culture;
    rebuild();
}

void RecordCard::setAvatarSource(RequisiteAvatarSource source)
{
    m_avatars = std::move(source);
    rebuild();
}

void RecordCard::setExtensionRegistry(const CardExtensionRegistry *registry)
{
    if (registry == m_registry)
        return;
    unmountExtensions();
    m_registry = registry;
    mountExtensions();
    rebuild();
}

void RecordCard::setCardLayout(const CardLayout &layout)
{
    m_customLayout = layout;
    refreshLayout();
    rebuild();
}

void RecordCard::clearCardLayout()
{
    m_customLayout.reset();
    refreshLayout();
    rebuild();
}

void RecordCard::setKeyFields(const QStringList &codes)
{
    m_keyFields = codes;
    rebuildHeader();
}

QStringList RecordCard::keyFields() const
{
    if (m_keyFields)
        return *m_keyFields;
    QStringList codes;
    for (const FieldDescriptor &field : m_schema.fields)
        if (field.type == FieldType::Status)
            codes << field.code;
    return codes;
}

void RecordCard::setShowEmpty(bool show)
{
    if (m_showEmpty == show)
        return;
    m_showEmpty = show;
    {
        const QSignalBlocker blocker(m_showEmptyBox);
        m_showEmptyBox->setChecked(show);
    }
    rebuild();
}

void RecordCard::open(const QString &id)
{
    endEdit();
    m_createPending = false;
    m_beforeCreate.clear();
    if (m_source && m_recordRequest)
        m_source->cancel(m_recordRequest);
    m_recordRequest = 0;
    for (Mounted &mounted : m_extensions)
        mounted.extension->clear();
    m_id = id;
    m_collapsed.clear();
    dropRecord();
    if (!m_source || id.isEmpty()) {
        setState(State::Idle);
        return;
    }
    if (!m_hasSchema) {
        if (!m_schemaRequest)
            m_schemaRequest = m_source->requestSchema();
    } else {
        requestRecord();
    }
    setState(State::Loading);
}

void RecordCard::retry()
{
    if (!m_source)
        return;
    if (!m_hasSchema) {
        if (!m_schemaRequest)
            m_schemaRequest = m_source->requestSchema();
    } else if (!m_id.isEmpty()) {
        requestRecord();
    } else {
        return;
    }
    setState(State::Loading);
}

void RecordCard::reload()
{
    if (m_state == State::Failed || !m_hasSchema)
        retry();
    else if (!m_id.isEmpty())
        requestRecord();
}

void RecordCard::reset()
{
    endEdit();
    m_createPending = false;
    m_beforeCreate.clear();
    if (m_source)
        m_source->reset();
    m_schemaRequest = 0;
    m_recordRequest = 0;
    m_saveRequest = 0;
    unmountExtensions();
    m_schema = EntitySchema{};
    m_hasSchema = false;
    m_layout = CardLayout{};
    m_id.clear();
    m_collapsed.clear();
    dropRecord();
    setState(State::Idle);
}

void RecordCard::requestRecord()
{
    if (!m_source || m_id.isEmpty())
        return;
    if (m_recordRequest)
        m_source->cancel(m_recordRequest);
    m_recordRequest = m_source->requestRecord(m_id);
}

void RecordCard::schemaLoaded(quint64 request, const EntitySchema &schema)
{
    if (request == 0 || request != m_schemaRequest)
        return;
    m_schemaRequest = 0;
    m_schema = schema;
    m_hasSchema = true;
    refreshLayout();
    mountExtensions();
    if (m_createPending)
        startCreate();
    else if (!m_id.isEmpty())
        requestRecord();
}

void RecordCard::recordLoaded(quint64 request, const Record &record)
{
    if (request == 0 || request != m_recordRequest || record.id != m_id)
        return;
    m_recordRequest = 0;
    apply(record);
}

void RecordCard::recordSaved(quint64 request, const QString &id, const Record &record)
{
    Q_UNUSED(id);
    if (request != 0 && request == m_saveRequest) {
        m_saveRequest = 0;
        const bool created = m_creating;
        endEdit();
        m_beforeCreate.clear();
        m_id = record.id;
        if (m_source && m_recordRequest)
            m_source->cancel(m_recordRequest);
        m_recordRequest = 0;
        apply(record);
        if (created)
            emit recordCreated(record.id);
        return;
    }
    // A save from any view of this source (the form of У1.4) carries the stored record: it is newer
    // than a read still on its way, which is dropped.
    if (!m_hasSchema || m_id.isEmpty() || record.id != m_id)
        return;
    if (m_source && m_recordRequest)
        m_source->cancel(m_recordRequest);
    m_recordRequest = 0;
    apply(record);
}

void RecordCard::recordRemoved(quint64 request, const QString &id)
{
    Q_UNUSED(request);
    if (id.isEmpty() || id != m_id)
        return;
    if (m_source && m_recordRequest)
        m_source->cancel(m_recordRequest);
    m_recordRequest = 0;
    endEdit();
    for (Mounted &mounted : m_extensions)
        mounted.extension->clear();
    dropRecord();
    setState(State::Failed, QStringLiteral("Запись удалена"));
}

void RecordCard::recordChanged(const QString &id)
{
    if (id.isEmpty() || id != m_id || !m_hasSchema)
        return;
    requestRecord();
}

void RecordCard::requestFailed(const RecordSourceError &error)
{
    if (error.request == 0)
        return;
    if (error.request == m_saveRequest) {
        m_saveRequest = 0;
        m_formNote = saveFailureText(error);
        refreshFormMessage();
        refreshEditControls();
        return;
    }
    if (error.request == m_schemaRequest)
        m_schemaRequest = 0;
    else if (error.request == m_recordRequest)
        m_recordRequest = 0;
    else
        return;
    if (m_rebaseAll) {
        // «Обновить» failed: the edit stays on its base; the conflict is still there.
        m_rebaseAll = false;
        refreshFormMessage();
        refreshEditControls();
    }
    if (gone(error) && m_hasRecord) {
        endEdit();
        for (Mounted &mounted : m_extensions)
            mounted.extension->clear();
        dropRecord();
    }
    setState(State::Failed, failureText(error));
}

void RecordCard::apply(const Record &record)
{
    if (!record.rights.read) {
        endEdit();
        dropRecord();
        setState(State::Failed, QStringLiteral("Нет прав на просмотр записи"));
        return;
    }
    if (m_editing && !m_creating) {
        if (!record.rights.update) {
            endEdit();
        } else {
            // Keep what the user typed: only the fields they did not touch follow the portal.
            captureDrafts();
            // The drafts are taken: the rebuild below must not take the old editors again.
            m_editors.clear();
            if (m_rebaseAll) {
                for (const FieldError &error : m_errors)
                    if (error.kind == FieldErrorKind::Conflict)
                        m_drafts.remove(error.field);
                m_editBase = record;
                m_rebaseAll = false;
                m_conflict = false;
                m_errors.clear();
                m_formNote = QStringLiteral("Запись обновлена с портала: проверьте поля и сохраните снова");
            } else {
                m_editBase = rebased(record);
            }
        }
    }
    m_record = record;
    m_hasRecord = true;
    rebuild();
    for (Mounted &mounted : m_extensions)
        mounted.extension->setRecord(m_schema, m_record);
    setState(State::Ready);
}

void RecordCard::dropRecord()
{
    m_hasRecord = false;
    m_record = Record{};
    rebuild();
}

void RecordCard::setState(State state, const QString &error)
{
    m_state = state;
    m_error = state == State::Failed ? error : QString();
    QString text;
    bool loading = false;
    switch (state) {
    case State::Idle:
    case State::Ready: break;
    case State::Loading:
        text = QStringLiteral("Загрузка…");
        loading = true;
        break;
    case State::Failed: text = m_error; break;
    }
    m_stateLabel->setText(text);
    m_stateLabel->setAccessibleName(text);
    m_stateLabel->setVisible(!text.isEmpty());
    setLoadingIndicator(m_stateLabel, loading);
    m_retry->setVisible(state == State::Failed);
    m_header->setVisible(m_hasRecord);
    m_tabs->setVisible(m_hasRecord);
    emit stateChanged();
}

void RecordCard::refreshLayout()
{
    if (!m_hasSchema) {
        m_layout = CardLayout{};
        return;
    }
    const CardLayout base = m_customLayout ? *m_customLayout : CardLayout::fromSchema(m_schema);
    m_layout = base.resolved(m_schema);
}

void RecordCard::mountExtensions()
{
    if (!m_registry || !m_hasSchema || !m_extensions.empty())
        return;
    std::vector<std::unique_ptr<CardExtension>> made = m_registry->create(m_schema.entity);
    for (std::unique_ptr<CardExtension> &extension : made) {
        Mounted mounted;
        const QString title = extension->title();
        if (extension->placement() == CardExtension::Placement::Tab) {
            mounted.widget = extension->createWidget(m_tabs);
            if (mounted.widget) {
                const int index = m_tabs->addTab(mounted.widget, title);
                m_tabs->setTabVisible(index, m_hasRecord);
            }
        } else {
            auto *box = new QWidget(m_body);
            box->setObjectName(QStringLiteral("cardExtension"));
            box->setAccessibleName(title);
            auto *boxLayout = new QVBoxLayout(box);
            boxLayout->setContentsMargins(0, 0, 0, 0);
            boxLayout->setSpacing(6);
            auto *caption = new QLabel(title, box);
            caption->setTextFormat(Qt::PlainText);
            caption->setStyleSheet(QStringLiteral("font-weight: 600;"));
            boxLayout->addWidget(caption);
            mounted.widget = extension->createWidget(box);
            if (mounted.widget)
                boxLayout->addWidget(mounted.widget);
            box->hide();
            mounted.box = box;
        }
        mounted.extension = std::move(extension);
        if (m_hasRecord)
            mounted.extension->setRecord(m_schema, m_record);
        m_extensions.push_back(std::move(mounted));
    }
}

void RecordCard::unmountExtensions()
{
    for (Mounted &mounted : m_extensions) {
        if (mounted.box) {
            m_bodyLayout->removeWidget(mounted.box);
            delete mounted.box.data();
        } else if (mounted.widget) {
            const int index = m_tabs->indexOf(mounted.widget);
            if (index >= 0)
                m_tabs->removeTab(index);
            delete mounted.widget.data();
        }
    }
    m_extensions.clear();
}

bool RecordCard::isExtensionBox(QWidget *widget) const
{
    for (const Mounted &mounted : m_extensions)
        if (mounted.box == widget)
            return true;
    return false;
}

void RecordCard::rebuild()
{
    if (m_editing)
        captureDrafts();
    m_editors.clear();
    m_errorLabels.clear();
    m_rows.clear();
    m_sections.clear();
    m_toggles.clear();
    m_shown.clear();
    while (QLayoutItem *item = m_bodyLayout->takeAt(0)) {
        if (QWidget *widget = item->widget(); widget && !isExtensionBox(widget))
            discard(widget);
        delete item;
    }
    rebuildHeader();
    for (const Mounted &mounted : m_extensions) {
        if (mounted.box) {
            mounted.box->hide();
        } else if (mounted.widget) {
            if (const int index = m_tabs->indexOf(mounted.widget); index >= 0)
                m_tabs->setTabVisible(index, m_hasRecord && !m_creating);
        }
    }
    if (!m_hasRecord)
        return;

    QHash<QString, QVector<QWidget *>> anchored;
    QVector<QWidget *> trailing;
    for (const Mounted &mounted : m_extensions) {
        // A record being created has nothing for an extension to show yet.
        if (!mounted.box || m_creating)
            continue;
        const QString anchor = mounted.extension->anchorSection();
        if (!anchor.isEmpty() && m_layout.section(anchor))
            anchored[anchor].append(mounted.box);
        else
            trailing.append(mounted.box);
    }
    for (const CardSection &section : shownSections()) {
        if (QWidget *box = buildSection(section)) {
            m_bodyLayout->addWidget(box);
            m_sections.insert(section.id, box);
        }
        for (QWidget *block : anchored.value(section.id)) {
            m_bodyLayout->addWidget(block);
            block->show();
        }
    }
    for (QWidget *block : trailing) {
        m_bodyLayout->addWidget(block);
        block->show();
    }
    if (m_shown.isEmpty()) {
        auto *none = new QLabel(m_showEmpty ? QStringLiteral("Полей нет") : QStringLiteral("Нет заполненных полей"), m_body);
        none->setObjectName(QStringLiteral("cardNoFields"));
        theme::setRole(none, theme::Role::EmptyState);
        none->setAccessibleName(none->text());
        m_bodyLayout->insertWidget(0, none);
    }
    m_bodyLayout->addStretch(1);
    if (m_editing)
        applyErrors();
}

void RecordCard::rebuildHeader()
{
    if (!m_hasRecord) {
        m_title->clear();
        m_title->setAccessibleName(QString());
        m_keys->clear();
        m_keys->hide();
        m_edit->hide();
        refreshEditControls();
        return;
    }
    QString title;
    if (const FieldDescriptor *field = m_schema.field(m_schema.titleField); field && m_record.rights.canView(field->code))
        title = FieldCellRenderer::text(*field, m_record.value(field->code), m_culture);
    if (m_creating)
        title = QStringLiteral("Новая запись");
    else if (title.isEmpty())
        title = m_record.id.isEmpty() ? QStringLiteral("Без названия") : QStringLiteral("Запись %1").arg(m_record.id);
    m_title->setText(title);
    m_title->setAccessibleName(title);

    QStringList keys;
    for (const QString &code : keyFields()) {
        const FieldDescriptor *field = m_schema.field(code);
        if (!field || code == m_schema.titleField || !m_record.rights.canView(code))
            continue;
        const QString text = FieldCellRenderer::text(*field, m_record.value(code), m_culture);
        if (!text.isEmpty())
            keys << QStringLiteral("%1: %2").arg(field->displayTitle(), text);
    }
    const QString line = keys.join(QStringLiteral(" · "));
    m_keys->setText(line);
    m_keys->setAccessibleName(line);
    m_keys->setVisible(!line.isEmpty() && !m_creating);
    m_edit->setVisible(m_record.rights.update && !m_editing);
    refreshEditControls();
}

QWidget *RecordCard::buildSection(const CardSection &section)
{
    auto *box = new QWidget(m_body);
    box->setObjectName(QStringLiteral("cardSection_") + section.id);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    const QString title = section.title.isEmpty() ? QStringLiteral("Раздел") : section.title;
    auto *toggle = new QToolButton(box);
    toggle->setObjectName(QStringLiteral("cardSectionToggle"));
    toggle->setText(title);
    toggle->setCheckable(true);
    toggle->setAutoRaise(true);
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setFocusPolicy(Qt::StrongFocus);
    toggle->setAccessibleName(QStringLiteral("Раздел «%1»").arg(title));
    auto *content = new QWidget(box);
    auto *fields = new QVBoxLayout(content);
    fields->setContentsMargins(0, 0, 0, 0);
    fields->setSpacing(10);

    int rows = 0;
    for (const QString &code : section.fields) {
        const FieldDescriptor *field = m_schema.field(code);
        if (!field || !m_record.rights.canView(code))
            continue;
        const bool editing = m_editing && editableNow(*field);
        // A field only viewed in the form (a booking without an editor) is hidden while empty, as in
        // the card.
        const bool viewedOnly = editing && FieldEditorFactory::viewOnly(*field) && !m_factory.hasCreator(field->type);
        const bool empty = editing ? editValue(code).isEmpty() : m_record.value(code).isEmpty();
        if ((!editing || viewedOnly) && empty && !m_showEmpty)
            continue;
        QWidget *row = editing ? buildEditorRow(*field, content) : buildRow(*field, content);
        fields->addWidget(row);
        m_rows.insert(code, row);
        m_shown << code;
        ++rows;
    }
    if (rows == 0) {
        delete box;
        return nullptr;
    }

    const bool collapsed = m_collapsed.value(section.id, section.collapsed);
    const auto present = [toggle, content](bool open) {
        content->setVisible(open);
        toggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
        toggle->setAccessibleDescription(open ? QStringLiteral("развёрнут") : QStringLiteral("свёрнут"));
    };
    toggle->setChecked(!collapsed);
    present(!collapsed);
    const QString id = section.id;
    connect(toggle, &QToolButton::toggled, this, [this, id, present](bool open) {
        present(open);
        m_collapsed.insert(id, !open);
    });
    layout->addWidget(toggle, 0, Qt::AlignLeft);
    layout->addWidget(content);
    m_toggles.insert(id, toggle);
    return box;
}

QWidget *RecordCard::buildRow(const FieldDescriptor &field, QWidget *parent)
{
    auto *row = new QWidget(parent);
    row->setObjectName(QStringLiteral("cardField_") + field.code);
    auto *layout = new QVBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    // In the form a field without an editor (locked, immutable after creation) is read-only too.
    const bool readOnly = !field.editable() || !m_record.rights.canEdit(field.code) || m_editing;
    QString caption = field.displayTitle();
    // Read-only is worth saying only when the user may change the record otherwise.
    if (readOnly && m_record.rights.update)
        caption += QStringLiteral(" · только чтение");
    auto *title = new QLabel(caption, row);
    title->setObjectName(QStringLiteral("cardFieldTitle"));
    title->setTextFormat(Qt::PlainText);
    title->setStyleSheet(theme::expand(QStringLiteral("color: @muted@; font-size: 13px;")));
    QWidget *value = createCardValueView(field, m_record.value(field.code), m_culture, m_avatars, row);
    routeLinks(value);
    layout->addWidget(title);
    layout->addWidget(value);
    row->setProperty("readOnly", readOnly);
    row->setAccessibleName(value->accessibleName());
    if (readOnly)
        row->setAccessibleDescription(QStringLiteral("Только чтение"));
    return row;
}

void RecordCard::routeLinks(QWidget *view)
{
    QList<QLabel *> labels = view->findChildren<QLabel *>();
    if (auto *label = qobject_cast<QLabel *>(view))
        labels.append(label);
    for (QLabel *label : labels)
        connect(label, &QLabel::linkActivated, this, [this](const QString &link) { emit linkActivated(QUrl(link)); });
}

} // namespace bx::ui
