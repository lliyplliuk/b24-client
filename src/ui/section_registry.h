#pragma once

#include "ui/section_descriptor.h"

#include <QVector>

namespace bx::ui {

// Ordered list of workspace sections; the order is the rail order.
class SectionRegistry {
public:
    // Rejects an empty or repeated id and a descriptor without a factory.
    bool add(SectionDescriptor descriptor);
    const QVector<SectionDescriptor> &descriptors() const { return m_descriptors; }
    int indexOf(const QString &id) const;
    // The sections this backend offers, in the same order: a section without its domain is left out.
    SectionRegistry availableFor(Backend &backend) const;

    // Alt+1…Alt+9 for the first nine sections; empty for the rest.
    static QString shortcut(int index);

private:
    QVector<SectionDescriptor> m_descriptors;
};

} // namespace bx::ui
