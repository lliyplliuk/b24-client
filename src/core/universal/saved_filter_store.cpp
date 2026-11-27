#include "core/universal/saved_filter_store.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>

#include <utility>

namespace bx {

namespace {

QSettings preferences()
{
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("bitrix24-client"),
                     QStringLiteral("bitrix24-client"));
}

int indexOf(const QVector<SavedFilter> &sets, const QString &name)
{
    for (int i = 0; i < sets.size(); ++i)
        if (sets.at(i).name.compare(name, Qt::CaseInsensitive) == 0)
            return i;
    return -1;
}

} // namespace

QVector<SavedFilter> SavedFilterStore::all() const
{
    QVector<SavedFilter> sets;
    if (m_key.isEmpty())
        return sets;
    const QJsonDocument document = QJsonDocument::fromJson(preferences().value(m_key).toString().toUtf8());
    for (const QJsonValue &entry : document.array()) {
        const QJsonObject object = entry.toObject();
        SavedFilter set;
        set.name = object.value(QStringLiteral("name")).toString();
        set.portalId = object.value(QStringLiteral("portalId")).toString();
        for (const QJsonValue &condition : object.value(QStringLiteral("conditions")).toArray()) {
            const FilterCondition read = FilterCondition::fromJson(condition.toObject());
            if (!read.field.isEmpty())
                set.conditions.append(read);
        }
        if (!set.name.isEmpty() && !set.conditions.isEmpty() && indexOf(sets, set.name) < 0)
            sets.append(std::move(set));
    }
    return sets;
}

void SavedFilterStore::write(const QVector<SavedFilter> &sets) const
{
    QJsonArray array;
    for (const SavedFilter &set : sets) {
        QJsonArray conditions;
        for (const FilterCondition &condition : set.conditions)
            conditions.append(condition.toJson());
        array.append(QJsonObject{{QStringLiteral("name"), set.name},
                                 {QStringLiteral("portalId"), set.portalId},
                                 {QStringLiteral("conditions"), conditions}});
    }
    auto settings = preferences();
    if (array.isEmpty())
        settings.remove(m_key);
    else
        settings.setValue(m_key, QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)));
}

QStringList SavedFilterStore::names() const
{
    QStringList out;
    for (const SavedFilter &set : all())
        out << set.name;
    return out;
}

SavedFilter SavedFilterStore::find(const QString &name) const
{
    const QVector<SavedFilter> sets = all();
    const int at = indexOf(sets, name.trimmed());
    return at < 0 ? SavedFilter() : sets.at(at);
}

bool SavedFilterStore::save(const QString &name, const QVector<FilterCondition> &conditions)
{
    const QString trimmed = name.trimmed();
    if (m_key.isEmpty() || trimmed.isEmpty() || conditions.isEmpty())
        return false;
    QVector<SavedFilter> sets = all();
    const int at = indexOf(sets, trimmed);
    if (at >= 0)
        sets[at].conditions = conditions;
    else
        sets.append({trimmed, conditions});
    write(sets);
    return true;
}

bool SavedFilterStore::rename(const QString &name, const QString &newName)
{
    const QString trimmed = newName.trimmed();
    QVector<SavedFilter> sets = all();
    const int at = indexOf(sets, name);
    if (at < 0 || trimmed.isEmpty() || !sets.at(at).portalId.isEmpty())
        return false;
    // Only a change of letter case may keep the same name.
    if (const int other = indexOf(sets, trimmed); other >= 0 && other != at)
        return false;
    sets[at].name = trimmed;
    write(sets);
    return true;
}

bool SavedFilterStore::remove(const QString &name)
{
    QVector<SavedFilter> sets = all();
    const int at = indexOf(sets, name);
    if (at < 0 || !sets.at(at).portalId.isEmpty())
        return false;
    sets.removeAt(at);
    write(sets);
    return true;
}

} // namespace bx
