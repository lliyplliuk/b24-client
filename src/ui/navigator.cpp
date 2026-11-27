#include "ui/navigator.h"

#include "ui/section.h"

namespace bx::ui {

namespace {

QString handlerKey(const QString &sectionId, const QString &entityType)
{
    return sectionId + QLatin1Char('/') + entityType;
}

} // namespace

Navigator::Navigator(SectionLookup lookup, ShowSection show) : m_lookup(std::move(lookup)), m_show(std::move(show)) {}

void Navigator::addHandler(const QString &sectionId, const QString &entityType, Handler handler)
{
    m_handlers.insert(handlerKey(sectionId, entityType), std::move(handler));
}

bool Navigator::open(const NavTarget &target, const Context &context) const
{
    auto *section = m_lookup ? m_lookup(target.sectionId) : nullptr;
    const bool claimed = section && section->open(target);
    const auto handler = m_handlers.constFind(handlerKey(target.sectionId, target.entityType));
    if (!claimed && handler == m_handlers.constEnd())
        return false;
    // One rule for every target: once it is opened, its section comes to the front. A target whose
    // section id names no section (a task card, a profile dialog) leaves the screen where it is.
    const bool opened = claimed || (*handler)(target, context);
    if (opened && m_show)
        m_show(target.sectionId);
    return true;
}

} // namespace bx::ui
