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

} // namespace bx::tunables
