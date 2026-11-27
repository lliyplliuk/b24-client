#include "core/domain_registry.h"

namespace bx {

DomainRegistry::DomainRegistry(QObject *parent) : QObject(parent) {}

void DomainRegistry::add(DomainApi *api)
{
    Q_ASSERT(api);
    const QString id = api->domainId();
    Q_ASSERT_X(!m_domains.value(id), "DomainRegistry::add", "domain registered twice");
    m_domains.insert(id, api);
    connect(api, &DomainApi::failed, this, &DomainRegistry::failed);
}

DomainApi *DomainRegistry::find(QLatin1String domainId) const
{
    return m_domains.value(QString(domainId));
}

} // namespace bx
