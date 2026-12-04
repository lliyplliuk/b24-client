#pragma once

#include "core/keyboard_buttons.h"
#include "ui/theme.h"

#include <QColor>
#include <QFont>
#include <QMetaType>
#include <QString>

namespace bx::workspace {

inline const QColor Ink = theme::palette().ink;
inline const QColor Muted = theme::palette().muted;
inline const QColor Accent = theme::palette().accent;
inline const QColor ConversationMetaInk = theme::palette().inkSoft;
inline const QColor Surface = theme::palette().surface;
inline const QColor Selected = theme::palette().selected;
inline const QColor Border = theme::palette().border;

constexpr int Id = Qt::UserRole;
constexpr int Title = Qt::UserRole + 1;
constexpr int Detail = Qt::UserRole + 2;
constexpr int Meta = Qt::UserRole + 3;
constexpr int Count = Qt::UserRole + 4;
constexpr int Outgoing = Qt::UserRole + 5;
constexpr int MarkupHtml = Qt::UserRole + 6;
constexpr int MarkupBlock = Qt::UserRole + 7;
constexpr int DayDivider = Qt::UserRole + 8;
constexpr int UnreadDivider = Qt::UserRole + 9;
constexpr int AvatarUrl = Qt::UserRole + 10;
constexpr int AvatarImage = Qt::UserRole + 11;
constexpr int AvatarType = Qt::UserRole + 12;
constexpr int Pinned = Qt::UserRole + 13;
constexpr int TaskId = Qt::UserRole + 14;
constexpr int MarkedUnread = Qt::UserRole + 15;
constexpr int ForwardByline = Qt::UserRole + 16;
constexpr int ReplyByline = Qt::UserRole + 17;
constexpr int ReplyPreview = Qt::UserRole + 18;
constexpr int NoticePresentation = Qt::UserRole + 19;
constexpr int MessageFiles = Qt::UserRole + 20;
constexpr int ReplyFiles = Qt::UserRole + 21;
constexpr int SystemMessage = Qt::UserRole + 22;
constexpr int HasMention = Qt::UserRole + 23;
constexpr int HasReaction = Qt::UserRole + 24;
constexpr int ProjectAvatarColor = Qt::UserRole + 25;
constexpr int ProjectAvatarVariant = Qt::UserRole + 26;
constexpr int ProjectAvatarType = Qt::UserRole + 27;
constexpr int ReceiptMessageId = Qt::UserRole + 28;
constexpr int ContactOnlineUntil = Qt::UserRole + 29;
constexpr int ContactPosition = Qt::UserRole + 30;
constexpr int ReplyTargetId = Qt::UserRole + 31;
constexpr int MessageAuthor = Qt::UserRole + 32;
constexpr int RawMessageBody = Qt::UserRole + 37;
constexpr int MessageReactionCounts = Qt::UserRole + 38;
constexpr int OwnMessageReactions = Qt::UserRole + 39;
constexpr int MessageSeen = Qt::UserRole + 40;
constexpr int MessageUnread = Qt::UserRole + 41;
constexpr int MessageCalendarDay = Qt::UserRole + 42;
constexpr int MessageLinks = Qt::UserRole + 43;
constexpr int CountPartial = Qt::UserRole + 44;
constexpr int ChatMessagePreview = Qt::UserRole + 45;
constexpr int NoticeTargets = Qt::UserRole + 46;
// int(ColleagueWorkday) of the person of a personal chat row; absent: nothing known.
constexpr int ContactWorkday = Qt::UserRole + 58;
// Who else reacted, per reaction code: a list of {"name": QString, "avatar": QUrl} (the current user is
// OwnMessageReactions, never listed here).
// 47..51 are SpecialMessagePainter::Role (NoticeTargets + 1 ...), 53..57 the board card roles;
// special_message_painter.h asserts that the message row roles are distinct.
constexpr int MessageReactionPeople = Qt::UserRole + 60;
// Loaded photos of those people: avatar URL text -> QPixmap.
constexpr int MessageReactionAvatars = Qt::UserRole + 61;
// The notifications of the chat are off for the current user.
constexpr int ChatMuted = Qt::UserRole + 62;
// The read receipt under the last message of the feed: MessageViewersInfo of the message.
constexpr int MessageViewersLine = Qt::UserRole + 63;
// The prefix of the preview of a chat row: "Имя: " or "Вы: " before the text of the last message.
constexpr int ChatPreviewPrefix = Qt::UserRole + 64;

struct NoticeRow {
    QString day;
    QString excerpt;
    QString primaryLabel;
    int primaryTarget = -1;
    bool expanded = false;
    KeyboardButtons buttons;
    bool buttonsEnabled = true;
};

inline const QString UnreadMessages = QStringLiteral("Непрочитанные сообщения");
enum class Row { Directory, Message, Notice, Card, TaskContent };

QString reactionGlyph(const QString &code);

QFont reactionFont(int pixels);

QFont rowFont(int pixels, bool bold = false);

} // namespace bx::workspace

Q_DECLARE_METATYPE(bx::workspace::NoticeRow)
