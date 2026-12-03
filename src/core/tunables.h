#pragma once

#include <QString>

// Numeric parameters that are NOT fixed by the brief. They are collected here
// so that every one of them can be reviewed/approved in one place.
// Each value below is a *proposal* (see docs/verification.md, section
// "Limits to confirm"), never a value silently invented at a call site.
namespace bx::tunables {

// Maximum number of entities fetched per on-demand request (bounded data).
inline constexpr int kPageSizeChats = 50;
inline constexpr int kPageSizeMessages = 100;
inline constexpr int kRetainedChatMessages = 2 * kPageSizeMessages;
inline constexpr int kPageSizeProjects = 50;
inline constexpr int kPageSizeBoardTasks = 200;
inline constexpr int kPageSizeNotifications = 100;

// The number of message ids one read request carries, and the bound of the list of the ids
// that wait for the next read trigger.
inline constexpr qsizetype kMaxVisibleReadIds = 25;

// Bound automatic attachment media fetches and locally opened videos.
inline constexpr qint64 kChatVideoPreviewBytes = 16LL * 1024 * 1024;
inline constexpr qint64 kChatVideoPlaybackBytes = 64LL * 1024 * 1024;
inline constexpr qint64 kChatClipboardPngBytes = 16LL * 1024 * 1024;
inline constexpr qsizetype kChatImageCaptionCharacters = 20000;

// Push&Pull reconnect policy: attempt counter and delay growth.
inline constexpr int kReconnectMaxAttempts = 10;
inline constexpr int kReconnectBaseDelayMs = 1000;
inline constexpr int kReconnectMaxDelayMs = 30000;

// Held pull tag watches are extended (pull.watch.extend) every 29 minutes, like the portal web
// client. Approved by owner 2026-11-27.
inline constexpr int kPullWatchExtendIntervalMs = 29 * 60 * 1000;

// Portal reads (OperationAccess::Read) repeat after a network error, a dropped connection or
// HTTP 5xx: up to three repeats, after 1 s, 2 s and 4 s. Changes never repeat on their own.
// Approved by owner 2026-11-27.
inline constexpr int kReadRetryDelaysMs[] = {1000, 2000, 4000};

// Incoming call safety limit: the ring is dropped if no end event arrives (approved by owner 2026-11-27).
inline constexpr int kIncomingCallSafetyMs = 60000;
// Ringtone repeats after a player that played at least this long (approved by owner 2026-11-27).
inline constexpr int kIncomingCallRepeatMinPlayMs = 500;

// The length of a new meeting when only its start is known: 15 minutes (approved by owner 2026-11-28).
inline constexpr int kNewEventSeconds = 15 * 60;

// Upper bounds of the reminder field of the event form, per unit (approved by owner 2026-11-28).
inline constexpr int kReminderMaxMinutes = 59;
inline constexpr int kReminderMaxHours = 23;
inline constexpr int kReminderMaxDays = 30;

// Typing in a search field searches this long after the last keystroke; Enter searches at once
// (approved by owner 2026-11-28).
inline constexpr int kSearchDebounceMs = 300;

// Colleagues' workdays (timeman.status of each person): at most 50 people in one batch request, and
// what is on screen (the open «Сотрудники» page, the open personal chat) is read again every 5 minutes.
// Approved by owner 2026-11-30.
inline constexpr int kColleagueWorkdayBatch = 50;
inline constexpr int kColleagueWorkdayPollMs = 5 * 60 * 1000;
// Rapid workday changes are joined so the badge does not flicker: 400 ms. Approved by owner 2026-11-30.
inline constexpr int kColleagueWorkdayDebounceMs = 400;

// The card of who put a reaction shows 5 people, a longer list scrolls. Approved by owner 2026-11-30.
inline constexpr int kReactionPeopleVisibleRows = 5;

// A one-time result in a status line («Файл сохранён: …») hides itself after this interval.
// Согласовано владельцем 2026-12-03.
inline constexpr int kStatusNoticeAutoHideMs = 5000;

// The disk cache of the ready previews: the metadata of a link preview with its picture and the
// picture of a message preview. An entry lives 10 days from the last access to it, the whole
// cache is limited to 500 MB: the entries that were not touched for the longest time go first.
// Approved by the owner 2026-12-03.
inline constexpr int kPreviewDiskCacheRetentionDays = 10;
inline constexpr qint64 kPreviewDiskCacheMaxBytes = 500LL * 1024 * 1024;

} // namespace bx::tunables
