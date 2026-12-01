#include "ui/special_message_painter.h"
#include "ui/row_paint_primitives.h"
#include "ui/loading_indicator.h"

#include <QDesktopServices>
#include <QListWidgetItem>
#include <QLocale>

#include <algorithm>

namespace bx::workspace {
namespace {

const auto voteInBrowser = QStringLiteral("Проголосовать в браузере");

QString anonymity(const MessagePoll &poll)
{
    if (!poll.anonymous)
        return QStringLiteral("Опрос");
    return *poll.anonymous ? QStringLiteral("Анонимный опрос") : QStringLiteral("Открытый опрос");
}

QString optionCaption(const PollOption &option)
{
    QStringList parts{option.text};
    if (option.percent >= 0)
        parts << QLocale().toString(option.percent, 'g') + QLatin1Char('%');
    if (option.votes >= 0)
        parts << QStringLiteral("Голосов: %1").arg(option.votes);
    return parts.join(QStringLiteral(" · "));
}

bool supportsVoting(const MessagePoll &poll)
{
    return !poll.closed && !poll.voted && poll.canVote && !poll.questionId.isEmpty() && !poll.options.isEmpty()
        && std::all_of(poll.options.cbegin(), poll.options.cend(), [](const PollOption &option) {
            return !option.id.isEmpty();
        });
}

QString votingStatus(const MessagePoll &poll)
{
    if (poll.closed)
        return QStringLiteral("Опрос завершён");
    if (poll.voted)
        return QStringLiteral("Вы проголосовали");
    return {};
}

struct Card {
    int height = 0;
    QVector<QRect> options;
    QVector<QRect> browser;
};

// How a block of the special message is drawn: plain text, a framed button or a bare link.
enum class Block { Text, Button, Link };

// Measurement, painting and hit testing use the same wrapping and padding.
Card layout(const QModelIndex &index, QPoint origin, int width, QPainter *painter = nullptr)
{
    Card result;
    int y = origin.y();
    const auto add = [&](const QString &text, bool bold, Block block) {
        const auto font = rowFont(ui::bodyTextPixels, bold);
        const int inset = block == Block::Button ? 8 : 1;
        const int textWidth = qMax(1, width - inset * 2);
        const int textHeight = wrappedText(text, textWidth, font);
        const QRect box(origin.x(), y, width, textHeight + (block == Block::Button ? 10 : 4));
        if (painter) {
            if (block == Block::Button)
                fill(*painter, box, QColor("#e8f1ee"), QColor("#b5cec4"), 6);
            painter->setPen(block == Block::Text ? Ink : Accent);
            wrappedText(text, textWidth, font, painter, box.topLeft() + QPoint(inset, block == Block::Button ? 5 : 2));
        }
        y = box.bottom() + 1 + 3;
        return box;
    };
    if (const auto value = index.data(SpecialMessagePainter::Poll); value.isValid()) {
        const auto poll = value.value<MessagePoll>();
        add(anonymity(poll), false, Block::Text);
        if (!poll.question.isEmpty())
            add(poll.question, true, Block::Text);
        const bool vote = supportsVoting(poll);
        for (const auto &option : poll.options)
            result.options.append(add(optionCaption(option), false, vote ? Block::Button : Block::Text));
        const auto status = votingStatus(poll);
        if (!status.isEmpty())
            add(status, false, Block::Text);
        else if (!vote && !index.data(SpecialMessagePainter::BrowserUrl).toUrl().isEmpty())
            result.browser.append(add(voteInBrowser, true, Block::Button));
    }
    // A message with nothing to show offers the portal page itself as a plain link.
    if (index.data(SpecialMessagePainter::EmptyContent).toBool()
        && !index.data(SpecialMessagePainter::BrowserUrl).toUrl().isEmpty())
        result.browser.append(add(SpecialMessagePainter::browserLinkCaption(), false, Block::Link));
    result.height = y - origin.y();
    return result;
}

} // namespace

QString SpecialMessagePainter::voiceCaption(const MessageFile &file)
{
    const auto label = QStringLiteral("Голосовое сообщение");
    if (file.durationSeconds < 0)
        return label;
    return label + QStringLiteral(" · %1:%2").arg(file.durationSeconds / 60)
                   .arg(file.durationSeconds % 60, 2, 10, QLatin1Char('0'));
}

QString SpecialMessagePainter::browserLinkCaption()
{
    return QStringLiteral("Открыть в браузере");
}

static QString accessibility(const MessagePoll &poll, bool browserAvailable)
{
    QStringList lines{anonymity(poll), poll.question};
    for (const auto &option : poll.options)
        lines << optionCaption(option);
    const auto status = votingStatus(poll);
    if (!status.isEmpty())
        lines << status;
    else if (browserAvailable && !supportsVoting(poll))
        lines << voteInBrowser;
    lines.removeAll(QString());
    return lines.join(QStringLiteral(". "));
}

void SpecialMessagePainter::updatePoll(QListWidgetItem *item, const MessagePoll &poll)
{
    auto body = item->data(Detail).toString();
    // Bitrix also supplies the question as the plain-text fallback for a vote message.
    if (!body.isEmpty() && body == poll.question) {
        body.clear();
        for (int role : {Detail, MarkupHtml, MarkupBlock, MessageLinks})
            item->setData(role, {});
    }
    QStringList text{item->data(BaseAccessibleText).toString(), body,
                     accessibility(poll, !item->data(BrowserUrl).toUrl().isEmpty())};
    text.removeAll(QString());
    item->setData(Qt::AccessibleTextRole, text.join(QStringLiteral(". ")));
    item->setData(Poll, QVariant::fromValue(poll));
}

bool SpecialMessagePainter::hasCard(const QModelIndex &index)
{
    return index.data(Poll).isValid() || index.data(EmptyContent).toBool();
}
int SpecialMessagePainter::height(const QModelIndex &index, int width)
{
    return hasCard(index) ? layout(index, {}, width).height : 0;
}

QPoint SpecialMessagePainter::origin(const QModelIndex &index, const QRect &row) const
{
    const auto bubble = rows.messageBubble(row, index);
    return bubble.topLeft() + QPoint(10, RowPainter::messageBodyTop + rows.messageHeader(index)
                                        + rows.messageContext(index));
}

void SpecialMessagePainter::paint(QPainter &p, const QModelIndex &index, const QRect &row) const
{
    if (hasCard(index))
        layout(index, origin(index, row), rows.messageBubbleWidth(row.width(), index) - 20, &p);
}

QRect SpecialMessagePainter::optionRect(const QModelIndex &index, const QRect &row, qsizetype option) const
{
    return layout(index, origin(index, row), rows.messageBubbleWidth(row.width(), index) - 20).options.value(option);
}

QRect SpecialMessagePainter::browserActionRect(const QModelIndex &index, const QRect &row) const
{
    return layout(index, origin(index, row), rows.messageBubbleWidth(row.width(), index) - 20).browser.value(0);
}

std::function<void()> SpecialMessagePainter::actionAt(const QModelIndex &index, const QRect &row, const QPoint &point) const
{
    if (!hasCard(index))
        return {};
    const auto card = layout(index, origin(index, row), rows.messageBubbleWidth(row.width(), index) - 20);
    if (std::any_of(card.browser.cbegin(), card.browser.cend(), [&](const QRect &box) { return box.contains(point); })) {
        const auto url = index.data(BrowserUrl).toUrl();
        if (url.isValid() && url.scheme() == QLatin1String("https") && !url.host().isEmpty() && url.userInfo().isEmpty())
            return [url] { QDesktopServices::openUrl(url); };
    }
    const auto poll = index.data(Poll).value<MessagePoll>();
    if (rows.m_pollVote && supportsVoting(poll)) {
        for (qsizetype i = 0; i < card.options.size(); ++i) {
            if (card.options.at(i).contains(point))
                return [vote = rows.m_pollVote, index, question = poll.questionId, option = poll.options.at(i).id] {
                    vote(index, question, option);
                };
        }
    }
    return {};
}

void SpecialMessagePainter::paintVoice(QPainter &p, const QRect &rect, const MessageFile &file) const
{
    const auto ink = rows.downloadable(file) ? Accent : Muted;
    const QPoint center(rect.left() + 18, rect.center().y());
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawEllipse(center, 15, 15);
    const bool loading = rows.previewPending(file);
    if (loading) {
        ui::paintLoadingRing(p, QRect(center - QPoint(8, 8), QSize(16, 16)), Qt::white, rows.previewAngle());
    } else {
        p.setBrush(Qt::white);
        p.drawPolygon(QPolygon{center + QPoint(-3, -6), center + QPoint(6, 0), center + QPoint(-3, 6)});
    }
    const QRect label(rect.left() + 40, rect.top(), qMax(1, rect.width() - 46), 24);
    line(p, label, loading ? QStringLiteral("Загружаем голосовое…") : voiceCaption(file), ui::bodyTextPixels, ink, true);
    const int trackY = label.bottom() + 6;
    p.setPen(QPen(QColor("#aac1b7"), 3, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(label.left(), trackY, label.right(), trackY);
    if (loading) {
        // The system player owns the playback timeline. The portal transfer has no byte-progress signal.
        const int segment = qMax(1, label.width() / 4);
        const int position = label.left() + (label.width() - segment) * qAbs(rows.previewAngle() - 180) / 180;
        p.setPen(QPen(ink, 3, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(position, trackY, position + segment - 1, trackY);
    } else {
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QPoint(label.left(), trackY), 3, 3);
    }
    p.restore();
}

void SpecialMessagePainter::paintSticker(QPainter &p, const QRect &rect, const MessageFile &file) const
{
    if (const auto *image = rows.filePreview(file)) {
        QRect target(QPoint(), image->size().scaled(rect.size(), Qt::KeepAspectRatio));
        target.moveCenter(rect.center());
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawPixmap(target, *image);
        p.restore();
    } else if (rows.previewPending(file)) {
        ui::paintLoadingRing(p, rows.mediaLoadingRing(rect, file, false), Accent, rows.previewAngle());
    } else {
        line(p, rect, QStringLiteral("Стикер"), ui::bodyTextPixels, Muted, false, Qt::AlignCenter);
    }
}

} // namespace bx::workspace
