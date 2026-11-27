#pragma once

#include "core/universal/entity_search_hit.h"
#include "ui/universal/field_editor.h"
#include "ui/universal/field_editor_context.h"

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace bx::ui {

// A link to other entities found by name: EntityLink and Client (FieldLink, the order kept), and
// the reference types without options: Department, IblockElement, IblockSection, HlblockElement.
// The chosen ones are a list («Убрать», Delete); the search line asks EntitySearch on Enter or
// «Найти» and a found entry is added with Enter or a click (one value: it replaces the chosen one).
// Without a search, or while the portal search is not there yet, the chosen ones can still be
// removed.
class LinkFieldEditor final : public FieldEditor {
public:
    LinkFieldEditor(const FieldDescriptor &field, const FieldEditorContext &context, QWidget *parent);

    QListWidget *chosenList() const { return m_chosen; }
    QPushButton *removeButton() const { return m_remove; }
    QLineEdit *searchEdit() const { return m_query; }
    QPushButton *searchButton() const { return m_find; }
    QListWidget *resultList() const { return m_results; }
    QLabel *searchStatus() const { return m_status; }

    // What EntitySearch is asked for: the field's linkEntityTypes, or the type of the reference.
    static QStringList searchTypes(const FieldDescriptor &field);
    void startSearch();
    void addResult(int row);
    void removeChosen(int row);

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool linkFamily() const;
    void addChosen(const EntitySearchHit &hit);
    void showResults(const QVector<EntitySearchHit> &hits, const QString &error);

    FieldEditorContext m_context;
    QListWidget *m_chosen;
    QPushButton *m_remove;
    QLineEdit *m_query;
    QPushButton *m_find;
    QListWidget *m_results;
    QLabel *m_status;
    QVector<EntitySearchHit> m_items;
    QVector<EntitySearchHit> m_hits;
    quint64 m_search = 0;
};

} // namespace bx::ui
