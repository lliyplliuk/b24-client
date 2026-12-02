#pragma once

#include "core/models.h"
#include "ui/workspace_message_viewers.h"

#include <QDialog>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace bx {
class Backend;

namespace ui {

class ChoiceChips;

// The window of the forwarded message, like the web portal: the search field with the magnifier
// at the top, the row of the filters (the chats of every kind) under it, the list of the chats
// in the window itself (not a popup of the field) and the button of the forward at the bottom.
// A chat of the list is a recipient of the message: the click on the row or on its check box
// marks the chat, and the message goes to every marked chat.
class ForwardDialog final : public QDialog {
    Q_OBJECT
public:
    ForwardDialog(Backend *backend, const QVector<Chat> &chats, workspace::ViewerAvatars avatars,
                  QWidget *parent);
    // The ids of the chats marked as the recipients of the message.
    QStringList targets() const;

signals:
    // The message goes to the chat with this id: only a marked chat of the list is a recipient.
    // The signal comes once per recipient.
    void forwarded(const QString &target);

protected:
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // The kinds of the chats the filters of the row separate.
    enum class Filter { All, Chats, TaskChats, Projects, Channels };
    // A filter of the row: its name in the chip and the kind of the chats it keeps.
    struct Choice {
        QString label;
        Filter filter;
    };
    // The filters of the row in the order of the chips: one table for the names and the kinds.
    static QVector<Choice> choices();

    void searchChats(const QString &query);
    void showRows();
    void toggleMark(const QString &id);
    void forwardMarked();
    void updateButtons();
    void requestAvatars();
    void refreshAvatars();
    QList<QUrl> visibleAvatarUrls() const;
    QIcon chatIcon(const Chat &chat) const;
    static QString chatType(const Chat &chat);
    // Whether the chat belongs to the chosen filter.
    bool matchesFilter(const Chat &chat) const;

    Backend *m_backend = nullptr;
    QVector<Chat> m_chats;      // the chats of the shell
    QVector<Chat> m_found;      // the chats the portal found by the name
    QHash<QString, Chat> m_known;
    QStringList m_marked;        // the ids of the recipients
    workspace::ViewerAvatars m_avatars;
    QLineEdit *m_input = nullptr;
    ChoiceChips *m_chips = nullptr;
    QLabel *m_section = nullptr;
    QLabel *m_empty = nullptr;
    QListWidget *m_list = nullptr;
    QPushButton *m_forward = nullptr;
    QTimer m_searchTimer;
    QString m_query;
    Filter m_filter = Filter::All;
};

} // namespace ui
} // namespace bx
