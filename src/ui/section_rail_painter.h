#pragma once

#include <QStringList>
#include <QStyledItemDelegate>

namespace bx::ui {

constexpr int SectionUnreadCount = Qt::UserRole + 1;
constexpr int SectionRailLive = Qt::UserRole + 2;      // bool: accent the icon and mark it with a dot
constexpr int SectionRailSubtitle = Qt::UserRole + 3;  // second caption line, e.g. the workday clock
constexpr int SectionGlyph = Qt::UserRole + 4;         // int value of ui::Glyph
constexpr int SectionRailCaption = Qt::UserRole + 5;   // caption drawn on the rail; empty means the item text

// Caption of an unread badge on the rail and on the Windows taskbar button.
inline QString unreadBadgeText(qint64 count)
{
    return count > 99 ? QStringLiteral("99+") : QString::number(count);
}

class SectionRailPainter final : public QStyledItemDelegate {
public:
    explicit SectionRailPainter(QObject *parent);
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override;
    // Horizontal space the painter takes from an item's width around the caption (row inset 2 + text inset 2, both sides).
    static constexpr int CaptionInset = 8;
    static QFont captionFont(bool active);
    static int captionWidth(const QString &caption);
    // Item width that fits the longest caption in the font the painter uses, never below minimumItemWidth.
    static int preferredItemWidth(const QStringList &captions, int minimumItemWidth);
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

} // namespace bx::ui
