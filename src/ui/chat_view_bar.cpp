#include "ui/chat_view_bar.h"

#include "ui/glyph_button.h"
#include "ui/task_dialog_controls.h"
#include "ui/widget_role.h"
#include <QAction>
#include <QActionGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QResizeEvent>
#include <QToolButton>

namespace bx::ui {

ChatViewBar::ChatViewBar(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("chatViewBar"));
    setAccessibleName(QStringLiteral("Список чатов"));
    m_row = new QHBoxLayout(this);
    m_row->setContentsMargins(0, 0, 0, 0);
    m_row->setSpacing(2);
    m_viewButton = new QToolButton(this);
    m_viewButton->setAccessibleName(QStringLiteral("Вид списка чатов"));
    theme::setRole(m_viewButton, theme::Role::ToolButton);
    m_viewButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_viewButton->setPopupMode(QToolButton::InstantPopup);
    m_viewButton->setObjectName(QStringLiteral("chatViewSelector"));
    m_viewButton->setMinimumWidth(60);
    // Sized to its title (capped to the free width in refresh), so the chevron sits next to the text.
    m_viewButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    m_menu = new QMenu(m_viewButton);
    m_viewButton->setMenu(m_menu);
    m_row->addWidget(m_viewButton);
    m_row->addStretch(1);
    m_unreadButton = new GlyphButton(Glyph::Unread, QStringLiteral("Только непрочитанные"), this);
    m_unreadButton->setObjectName(QStringLiteral("chatUnreadFilter"));
    m_unreadButton->setCheckable(true);
    m_unreadBadge = new QLabel(m_unreadButton);
    m_unreadBadge->setObjectName(QStringLiteral("chatScopeUnreadBadge"));
    theme::setRole(m_unreadBadge, theme::Role::Badge);
    theme::setTone(m_unreadBadge, theme::Tone::Alert);
    m_unreadBadge->setAlignment(Qt::AlignCenter);
    m_unreadBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_unreadBadge->hide();
    m_row->addWidget(m_unreadButton);
    connect(m_unreadButton, &QPushButton::toggled, this, [this](bool on) { setState(m_view, on); });
    rebuildMenu();
    refresh();
}

void ChatViewBar::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    refresh();
}

QString ChatViewBar::viewTitle(int view) const
{
    switch (view) {
    case All: return QStringLiteral("Все чаты");
    case Personal: return QStringLiteral("Личные");
    case Groups: return QStringLiteral("Группы");
    case Tasks: return QStringLiteral("Чаты задач");
    default: return m_folders.value(view - FirstFolder);
    }
}

void ChatViewBar::setState(int view, bool unreadOnly)
{
    if (view < 0 || view >= viewCount())
        view = All;
    if (view == m_view && unreadOnly == m_unreadOnly)
        return;
    m_view = view;
    m_unreadOnly = unreadOnly;
    refresh();
    emit changed();
}

void ChatViewBar::setFolders(const QStringList &titles)
{
    m_folders = titles;
    if (m_view >= viewCount())
        m_view = All;
    rebuildMenu();
    refresh();
}

void ChatViewBar::setUnreadCount(qint64 count)
{
    m_unreadCount = count;
    refresh();
}

void ChatViewBar::setTaskUnreadCount(qint64 count)
{
    m_taskUnreadCount = count;
    refresh();
}

void ChatViewBar::addTrailing(QWidget *widget)
{
    m_row->addWidget(widget);
}

void ChatViewBar::rebuildMenu()
{
    m_menu->clear();
    auto *group = new QActionGroup(m_menu);
    const auto add = [this, group](int view) {
        auto *action = m_menu->addAction(viewTitle(view));
        action->setCheckable(true);
        action->setActionGroup(group);
        action->setData(view);
        connect(action, &QAction::triggered, this, [this, view] { setState(view, m_unreadOnly); });
    };
    for (int view = All; view < FirstFolder; ++view)
        add(view);
    if (!m_folders.isEmpty())
        m_menu->addSeparator();
    for (int i = 0; i < m_folders.size(); ++i)
        add(FirstFolder + i);
}

void ChatViewBar::refresh()
{
    // Long folder titles are elided so the trailing buttons are never clipped and the panel never grows.
    int others = 0;
    for (int i = 0; i < m_row->count(); ++i) {
        auto *widget = m_row->itemAt(i)->widget();
        if (widget && widget != m_viewButton && !widget->isHidden())
            others += widget->sizeHint().width() + m_row->spacing();
    }
    const int room = qMax(m_viewButton->minimumWidth(), width() - others - m_row->spacing());
    m_viewButton->setMaximumWidth(room);
    m_viewButton->setText(m_viewButton->fontMetrics().elidedText(
        viewTitle(m_view), Qt::ElideRight, qMax(0, room - 48)));
    // Plain text is the whole label, so a tooltip would only repeat it; an elided folder title keeps one.
    m_viewButton->setToolTip(m_viewButton->text() == viewTitle(m_view) ? QString() : viewTitle(m_view));
    for (auto *action : m_menu->actions()) {
        if (action->isSeparator())
            continue;
        const int view = action->data().toInt();
        action->setChecked(view == m_view);
        auto text = viewTitle(view);
        if (view == Tasks && m_taskUnreadCount > 0)
            text += QStringLiteral(" · %1").arg(m_taskUnreadCount > 99 ? QStringLiteral("99+")
                                                                       : QString::number(m_taskUnreadCount));
        action->setText(text);
    }
    {
        const QSignalBlocker blocker(m_unreadButton);
        m_unreadButton->setChecked(m_unreadOnly);
    }
    auto detail = QStringLiteral("Только непрочитанные");
    if (m_unreadCount > 0)
        detail += QStringLiteral(" · %1").arg(m_unreadCount);
    m_unreadButton->setToolTip(detail);
    if (m_unreadCount > 0) {
        m_unreadBadge->setText(m_unreadCount > 99 ? QStringLiteral("99+") : QString::number(m_unreadCount));
        m_unreadBadge->setAccessibleName(QStringLiteral("Непрочитанных сообщений · %1").arg(m_unreadCount));
        m_unreadBadge->ensurePolished();
        // The button has a fixed size, so the corner position does not depend on layout timing.
        const auto size = QSize(qMax(16, m_unreadBadge->fontMetrics().horizontalAdvance(m_unreadBadge->text()) + 8), 16);
        m_unreadBadge->setGeometry(QRect(QPoint(m_unreadButton->width() - size.width(), 0), size));
        m_unreadBadge->show();
    } else {
        m_unreadBadge->hide();
        m_unreadBadge->clear();
        m_unreadBadge->setAccessibleName({});
    }
}

} // namespace bx::ui
