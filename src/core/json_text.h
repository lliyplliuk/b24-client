#pragma once

#include <QJsonValue>
#include <QString>

namespace bx {

// Portal ids arrive as numbers or strings; both read as the same text.
inline QString jsonText(const QJsonValue &value)
{
    if (value.isDouble())
        return QString::number(value.toInteger());
    return value.toString();
}

} // namespace bx
