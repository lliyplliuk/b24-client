#pragma once

#include "core/domain_api.h"

#include <QHash>
#include <QPointer>

namespace bx {

// Domains a backend offers, by domain id. A new section adds its domain here instead of growing
// Backend. find() returning nullptr means the section is unavailable for this backend.
class DomainRegistry final : public QObject {
    Q_OBJECT
public:
    explicit DomainRegistry(QObject *parent = nullptr);

    // Not owned: the backend keeps the implementation alive (a cloud module, a demo child object).
    void add(DomainApi *api);
    DomainApi *find(QLatin1String domainId) const;
    template<typename Api>
    Api *get() const { return qobject_cast<Api *>(find(Api::id)); }

signals:
    // Relays every registered domain's failure.
    void failed(const QString &operation, const QString &detail);

private:
    QHash<QString, QPointer<DomainApi>> m_domains;
};

} // namespace bx
