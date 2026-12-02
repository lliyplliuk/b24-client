#include "ui/workspace_viewed_by_line.h"

#include "ui/workspace_row_style.h"

#include <QFontMetrics>
#include <QListWidget>
#include <QListWidgetItem>

namespace bx::workspace {

namespace {

const QString &viewedWord()
{
    static const QString word = QStringLiteral("Просмотрено");
    return word;
}

const QString &viewedGlyph()
{
    // The same double check that marks a read message in the delivery line.
    static const QString glyph = QStringLiteral("✓✓");
    return glyph;
}

} // namespace

ViewedByLine::ViewedByLine(const MessageViewersInfo &viewers) : m_viewers(viewers)
{
}

ViewedByLine ViewedByLine::fromVariant(const QVariant &value)
{
    if (!value.isValid())
        return {};
    return ViewedByLine(value.value<MessageViewersInfo>());
}

QString ViewedByLine::caption() const
{
    if (!visible())
        return {};
    auto caption = viewedWord();
    const auto name = firstName();
    if (!name.isEmpty())
        caption += QStringLiteral(": ") + name;
    if (hasMore())
        caption += QStringLiteral(" и ") + moreText();
    return caption;
}

QString ViewedByLine::moreText() const
{
    if (!hasMore())
        return {};
    return QStringLiteral("ещё %1").arg(others());
}

ViewedByLineLayout layoutViewedByLine(const ViewedByLine &line, const QRect &area, const QFont &font)
{
    ViewedByLineLayout result;
    if (!line.visible() || area.isEmpty())
        return result;
    const QFontMetrics metrics(font);
    const int height = metrics.height();
    const int top = area.top() + qMax(0, (area.height() - height) / 2);
    const auto width = [&metrics](const QString &text) { return metrics.horizontalAdvance(text); };
    const auto prefix = viewedGlyph() + QLatin1Char(' ') + viewedWord();
    const auto namePrefix = prefix + QStringLiteral(": ");
    const auto more = line.moreText();
    // The «ещё N» is always visible: the name gives way when the line is narrow.
    const int tailWidth = more.isEmpty() ? 0 : width(QStringLiteral(" и ") + more);
    const auto name = line.firstName();
    QString shownName;
    if (!name.isEmpty()) {
        const int room = area.width() - width(namePrefix) - tailWidth;
        if (room > 0)
            shownName = metrics.elidedText(name, Qt::ElideRight, room);
    }
    result.plain = prefix + (shownName.isEmpty() ? QString() : QStringLiteral(": ") + shownName)
        + (more.isEmpty() ? QString() : QStringLiteral(" и "));
    result.more = more;
    result.plainRect = QRect(area.left(), top, width(result.plain), height);
    result.nameRect = shownName.isEmpty() ? QRect()
        : QRect(area.left() + width(namePrefix), top, width(shownName), height);
    result.moreRect = result.more.isEmpty() ? QRect()
        : QRect(result.plainRect.right() + 1, top, width(result.more), height);
    return result;
}

void applyViewedByName(QListWidget *history, const QString &messageId, const QString &name)
{
    if (!history || messageId.isEmpty() || name.isEmpty())
        return;
    for (int row = 0; row < history->count(); ++row) {
        auto *item = history->item(row);
        if (item->data(ReceiptMessageId).toString() != messageId)
            continue;
        auto viewers = item->data(MessageViewersLine).value<MessageViewersInfo>();
        if (viewers.count <= 0 || viewers.firstName == name)
            return;
        viewers.firstName = name;
        viewers.named = true;
        item->setData(MessageViewersLine, QVariant::fromValue(viewers));
        return;
    }
}

void applyViewedByCount(QListWidget *history, const QString &messageId, int count)
{
    if (!history || messageId.isEmpty() || count <= 0)
        return;
    for (int row = 0; row < history->count(); ++row) {
        auto *item = history->item(row);
        if (item->data(ReceiptMessageId).toString() != messageId)
            continue;
        const auto stored = item->data(MessageViewersLine);
        auto viewers = stored.value<MessageViewersInfo>();
        // A personal chat names nobody: the flag of the row stands.
        viewers.named = stored.isValid() ? viewers.named : true;
        viewers.count = count;
        item->setData(MessageViewersLine, QVariant::fromValue(viewers));
        return;
    }
}

} // namespace bx::workspace
