#pragma once

#include "ui/row_painter.h"

class QListWidgetItem;

namespace bx::workspace {

struct SpecialMessagePainter {
    const RowPainter &rows;
    enum Role { Poll = NoticeTargets + 1, StickerUrl, BrowserUrl, Unsupported, BaseAccessibleText };

    static QString voiceCaption(const MessageFile &file);
    static QString unsupportedCaption();
    static void updatePoll(QListWidgetItem *item, const MessagePoll &poll);
    static bool hasCard(const QModelIndex &index);
    static int height(const QModelIndex &index, int width);
    void paint(QPainter &p, const QModelIndex &index, const QRect &row) const;
    QRect optionRect(const QModelIndex &index, const QRect &row, qsizetype option) const;
    QRect browserActionRect(const QModelIndex &index, const QRect &row) const;
    std::function<void()> actionAt(const QModelIndex &index, const QRect &row, const QPoint &point) const;
    void paintVoice(QPainter &p, const QRect &rect, const MessageFile &file) const;
    void paintSticker(QPainter &p, const QRect &rect, const MessageFile &file) const;

private:
    QPoint origin(const QModelIndex &index, const QRect &row) const;
};

} // namespace bx::workspace
