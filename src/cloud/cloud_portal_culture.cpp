#include "cloud/cloud_portal_culture.h"

#include "cloud/cloud_module_host.h"
#include "cloud/portal_http.h"
#include "core/operation_catalog.h"
#include "core/origin_guard.h"

#include <utility>

using namespace Qt::StringLiterals;

namespace bx {
namespace {

constexpr QLatin1String kModule("culture");
// TODO(проверить на портале): the source of the culture is not checked on the portal (portal-universal-apis.md).
constexpr OperationSpec kCultureOp(QLatin1String("portal-culture"), 0, RequestPolicy::Optional,
                                   OperationAccess::Read, true, false, kModule, nullptr);
const QString kSettingsPath = u"/rest/calendar.settings.get.json"_s;

} // namespace

CloudPortalCulture::CloudPortalCulture(CloudModuleHost &host, std::function<void()> changed)
    : m_host(host), m_changed(std::move(changed))
{
}

QLatin1String CloudPortalCulture::moduleId() const
{
    return kModule;
}

void CloudPortalCulture::registerOperations(OperationCatalog &catalog)
{
    catalog.add(kCultureOp);
}

void CloudPortalCulture::apply(const PortalCulture &culture)
{
    if (culture == m_culture)
        return;
    m_culture = culture;
    if (m_changed)
        m_changed();
}

void CloudPortalCulture::reset()
{
    ++m_revision;
    m_loaded = false;
    m_loading = false;
    m_waiters.clear(); // their reads belong to the old account
    apply({});
}

void CloudPortalCulture::finish()
{
    m_loaded = true;
    m_loading = false;
    const auto waiters = std::exchange(m_waiters, {});
    for (const auto &waiter : waiters)
        waiter();
}

void CloudPortalCulture::whenLoaded(std::function<void()> then)
{
    if (m_loaded) {
        then();
        return;
    }
    m_waiters.push_back(std::move(then));
    load();
}

void CloudPortalCulture::load()
{
    if (m_loaded || m_loading)
        return;
    m_loading = true;
    const auto revision = m_revision;
    const auto url = OriginGuard(m_host.context().portalOrigin()).resolve(kSettingsPath);
    // Without the settings the client keeps its defaults (dd.MM.yyyy, the system zone and first day).
    m_host.http().webRequest(url, {}, OperationCatalog::key(kCultureOp), u"result"_s,
        PortalHttp::Handler([this, revision](const QJsonValue &result) {
            if (revision != m_revision)
                return;
            if (result.isObject())
                apply(PortalCulture::fromSettings(result.toObject()));
            finish();
        }, [this, revision](const QString &) {
            if (revision == m_revision)
                finish();
        }));
}

} // namespace bx
