#include "core/operation_catalog.h"

#include <QDebug>

namespace bx {
namespace {

// A final id consumes the rest of the key. Escape interior ids, and every id of a generic
// prefix whose first segment could otherwise select a more specific operation.
bool needsEscaping(const OperationSpec &spec, int index)
{
    return index + 1 < spec.idCount || spec.escapeIds;
}

QString escapeId(QString id)
{
    return id.replace(QLatin1Char('%'), QLatin1String("%25"))
             .replace(QLatin1Char(':'), QLatin1String("%3A"));
}

QString unescapeId(QString id)
{
    return id.replace(QLatin1String("%3A"), QLatin1String(":"))
             .replace(QLatin1String("%25"), QLatin1String("%"));
}

} // namespace

const OperationCatalog &OperationCatalog::builtin()
{
    static const OperationCatalog catalog = withBuiltins();
    return catalog;
}

OperationCatalog OperationCatalog::withBuiltins()
{
    OperationCatalog catalog;
    for (int kind = static_cast<int>(OperationKind::Unknown) + 1; kind < static_cast<int>(OperationKind::Count); ++kind)
        catalog.add(operationSpec(static_cast<OperationKind>(kind)));
    return catalog;
}

bool OperationCatalog::add(const OperationSpec &spec)
{
    if (spec.prefix.isEmpty() || spec.idCount < 0 || find(spec.prefix)) {
        qWarning("OperationCatalog: rejected operation prefix '%s'", spec.prefix.data());
        return false;
    }
    m_specs.push_back(&spec);
    return true;
}

const OperationSpec *OperationCatalog::find(QLatin1String prefix) const
{
    for (const auto *spec : m_specs) {
        if (spec->prefix == prefix)
            return spec;
    }
    return nullptr;
}

ParsedOperation OperationCatalog::parse(const QString &key) const
{
    const OperationSpec *match = nullptr;
    for (const auto *spec : m_specs) {
        if (spec->idCount == 0) {
            if (key == spec->prefix)
                return {spec->kind, {}, spec};
        } else if ((!match || spec->prefix.size() > match->prefix.size()) && key.startsWith(spec->prefix)) {
            match = spec;
        }
    }
    if (!match)
        return {};

    QStringList ids;
    qsizetype start = match->prefix.size();
    for (int i = 0; i < match->idCount; ++i) {
        const auto end = i + 1 == match->idCount ? key.size() : key.indexOf(QLatin1Char(':'), start);
        if (end < 0)
            return {};
        const auto id = key.mid(start, end - start);
        ids.append(needsEscaping(*match, i) ? unescapeId(id) : id);
        start = end + 1;
    }
    return {match->kind, ids, match};
}

QString OperationCatalog::key(const OperationSpec &spec, const QStringList &ids)
{
    QString key(spec.prefix);
    for (int i = 0; i < spec.idCount && i < ids.size(); ++i) {
        if (i > 0)
            key += QLatin1Char(':');
        key += needsEscaping(spec, i) ? escapeId(ids.at(i)) : ids.at(i);
    }
    return key;
}

} // namespace bx
