#pragma once

#include "core/universal/card_section.h"
#include "core/universal/entity_schema.h"

#include <QMetaType>
#include <QVector>

namespace bx {

// How a record card groups and orders fields. Either the default one made from the schema (one
// section, every field in schema order) or one a dialect decoded (crm.item.details.configuration,
// mobile EntityEditor; later). A layout is always shown resolved against the schema: see resolved().
// The title field is shown in the card header, so it is placed in a section only when the layout
// names it explicitly.
class CardLayout {
public:
    static QString mainSectionId() { return QStringLiteral("main"); }
    static QString otherSectionId() { return QStringLiteral("other"); }

    QVector<CardSection> sections{};

    // One section «Основное» with every field of the schema in schema order except the title field.
    static CardLayout fromSchema(const EntitySchema &schema);

    // The layout fitted to the schema: codes the schema does not know and repeated codes (the first
    // one wins) are dropped, sections left without fields are dropped, and fields of the schema the
    // layout does not name (the title field aside) go to a last section «Прочее» in schema order.
    // A section the layout calls "other" itself receives them at its end.
    CardLayout resolved(const EntitySchema &schema) const;

    bool isEmpty() const { return sections.isEmpty(); }
    const CardSection *section(const QString &id) const;
    // The id of the section showing the field; empty when no section shows it.
    QString sectionOf(const QString &code) const;

    bool operator==(const CardLayout &other) const { return sections == other.sections; }
};

} // namespace bx

Q_DECLARE_METATYPE(bx::CardLayout)
