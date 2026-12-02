#pragma once

#include "core/models.h"

#include <QRect>
#include <QString>

class QFont;
class QListWidget;

namespace bx::workspace {

// The line under the last message of the feed: «✓✓ Просмотрено: Имя и ещё 5».
// One module for every feed: the chat of the workspace and the chat of a task card.
class ViewedByLine {
public:
    ViewedByLine() = default;
    explicit ViewedByLine(const MessageViewersInfo &viewers);

    // The line of a row of the feed: the read receipt travels with the message.
    static ViewedByLine fromVariant(const QVariant &value);

    // Somebody else viewed the message: the line has something to say.
    bool visible() const { return m_viewers.count > 0; }
    // The name of the first viewer; a personal chat does not name it.
    QString firstName() const { return m_viewers.named ? m_viewers.firstName : QString(); }
    // The viewers besides the first one.
    int others() const { return m_viewers.count > 0 ? m_viewers.count - 1 : 0; }
    // The count alone opens the list of the viewers: the name is not needed for it.
    bool hasMore() const { return visible() && others() > 0; }
    // «Просмотрено: Имя и ещё 5» in a group chat, «Просмотрено» in a personal chat.
    QString caption() const;
    // «ещё 5»: the part that opens the list of the viewers.
    QString moreText() const;

    const MessageViewersInfo &viewers() const { return m_viewers; }
    MessageViewersInfo &viewers() { return m_viewers; }

private:
    MessageViewersInfo m_viewers;
};

// Where the parts of the line sit: the plain caption, the name and the «ещё N».
struct ViewedByLineLayout {
    QString plain;     // «✓✓ Просмотрено: Имя и »
    QString more;      // «ещё 5»
    QRect plainRect;
    QRect nameRect;
    QRect moreRect;
};

ViewedByLineLayout layoutViewedByLine(const ViewedByLine &line, const QRect &area, const QFont &font);

// The name of the first viewer that the portal did not send with the message: the row of the
// message takes it, and the line shows it at once.
void applyViewedByName(QListWidget *history, const QString &messageId, const QString &name);

// The count of the viewers grew: the row of the message takes it, without reading the history.
void applyViewedByCount(QListWidget *history, const QString &messageId, int count);

} // namespace bx::workspace
