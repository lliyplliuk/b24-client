#pragma once

#include "core/operations.h"

#include <QLatin1String>
#include <QString>
#include <QStringList>
#include <vector>

namespace bx {

// What a request does to the portal. Reads repeat after transient failures
// (tunables::kReadRetryDelaysMs); changes never repeat on their own; service requests
// (pull config, session upkeep) have their own recovery.
enum class OperationAccess { Read, Change, Service };

// One operation of the catalog. Every field is spelled out by the declaration; there are no defaults.
struct OperationSpec {
    QLatin1String prefix;       // key prefix, unique in a catalog
    int idCount;                // identifiers after the prefix, separated by ':'
    RequestPolicy policy;
    OperationAccess access;
    bool shared;                // a duplicate buffered read joins the request in flight
    bool escapeIds;             // escape every id, not only interior ones (a generic prefix of longer ones)
    QLatin1String owner;        // CloudModule::moduleId(); empty — the backend itself
    const char *errorHint;      // UTF-8 suffix for failure details; nullptr — none
    OperationKind kind;         // built-in operations only; Unknown for module operations

    constexpr OperationSpec(QLatin1String prefix, int idCount, RequestPolicy policy, OperationAccess access,
                            bool shared, bool escapeIds, QLatin1String owner, const char *errorHint,
                            OperationKind kind = OperationKind::Unknown)
        : prefix(prefix), idCount(idCount), policy(policy), access(access), shared(shared),
          escapeIds(escapeIds), owner(owner), errorHint(errorHint), kind(kind) {}

    QString hint() const { return errorHint ? QString::fromUtf8(errorHint) : QString(); }
};

// Registry of operation keys and their request policies. The built-in OperationKind table is
// loaded first; cloud modules add their own operations (CloudModule::registerOperations).
class OperationCatalog {
public:
    // Built-in operations only.
    static const OperationCatalog &builtin();
    static OperationCatalog withBuiltins();

    // The spec must outlive the catalog (a module constant). A duplicate prefix is rejected.
    bool add(const OperationSpec &spec);
    // The longest matching prefix wins; operations without ids match the whole key.
    ParsedOperation parse(const QString &key) const;
    const OperationSpec *find(QLatin1String prefix) const;
    const std::vector<const OperationSpec *> &specs() const { return m_specs; }

    static QString key(const OperationSpec &spec, const QStringList &ids = {});

private:
    std::vector<const OperationSpec *> m_specs;
};

} // namespace bx
