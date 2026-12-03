#include "ui/workspace_rows.h"

#include "ui/loading_indicator.h"
#include "ui/message_markup.h"
#include "ui/row_painter.h"
#include "ui/typography.h"
#include "ui/widget_role.h"

#include <QLabel>
#include <QListWidget>
#include <QPointer>
#include <QWindow>
#include <QWindowStateChangeEvent>

namespace bx::workspace {

namespace {

// The window comes back from the minimized state with the picture the compositor kept: the rows
// that changed while it was away stay old on the screen until the mouse comes over them. Every
// list of rows of the client waits for the same moment, so the rule lives here, in the shared
// setup of a row list.
class RowsOnWindowBack final : public QObject {
public:
    explicit RowsOnWindowBack(QListWidget *list) : QObject(list), m_list(list)
    {
        m_list->installEventFilter(this);
        followWindow();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_list && event->type() == QEvent::ParentChange) {
            followWindow();
            return false;
        }
        if (watched == m_window) {
            if (event->type() == QEvent::Show || event->type() == QEvent::WinIdChange)
                watchHandle();
            if (event->type() == QEvent::WindowStateChange) {
                const auto *change = static_cast<QWindowStateChangeEvent *>(event);
                if (m_window->windowState() & Qt::WindowMinimized) {
                    // The window goes away: the picture on the screen is the old one.
                    m_back = true;
                } else if (change->oldState() & Qt::WindowMinimized) {
                    // The window comes back: the rows are drawn again with the data of the moment.
                    watchHandle();
                    drawRows();
                }
            }
            return false;
        }
        if (watched == m_handle && event->type() == QEvent::Expose && m_back) {
            // The window is on the screen: the rows are drawn again, because the compositor could
            // show the old picture of the window until now. The expose belongs to the handle of
            // the window, not to the widget.
            m_back = false;
            drawRows();
        }
        return QObject::eventFilter(watched, event);
    }

private:
    void followWindow()
    {
        QWidget *window = m_list->window();
        if (window == m_window || window == m_list)
            return;
        if (m_window)
            m_window->removeEventFilter(this);
        m_window = window;
        m_back = false;
        if (m_window)
            m_window->installEventFilter(this);
        watchHandle();
    }

    // The handle of the window appears when the window is shown for the first time: the rows are
    // drawn again when the window is exposed, and that moment belongs to the handle.
    void watchHandle()
    {
        QWindow *handle = m_window ? m_window->windowHandle() : nullptr;
        if (handle == m_handle)
            return;
        if (m_handle)
            m_handle->removeEventFilter(this);
        m_handle = handle;
        if (m_handle)
            m_handle->installEventFilter(this);
    }

    void drawRows() const
    {
        m_list->viewport()->update();
    }

    QListWidget *m_list;
    QPointer<QWidget> m_window;
    QPointer<QWindow> m_handle;
    bool m_back = false;
};

} // namespace

QLabel *label(const QString &text, const char *name, QWidget *parent)
{
    auto *result = new QLabel(text, parent);
    result->setObjectName(QString::fromLatin1(name));
    // Shared widget classes of the style sheet (theme::Role); the objectName stays for lookups.
    const QLatin1String id(name);
    if (id == QLatin1String("empty"))
        theme::setRole(result, theme::Role::EmptyState);
    else if (id == QLatin1String("stageCount"))
        theme::setRole(result, theme::Role::Badge);
    result->setTextFormat(Qt::PlainText);
    result->setWordWrap(true);
    return result;
}

QLabel *selectableLabel(const QString &text, const char *name, QWidget *parent)
{
    // A plain label with the interaction flags of Qt: the owner selects the text with the mouse,
    // copies it with Ctrl+C and takes everything with Ctrl+A. The text control of Qt does it,
    // the label stays an ordinary label.
    auto *result = label(text, name, parent);
    result->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    return result;
}

QListWidgetItem *addRow(QListWidget *list, const QString &title, const QString &detail,
                       const QString &meta, const QString &id, bool showTextToolTip)
{
    auto *item = new QListWidgetItem(list);
    QStringList accessible;
    for (const auto &part : {title, detail, meta}) {
        if (!part.isEmpty())
            accessible.append(part);
    }
    item->setText(accessible.join(QStringLiteral("\n")));
    item->setData(Id, id);
    item->setData(Title, title);
    item->setData(Detail, detail);
    item->setData(Meta, meta);
    if (showTextToolTip)
        item->setToolTip(ui::plainTooltip(item->text()).replace(QLatin1Char('\n'), QStringLiteral("<br>")));
    return item;
}

QListWidgetItem *addMarkupRow(QListWidget *list, const QString &title, const QString &raw,
                             const QString &meta, const QString &id)
{
    const auto markup = parseMessageMarkup(raw);
    auto *item = addRow(list, title, markup.plain, meta, id, false);
    if (!markup.html.isEmpty()) {
        item->setData(MarkupHtml, markup.html);
        item->setData(MarkupBlock, markup.block);
    }
    if (!markup.links.isEmpty())
        item->setData(MessageLinks, markup.links);
    return item;
}

void emptyRow(QListWidget *list, const QString &message)
{
    auto *item = addRow(list, QString(), message);
    item->setFlags(Qt::ItemIsEnabled);
}

void loadingRow(QListWidget *list, const QString &message)
{
    auto *item = new QListWidgetItem(list);
    item->setFlags(Qt::ItemIsEnabled);
    item->setData(Qt::AccessibleTextRole, message);
    auto *caption = label(message, "quiet", list);
    caption->setContentsMargins(10, 2, 8, 2);
    ui::setLoadingIndicator(caption, true);
    item->setSizeHint(caption->sizeHint().expandedTo(QSize(0, 36)));
    list->setItemWidget(item, caption);
}

RowPainter *configureRows(QListWidget *list, Row style)
{
    list->setFrameShape(QFrame::NoFrame);
    list->setMouseTracking(true);
    list->setResizeMode(QListView::Adjust);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *delegate = new RowPainter(list, style);
    list->setItemDelegate(delegate);
    // The rows of every list are drawn again when the window comes back from the minimized state.
    [[maybe_unused]] auto *onWindowBack = new RowsOnWindowBack(list);
    return delegate;
}

} // namespace bx::workspace
