#include "ui/section_registry.h"

namespace bx::ui {

bool SectionRegistry::add(SectionDescriptor descriptor)
{
    if (descriptor.id.isEmpty() || !descriptor.create || indexOf(descriptor.id) >= 0)
        return false;
    m_descriptors.append(std::move(descriptor));
    return true;
}

int SectionRegistry::indexOf(const QString &id) const
{
    for (int i = 0; i < m_descriptors.size(); ++i) {
        if (m_descriptors.at(i).id == id)
            return i;
    }
    return -1;
}

SectionRegistry SectionRegistry::availableFor(Backend &backend) const
{
    SectionRegistry offered;
    for (const auto &descriptor : m_descriptors) {
        if (!descriptor.available || descriptor.available(backend))
            offered.m_descriptors.append(descriptor);
    }
    return offered;
}

QString SectionRegistry::shortcut(int index)
{
    if (index < 0 || index >= 9)
        return {};
    return QStringLiteral("Alt+%1").arg(index + 1);
}

} // namespace bx::ui
