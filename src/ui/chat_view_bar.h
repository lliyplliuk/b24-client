#pragma once

#include <QStringList>
#include <QWidget>

class QHBoxLayout;
class QLabel;
class QMenu;
class QPushButton;
class QToolButton;

namespace bx::ui {

class GlyphButton;

// One-line header of the chat directory: a view selector ("All chats", "Personal", "Groups", task chats,
// portal folders), an "unread only" filter that applies on top of any view, and trailing actions.
class ChatViewBar final : public QWidget {
    Q_OBJECT
public:
    enum View { All, Personal, Groups, Tasks, FirstFolder };
    explicit ChatViewBar(QWidget *parent);
    int view() const { return m_view; }
    bool unreadOnly() const { return m_unreadOnly; }
    QString viewTitle(int view) const;
    int viewCount() const { return FirstFolder + int(m_folders.size()); }
    // Emits changed() only when the state actually differs.
    void setState(int view, bool unreadOnly);
    // Rebuilds the folder part of the menu; an out-of-range current view falls back to All, silently.
    void setFolders(const QStringList &titles);
    void setUnreadCount(qint64 count);
    qint64 unreadCount() const { return m_unreadCount; }
    void setTaskUnreadCount(qint64 count);
    qint64 taskUnreadCount() const { return m_taskUnreadCount; }
    void addTrailing(QWidget *widget);
    QToolButton *viewButton() const { return m_viewButton; }
    GlyphButton *unreadButton() const { return m_unreadButton; }
    QMenu *viewMenu() const { return m_menu; }

signals:
    void changed();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void rebuildMenu();
    void refresh();

    QHBoxLayout *m_row = nullptr;
    QToolButton *m_viewButton = nullptr;
    GlyphButton *m_unreadButton = nullptr;
    QLabel *m_unreadBadge = nullptr;
    QMenu *m_menu = nullptr;
    QStringList m_folders;
    int m_view = All;
    bool m_unreadOnly = false;
    qint64 m_unreadCount = 0;
    qint64 m_taskUnreadCount = 0;
};

} // namespace bx::ui
