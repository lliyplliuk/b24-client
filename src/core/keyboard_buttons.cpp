#include "core/keyboard_buttons.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace bx {
namespace {

QJsonValue member(const QJsonObject &object, const char *key)
{
    for (auto it = object.begin(); it != object.end(); ++it)
        if (it.key().compare(QLatin1String(key), Qt::CaseInsensitive) == 0)
            return it.value();
    return QJsonValue::Undefined;
}

QString text(const QJsonObject &object, std::initializer_list<const char *> keys)
{
    for (const auto *key : keys) {
        const auto value = member(object, key);
        QString result;
        if (value.isBool())
            result = value.toBool() ? QStringLiteral("Y") : QStringLiteral("N");
        else if (value.isDouble())
            result = QString::number(value.toInteger());
        else
            result = value.toString();
        if (!result.isEmpty())
            return result;
    }
    return {};
}

struct Collector {
    KeyboardButtons result;
    bool breakPending = false;

    // Recursion follows the structure of the input; a string is parsed as JSON once.
    void add(const QJsonValue &json, bool allowString)
    {
        if (json.isString()) {
            if (!allowString)
                return;
            const auto parsed = QJsonDocument::fromJson(json.toString().toUtf8());
            if (parsed.isArray())
                add(parsed.array(), false);
            else if (parsed.isObject())
                add(parsed.object(), false);
        } else if (json.isArray()) {
            bool first = true;
            for (const auto &item : json.toArray()) {
                if (item.isArray() && !first && !result.isEmpty())
                    breakPending = true;
                first = false;
                add(item, false);
            }
        } else if (json.isObject()) {
            addObject(json.toObject());
        }
    }

    void addObject(const QJsonObject &object)
    {
        const auto title = text(object, {"title", "text"});
        if (title.isEmpty()) {
            if (text(object, {"type"}).compare(QLatin1String("NEWLINE"), Qt::CaseInsensitive) == 0) {
                breakPending = !result.isEmpty();
            } else {
                add(member(object, "buttons"), false);
            }
            return;
        }
        KeyboardButton button;
        button.title = title;
        button.type = text(object, {"type"});
        button.command = text(object, {"command"});
        button.commandParams = text(object, {"command_params", "commandParams"});
        button.value = text(object, {"value"});
        button.background = text(object, {"bg_color", "background"});
        button.foreground = text(object, {"text_color", "foreground"});
        const auto disabled = text(object, {"disabled"});
        button.disabled = disabled == QLatin1String("Y");
        button.newRow = breakPending;
        breakPending = false;
        result.append(std::move(button));
    }
};

} // namespace

KeyboardButtons decodeKeyboardButtons(const QJsonValue &json)
{
    Collector collector;
    collector.add(json, true);
    return collector.result;
}

} // namespace bx
