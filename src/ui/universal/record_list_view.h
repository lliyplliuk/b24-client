#pragma once

#include "core/universal/record_source.h"
#include "ui/requisite_avatar.h"
#include "ui/universal/field_cell_culture.h"
#include "ui/universal/record_list_model.h"

#include <QWidget>

class QBoxLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QStackedWidget;
class QTableView;
class QTimer;
class QToolButton;

namespace bx {
class EntitySearch;
}

namespace bx::ui {

class FieldCellPainter;
class FitTable;
class RecordFilterBar;
class RecordListModel;

// The universal record list: one toolbar row (the search line, the section's own filters if it has
// any, «Фильтр», «Сохранённые», the column chooser), under it the chips of the active conditions
// (RecordFilterBar: conditions by the schema's filterable fields, saved sets, «Сбросить»; kept per
// account and entity like the columns; the row is there only while there is a chip), the table of
// records and one state (loading, nothing found with «Сбросить поиск и фильтры», error with «Повторить»):
// in the middle of the table's place when there are no rows, in a line under the rows otherwise. Columns come from the schema; the user's
// choice of visible columns is kept locally per account and entity. Clicking a sortable column
// header, or the chooser's «Сортировка» menu, asks the source for that order; Enter in the search
// line asks for that text. Keyboard: Ctrl+F goes to the search line, Down from it to the table,
// Escape clears it, Ctrl+Shift+F adds a filter, Enter on a row opens the record, F5 reloads.
class RecordListView final : public QWidget {
    Q_OBJECT
public:
    explicit RecordListView(RecordSource *source, QWidget *parent = nullptr);

    RecordListModel *model() const { return m_model; }
    QTableView *table() const;
    QLineEdit *searchField() const { return m_search; }
    QToolButton *columnsButton() const { return m_columns; }
    RecordFilterBar *filterBar() const { return m_filters; }
    QLabel *stateLabel() const { return m_state; }
    QPushButton *retryButton() const { return m_retry; }
    // Shown when a page brought nothing new but more exist (RecordListModel::stalled): one page a click.
    QPushButton *moreButton() const { return m_more; }
    // Shown with «nothing found» when a search or a filter is active: clears all of them.
    QPushButton *resetButton() const { return m_resetAll; }
    // The column width the list gives a column: its widest visible cell or its header, whichever is wider.
    int fittedWidth(int column) const;

    // Filters of the section that owns the list (not the schema's conditions), placed in the toolbar
    // row after the search line (below it when the window is too narrow for one row). The list does not own their logic: «Сбросить поиск и фильтры» emits
    // resetRequested and the section clears them.
    void setSectionFilters(QWidget *filters);

    void setCulture(const FieldCellCulture &culture);
    void setAvatarSource(RequisiteAvatarSource source);
    // A section's own marks on cells (RecordListModel::setCellDecorator); rows grow to two lines while
    // some cell has a caption (in the table's font, again after a font change).
    void setCellDecorator(RecordListModel::CellDecorator decorator);
    // Fits the columns to their cells again, as after the first page, unless the user has set the widths;
    // for a section whose own marks changed the cells (nothing else in the list refits on its own).
    void refitColumns();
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
    void resetRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void rebuildMenu();
    void presentState();
    void placeStatePanel(bool inEmptyPage);
    void resetSearchAndFilters();
    // Column widths: once per column set, after the first rows; the free width goes to the first
    // column. A width the user dragged is left alone.
    void fitColumns();
    // The section's filters stand in the toolbar row when the row has room for them, else in a row of their own.
    void placeSectionFilters();
    void distributeFreeWidth();
    // With a cell decorator: two-line rows while some cell has a caption, one-line otherwise.
    void fitRowHeight();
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
    FitTable *m_table;
    QStackedWidget *m_stack;
    QWidget *m_emptyPage;
    QBoxLayout *m_emptyLayout;
    QBoxLayout *m_bottomLayout;
    QHBoxLayout *m_toolbar;
    QWidget *m_controls = nullptr;
    QWidget *m_sectionFilters = nullptr;
    QWidget *m_sectionRow;
    QHBoxLayout *m_sectionRowLayout;
    bool m_sectionFiltersInToolbar = true;
    QWidget *m_statePanel;
    bool m_panelInEmptyPage = false;
    QLabel *m_state;
    QPushButton *m_retry;
    QPushButton *m_more;
    QPushButton *m_resetAll;
    bool m_columnsFitted = false;
    bool m_columnsSizedByUser = false;
    bool m_fitting = false;
    int m_firstColumnFit = 0;
    QString m_accountScope;
    RequisiteAvatarSource m_avatars;
    EntitySearch *m_search_source = nullptr;
    bool m_syncingSort = false;
};

} // namespace bx::ui
