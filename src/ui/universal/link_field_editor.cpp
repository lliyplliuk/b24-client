#include "ui/universal/link_field_editor.h"
#include "ui/glyph_button.h"

#include "core/universal/entity_search.h"
#include "core/universal/unavailable_entity_search.h"
#include "ui/task_dialog_controls.h"
#include "ui/theme.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>

namespace bx::ui {

namespace {

QString shownTitle(const EntitySearchHit &hit)
{
    const QString title = hit.title.isEmpty() ? QStringLiteral("№%1").arg(hit.id) : hit.title;
    return hit.subtitle.isEmpty() ? title : QStringLiteral("%1 · %2").arg(title, hit.subtitle);
}

} // namespace

LinkFieldEditor::LinkFieldEditor(const FieldDescriptor &field, const FieldEditorContext &context, QWidget *parent)
    : FieldEditor(field, parent), m_context(context), m_chosen(new QListWidget(this)),
      m_remove(new QPushButton(QStringLiteral("Убрать"), this)), m_query(new QLineEdit(this)),
      m_find(new QPushButton(QStringLiteral("Найти значение"), this)), m_results(new QListWidget(this)),
      m_status(new QLabel(this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    m_chosen->setObjectName(QStringLiteral("fieldLinkChosen"));
    m_chosen->setAccessibleName(QStringLiteral("%1: выбрано").arg(accessibleTitle()));
    m_chosen->installEventFilter(this);
    m_chosen->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
    auto *chosenRow = new QHBoxLayout;
    chosenRow->setContentsMargins(0, 0, 0, 0);
    chosenRow->addWidget(m_chosen, 1);
    m_remove->setAccessibleName(QStringLiteral("Убрать выбранное из поля «%1»").arg(accessibleTitle()));
    m_remove->setAutoDefault(false);
    chosenRow->addWidget(m_remove, 0, Qt::AlignTop);
    layout->addLayout(chosenRow);

    auto *searchRow = new QHBoxLayout;
    searchRow->setContentsMargins(0, 0, 0, 0);
    editor(m_query);
    m_query->setAccessibleName(QStringLiteral("Поиск · %1").arg(accessibleTitle()));
    m_query->setPlaceholderText(QStringLiteral("Название для поиска"));
    ui::enableClearButton(m_query);
    searchRow->addWidget(m_query, 1);
    m_find->setAccessibleName(QStringLiteral("Найти для поля «%1»").arg(accessibleTitle()));
    m_find->setAutoDefault(false);
    searchRow->addWidget(m_find);
    layout->addLayout(searchRow);

    m_results->setObjectName(QStringLiteral("fieldLinkResults"));
    m_results->setAccessibleName(QStringLiteral("%1: найдено").arg(accessibleTitle()));
    m_results->installEventFilter(this);
    m_results->hide();
    layout->addWidget(m_results);
    m_status->setObjectName(QStringLiteral("fieldLinkStatus"));
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    m_status->setStyleSheet(theme::expand(QStringLiteral("color: @muted@; font-size: 12px;")));
    m_status->hide();
    layout->addWidget(m_status);

    setFocusProxy(m_query);
    connect(m_query, &QLineEdit::returnPressed, this, &LinkFieldEditor::startSearch);
    connect(m_find, &QPushButton::clicked, this, &LinkFieldEditor::startSearch);
    connect(m_results, &QListWidget::itemActivated, this,
            [this](QListWidgetItem *item) { addResult(m_results->row(item)); });
    connect(m_results, &QListWidget::itemClicked, this,
            [this](QListWidgetItem *item) { addResult(m_results->row(item)); });
    connect(m_remove, &QPushButton::clicked, this, [this] { removeChosen(m_chosen->currentRow()); });
}

bool LinkFieldEditor::linkFamily() const
{
    return field().type == FieldType::EntityLink || field().type == FieldType::Client;
}

QStringList LinkFieldEditor::searchTypes(const FieldDescriptor &field)
{
    switch (field.type) {
    case FieldType::EntityLink:
    case FieldType::Client: return field.linkEntityTypes;
    case FieldType::Department: return {QStringLiteral("department")};
    case FieldType::IblockElement: return {QStringLiteral("iblock:element")};
    case FieldType::IblockSection: return {QStringLiteral("iblock:section")};
    case FieldType::HlblockElement: return {QStringLiteral("hlblock:element")};
    default: break;
    }
    return {};
}

void LinkFieldEditor::startSearch()
{
    const quint64 serial = ++m_search;
    m_hits.clear();
    m_results->clear();
    m_results->hide();
    m_status->setText(QStringLiteral("Ищем…"));
    m_status->show();
    QPointer<LinkFieldEditor> self = this;
    const auto answer = [self, serial](const QVector<EntitySearchHit> &hits, const QString &error) {
        if (self && serial == self->m_search)
            self->showResults(hits, error);
    };
    if (m_context.search) {
        m_context.search->search(searchTypes(field()), m_query->text().trimmed(), answer);
    } else {
        UnavailableEntitySearch stub;
        stub.search(searchTypes(field()), m_query->text().trimmed(), answer);
    }
}

void LinkFieldEditor::showResults(const QVector<EntitySearchHit> &hits, const QString &error)
{
    const QStringList types = searchTypes(field());
    m_hits.clear();
    for (const EntitySearchHit &hit : hits) {
        if (hit.id.isEmpty())
            continue;
        // A hit without a type is of the only type asked for; one of another type is dropped.
        EntitySearchHit typed = hit;
        if (typed.entityType.isEmpty() && types.size() == 1)
            typed.entityType = types.first();
        if (!types.isEmpty() && !types.contains(typed.entityType))
            continue;
        m_hits.append(typed);
    }
    m_results->clear();
    for (const EntitySearchHit &hit : m_hits)
        m_results->addItem(shownTitle(hit));
    m_results->setVisible(!m_hits.isEmpty());
    if (m_results->count() > 0)
        m_results->setCurrentRow(0);
    const QString text = !error.isEmpty() ? error : m_hits.isEmpty() ? QStringLiteral("Ничего не найдено") : QString();
    m_status->setText(text);
    m_status->setVisible(!text.isEmpty());
}

void LinkFieldEditor::addResult(int row)
{
    if (row < 0 || row >= m_hits.size())
        return;
    addChosen(m_hits.at(row));
    m_hits.clear();
    m_results->clear();
    m_results->hide();
    m_status->hide();
    m_query->clear();
    m_query->setFocus();
}

void LinkFieldEditor::addChosen(const EntitySearchHit &hit)
{
    for (const EntitySearchHit &item : m_items)
        if (item.id == hit.id && (!linkFamily() || item.entityType == hit.entityType))
            return;
    if (!field().multiple)
        m_items.clear();
    m_items.append(hit);
    m_chosen->clear();
    for (const EntitySearchHit &item : m_items)
        m_chosen->addItem(shownTitle(item));
    m_chosen->setVisible(!m_items.isEmpty());
    m_remove->setVisible(!m_items.isEmpty());
    markEdited();
}

void LinkFieldEditor::removeChosen(int row)
{
    if (row < 0 || row >= m_items.size())
        return;
    m_items.removeAt(row);
    delete m_chosen->takeItem(row);
    m_chosen->setVisible(!m_items.isEmpty());
    m_remove->setVisible(!m_items.isEmpty());
    if (m_chosen->count() > 0)
        m_chosen->setCurrentRow(qMin(row, m_chosen->count() - 1));
    markEdited();
}

bool LinkFieldEditor::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (watched == m_chosen && (key->key() == Qt::Key_Delete || key->key() == Qt::Key_Backspace)) {
            removeChosen(m_chosen->currentRow());
            return true;
        }
    }
    return FieldEditor::eventFilter(watched, event);
}

void LinkFieldEditor::load(const FieldValue &value)
{
    m_items.clear();
    m_chosen->clear();
    for (int i = 0; i < value.count(); ++i) {
        EntitySearchHit hit;
        if (linkFamily()) {
            const FieldLink link = value.toLink(i);
            hit = {link.entityType, link.id, link.title, QString(), link.avatar};
        } else {
            const FieldReference reference = value.toReference(i);
            hit = {QString(), reference.id, reference.title, QString(), reference.avatar};
        }
        m_items.append(hit);
        m_chosen->addItem(shownTitle(hit));
    }
    m_chosen->setVisible(!m_items.isEmpty());
    m_remove->setVisible(!m_items.isEmpty());
    m_hits.clear();
    m_results->clear();
    m_results->hide();
    m_status->hide();
    m_query->clear();
}

FieldValue LinkFieldEditor::current() const
{
    const FieldType type = field().type;
    if (linkFamily()) {
        QVector<FieldLink> links;
        for (const EntitySearchHit &item : m_items)
            links.append({item.entityType, item.id, item.title, item.avatar});
        if (type == FieldType::Client)
            return FieldValue::clients(links);
        if (field().multiple)
            return FieldValue::links(links);
        return links.isEmpty() ? FieldValue::empty(type) : FieldValue::link(links.first());
    }
    QVector<FieldReference> references;
    for (const EntitySearchHit &item : m_items)
        references.append({item.id, item.title, item.avatar});
    if (field().multiple)
        return FieldValue::references(type, references);
    return references.isEmpty() ? FieldValue::empty(type) : FieldValue::reference(type, references.first());
}

} // namespace bx::ui
