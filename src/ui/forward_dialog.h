#pragma once

#include "core/models.h"
#include "ui/workspace_message_viewers.h"

#include <QDialog>
#include <QHash>
#include <QString>

#include <functional>

class QLineEdit;
class QPushButton;

namespace bx {
class Backend;

namespace ui {

class PeopleSuggestions;

// The recipient of a forwarded message: the same choice as the assignee of a task. A field with
// a magnifier and the list of the chats under it: the avatar of the chat, its name and its kind.
// The recent chats while the field is empty, the chats of the portal by the name while it is not.
// A chat is a row of the shared suggestions list: its id is the id of the dialog, its avatar is
// the avatar of the chat, its kind is the second line of the row.
class ForwardDialog final : public QDialog {
    Q_OBJECT
public:
    ForwardDialog(Backend *backend, const QVector<Chat> &chats, workspace::ViewerAvatars avatars,
                  QWidget *parent);
    // The id of the chosen chat: empty while nothing is chosen.
    QString target() const;

signals:
    // The message goes to the chat with this id: only a chat chosen from the list is a recipient.
    void forwarded(const QString &target);

protected:
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void searchChats(const QString &request, const QString &query);
    void showChats(const QVector<Chat> &chats);
    QVector<Chat> matchingChats(const QString &query) const;
    void acceptTarget(const QString &target);
    void updateTarget(const Person &person);
    void updateButtons();
    void requestAvatars();
    void refreshAvatars();
    QIcon chatIcon(const Person &person) const;
    static Person chatPerson(const Chat &chat);
    static QString chatKind(const Chat &chat);

    Backend *m_backend = nullptr;
    QVector<Chat> m_chats;
    QHash<QString, Chat> m_known;
    workspace::ViewerAvatars m_avatars;
    QLineEdit *m_input = nullptr;
    PeopleSuggestions *m_suggestions = nullptr;
    QPushButton *m_forward = nullptr;
    QString m_request;
    QString m_query;
    QString m_target;
};

} // namespace ui
} // namespace bx
