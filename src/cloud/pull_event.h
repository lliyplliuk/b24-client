#pragma once

#include <QJsonObject>
#include <QString>

namespace bx {

// One decoded pull message: {module_id, command, params, extra} plus the socket message id.
struct PullEvent {
    QString module;
    QString command;
    QJsonObject params;
    QJsonObject extra;
    QString messageId;
};

} // namespace bx
