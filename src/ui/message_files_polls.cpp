#include "ui/message_files.h"
#include "ui/history_list.h"
#include "core/backend.h"
#include "ui/special_message_painter.h"
#include "ui/workspace_presentation.h"

namespace bx::ui {

void MessageFiles::bindPolls(QListWidget *list)
{
    using workspace::SpecialMessagePainter;
    auto *delegate = static_cast<workspace::RowPainter *>(list->itemDelegate());
    delegate->setPollVoteHandler([backend = m_backend, readOnly = m_readOnly](const QModelIndex &index,
                                                                            const QString &question, const QString &answer) {
        if (!readOnly)
            backend->voteInMessage(index.data(workspace::Id).toString(), question, answer);
    });
    connect(list->model(), &QAbstractItemModel::dataChanged, list,
            [backend = m_backend, list, readOnly = m_readOnly](const QModelIndex &first, const QModelIndex &last,
                                                               const QList<int> &roles) {
        if (!roles.contains(SpecialMessagePainter::Poll))
            return;
        for (int row = first.row(); row <= last.row(); ++row) {
            const auto index = first.siblingAtRow(row);
            const auto value = index.data(SpecialMessagePainter::Poll);
            if (!value.isValid())
                continue;
            auto poll = value.value<MessagePoll>();
            if (readOnly && poll.canVote) {
                poll.canVote = false;
                SpecialMessagePainter::updatePoll(list->item(row), poll);
            } else if (poll.needsDetails) {
                backend->requestMessagePoll(index.data(workspace::ReceiptMessageId).toString());
            }
        }
    });
    const auto update = [list, delegate, readOnly = m_readOnly](const QString &id, const MessagePoll *received) {
        for (int row = 0; row < list->count(); ++row) {
            auto *item = list->item(row);
            const auto previous = item->data(SpecialMessagePainter::Poll);
            if (item->data(workspace::Id).toString() != id || !previous.isValid())
                continue;
            auto poll = received ? *received : previous.value<MessagePoll>();
            poll.canVote = received && poll.canVote && !readOnly;
            poll.needsDetails = false;
            if (auto *history = dynamic_cast<HistoryList *>(list))
                history->rememberMessagePoll(id, poll);
            SpecialMessagePainter::updatePoll(item, poll);
            emit delegate->sizeHintChanged(list->model()->index(row, 0));
        }
    };
    connect(m_backend, &Backend::messagePollUpdated, list,
            [update](const QString &id, const MessagePoll &poll) { update(id, &poll); });
    connect(m_backend, &Backend::messagePollUnavailable, list,
            [update](const QString &id) { update(id, nullptr); });
}

} // namespace bx::ui
