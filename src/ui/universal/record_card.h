#pragma once

#include "core/universal/card_layout.h"
#include "core/universal/record_source.h"
#include "ui/requisite_avatar.h"
#include "ui/universal/card_extension.h"
#include "ui/universal/field_cell_culture.h"

#include <QHash>
#include <QPointer>
#include <QUrl>
#include <QWidget>

#include <memory>
#include <optional>
#include <vector>

class QCheckBox;
class QLabel;
class QPushButton;
class QScrollArea;
class QTabWidget;
class QToolButton;
class QVBoxLayout;

namespace bx::ui {

class CardExtensionRegistry;

// The universal record card, view mode: a header (the record title, key fields, «Изменить» and
// «Показать пустые»), then the fields by CardLayout section with captions, then the extensions
// (blocks after a section, or tabs). Values come from createCardValueView, in full. Empty fields
// are hidden unless «Показать пустые» is on. Rights: a field in RecordRights::hiddenFields is never
// shown; a field the user may not change is marked read-only. The record comes from RecordSource
// by request id: an answer to any other request (an earlier open, a request before reset) is
// dropped; a failure shows its text with «Повторить». recordSaved and recordChanged of the open
// record refresh the card in place. «Изменить» only emits editRequested (editing is У1.4).
// Keyboard: F5 reloads the record; section headers and links take Tab focus.
class RecordCard final : public QWidget {
    Q_OBJECT
public:
    // Idle: nothing opened (or after reset). Loading: the schema or the record is on its way.
    // Ready: the record is shown. Failed: the last request failed (a shown record stays when the
    // failure was a refresh that did not say the record is gone).
    enum class State { Idle, Loading, Ready, Failed };

    explicit RecordCard(RecordSource *source, QWidget *parent = nullptr);
    ~RecordCard() override;

    void setCulture(const FieldCellCulture &culture);
    void setAvatarSource(RequisiteAvatarSource source);
    // Extensions of the entity are made from the registry when the schema arrives. The registry
    // must outlive the card.
    void setExtensionRegistry(const CardExtensionRegistry *registry);
    // A layout a dialect decoded; without one the card uses CardLayout::fromSchema.
    void setCardLayout(const CardLayout &layout);
    void clearCardLayout();
    // The layout as shown: resolved against the schema (empty before the schema arrives).
    const CardLayout &cardLayout() const { return m_layout; }
    // Fields shown in the header under the title; by default the schema's Status fields.
    void setKeyFields(const QStringList &codes);
    QStringList keyFields() const;

    // Loads the schema if not known yet, then the record.
    void open(const QString &id);
    // After Failed: repeats what failed.
    void retry();
    // Reloads the open record (F5).
    void reload();
    // Account switch: drops every outstanding answer of the source, the schema, the record and the
    // extensions. open() again for the new account.
    void reset();

    void setShowEmpty(bool show);
    bool showEmpty() const { return m_showEmpty; }

    State state() const { return m_state; }
    QString errorText() const { return m_error; }
    QString recordId() const { return m_id; }
    bool hasRecord() const { return m_hasRecord; }
    const Record &record() const { return m_record; }
    const EntitySchema &schema() const { return m_schema; }

    QLabel *titleLabel() const { return m_title; }
    QLabel *keyFieldsLabel() const { return m_keys; }
    QPushButton *editButton() const { return m_edit; }
    QCheckBox *showEmptyToggle() const { return m_showEmptyBox; }
    QLabel *stateLabel() const { return m_stateLabel; }
    QPushButton *retryButton() const { return m_retry; }
    QTabWidget *tabs() const { return m_tabs; }
    // The row of a shown field (caption and value); nullptr when the field is not shown.
    QWidget *fieldRow(const QString &code) const { return m_rows.value(code); }
    // The box of a shown section; nullptr when the section is not shown (no field to show).
    QWidget *sectionBox(const QString &id) const { return m_sections.value(id); }
    // The header button that collapses and expands a shown section.
    QToolButton *sectionToggle(const QString &id) const { return m_toggles.value(id); }
    // Shown field codes in display order, section by section.
    QStringList shownFields() const { return m_shown; }
    int extensionCount() const { return int(m_extensions.size()); }
    CardExtension *extensionAt(int index) const { return m_extensions.at(size_t(index)).extension.get(); }
    QWidget *extensionWidget(int index) const { return m_extensions.at(size_t(index)).widget; }

signals:
    void stateChanged();
    void editRequested(const QString &id);
    void linkActivated(const QUrl &url);

private:
    struct Mounted {
        std::unique_ptr<CardExtension> extension;
        QPointer<QWidget> widget{}; // what createWidget returned
        QPointer<QWidget> box{};    // AfterSection: the captioned block in the fields page
    };

    void schemaLoaded(quint64 request, const EntitySchema &schema);
    void recordLoaded(quint64 request, const Record &record);
    void recordSaved(quint64 request, const QString &id, const Record &record);
    void recordRemoved(quint64 request, const QString &id);
    void recordChanged(const QString &id);
    void requestFailed(const RecordSourceError &error);

    void requestRecord();
    void cancelPending();
    void apply(const Record &record);
    void dropRecord();
    void setState(State state, const QString &error = QString());
    void refreshLayout();
    void mountExtensions();
    void unmountExtensions();
    void rebuild();
    void rebuildHeader();
    QWidget *buildSection(const CardSection &section);
    QWidget *buildRow(const FieldDescriptor &field, QWidget *parent);
    void routeLinks(QWidget *view);
    bool isExtensionBox(QWidget *widget) const;

    QPointer<RecordSource> m_source;
    FieldCellCulture m_culture;
    RequisiteAvatarSource m_avatars;
    const CardExtensionRegistry *m_registry = nullptr;
    EntitySchema m_schema;
    bool m_hasSchema = false;
    std::optional<CardLayout> m_customLayout;
    CardLayout m_layout;
    std::optional<QStringList> m_keyFields;
    QString m_id;
    Record m_record;
    bool m_hasRecord = false;
    quint64 m_schemaRequest = 0;
    quint64 m_recordRequest = 0;
    State m_state = State::Idle;
    QString m_error;
    bool m_showEmpty = false;
    QHash<QString, bool> m_collapsed; // the user's choice per section, over the layout's
    std::vector<Mounted> m_extensions;

    QLabel *m_title;
    QLabel *m_keys;
    QPushButton *m_edit;
    QCheckBox *m_showEmptyBox;
    QWidget *m_header;
    QLabel *m_stateLabel;
    QPushButton *m_retry;
    QTabWidget *m_tabs;
    QScrollArea *m_scroll;
    QWidget *m_body;
    QVBoxLayout *m_bodyLayout;
    QHash<QString, QWidget *> m_rows;
    QHash<QString, QWidget *> m_sections;
    QHash<QString, QToolButton *> m_toggles;
    QStringList m_shown;
};

} // namespace bx::ui
