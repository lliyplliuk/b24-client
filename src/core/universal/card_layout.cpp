#include "core/universal/card_layout.h"

#include <QSet>

namespace bx {

CardLayout CardLayout::fromSchema(const EntitySchema &schema)
{
    CardSection main{mainSectionId(), QStringLiteral("Основное")};
    for (const FieldDescriptor &field : schema.fields)
        if (field.code != schema.titleField)
            main.fields << field.code;
    CardLayout layout;
    if (!main.fields.isEmpty())
        layout.sections.append(main);
    return layout;
}

CardLayout CardLayout::resolved(const EntitySchema &schema) const
{
    CardLayout out;
    QSet<QString> placed;
    int otherIndex = -1;
    for (const CardSection &section : sections) {
        CardSection fitted{section.id, section.title, {}, section.collapsed};
        for (const QString &code : section.fields) {
            if (placed.contains(code) || !schema.field(code))
                continue;
            placed.insert(code);
            fitted.fields << code;
        }
        if (section.id == otherSectionId() && otherIndex < 0) {
            otherIndex = int(out.sections.size());
            out.sections.append(fitted);
        } else if (!fitted.fields.isEmpty()) {
            out.sections.append(fitted);
        }
    }
    QStringList rest;
    for (const FieldDescriptor &field : schema.fields)
        if (field.code != schema.titleField && !placed.contains(field.code))
            rest << field.code;
    if (otherIndex >= 0) {
        out.sections[otherIndex].fields << rest;
        if (out.sections.at(otherIndex).fields.isEmpty())
            out.sections.removeAt(otherIndex);
    } else if (!rest.isEmpty()) {
        out.sections.append(CardSection{otherSectionId(), QStringLiteral("Прочее"), rest});
    }
    return out;
}

const CardSection *CardLayout::section(const QString &id) const
{
    for (const CardSection &candidate : sections)
        if (candidate.id == id)
            return &candidate;
    return nullptr;
}

QString CardLayout::sectionOf(const QString &code) const
{
    for (const CardSection &candidate : sections)
        if (candidate.fields.contains(code))
            return candidate.id;
    return QString();
}

} // namespace bx
