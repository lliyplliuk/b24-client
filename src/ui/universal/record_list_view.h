#pragma once

#include "core/universal/record_source.h"
#include "ui/requisite_avatar.h"
#include "ui/universal/field_cell_culture.h"

#include <QWidget>

class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QTableView;
class QTimer;
class QToolButton;

namespace bx {
class EntitySearch;
}

namespace bx::ui {

class FieldCellPainter;
class RecordFilterBar;
class RecordListModel;

// The universal record list: a search line, a column chooser, the filter row (RecordFilterBar:
// conditions by the schema's filterable fields as chips, saved sets, «Сбросить»; kept per account and
// entity like the columns), the table of records and one state
// line (loading, nothing found, error with «Повторить»). Columns come from the schema; the user's
// choice of visible columns is kept locally per account and entity. Clicking a sortable column
// header, or the chooser's «Сортировка» menu, asks the source for that order; Enter in the search
// line asks for that text. Keyboard: Ctrl+F goes to the search line, Down from it to the table,
// Escape clears it, Ctrl+Shift+F adds a filter, Enter on a row opens the record, F5 reloads.
class RecordListView final : public QWidget {
    Q_OBJECT
public:
    explicit RecordListView(RecordSource *source, QWidget *parent = nullptr);

    RecordListModel *model() const { return m_model; }
    QTableView *table() const { return m_table; }
    QLineEdit *searchField() const { return m_search; }
    QToolButton *columnsButton() const { return m_columns; }
    RecordFilterBar *filterBar() const { return m_filters; }
    QLabel *stateLabel() const { return m_state; }
    QPushButton *retryButton() const { return m_retry; }
    // Shown when a page brought nothing new but more exist (RecordListModel::stalled): one page a click.
    QPushButton *moreButton() const { return m_more; }

    void setCulture(const FieldCellCulture &culture);
    void setAvatarSource(RequisiteAvatarSource source);
    // People and links in filter values are searched here; the signed-in user is «я» in filters.
    void setEntitySearch(EntitySearch *search);
    void setCurrentUserId(const QString &id);
    // Account switch: forgets everything of the previous account and loads the list again with the
    // columns saved for this one. The scope is Backend::settingsScope().
    void setAccountScope(const QString &scope);
    void load();

    // Shows or hides a column and remembers the choice; the last visible column stays.
    void setColumnVisible(const QString &code, bool visible);
    // The chooser menu: a checkable entry per field, then «Сортировка».
    QMenu *columnMenu() const { return m_menu; }

signals:
    void recordActivated(const QString &id);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void rebuildMenu();
    void presentState();
    void syncSortIndicator();
    void applySavedColumns();
    void saveColumns() const;
    // Whether the first page was asked for again because the filters changed.
    bool applyFilters();
    void syncFilterContext();
    QString preferenceKey(const QString &part) const;

    RecordListModel *m_model;
    FieldCellPainter *m_painter;
    QLineEdit *m_search;
    QTimer *m_searchTimer = nullptr;
    QToolButton *m_columns;
    QMenu *m_menu;
    RecordFilterBar *m_filters;
    QTableView *m_table;
    QLabel *m_state;
    QPushButton *m_retry;
    QPushButton *m_more;
    QString m_accountScope;
    RequisiteAvatarSource m_avatars;
    EntitySearch *m_search_source = nullptr;
    bool m_syncingSort = false;
};

} // namespace bx::ui
