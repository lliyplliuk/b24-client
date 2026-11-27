#pragma once

#include "core/universal/field_format.h"
#include "core/universal/field_option.h"
#include "core/universal/field_type.h"

#include <QStringList>
#include <QVariantMap>
#include <QVector>

#include <vector>

namespace bx {

// When a field must be filled. Rest Integration View has REQ_ADD / REQ_UPD besides REQ.
enum class FieldRequirement { Optional, Always, OnCreate, OnUpdate };

struct FieldDescriptor {
    QString code;  // "stageId", "UF_CRM_123"
    QString title; // may be empty: Rest Integration View gives none; see displayTitle, EntitySchema::resolveTitles
    FieldType type = FieldType::Opaque;
    QString portalType{}; // type code exactly as the portal sent it ("crm_status", "rest_42_x")
    QString subtype{};    // refines the type: Multifield "phone" / "email" / "web" / "im"
    bool multiple = false;
    FieldRequirement required = FieldRequirement::Optional;
    bool readOnly = false;
    bool immutable = false;  // set only on creation
    bool hidden = false;     // HID / not shown in forms by default
    bool filterable = false;
    bool sortable = false;
    QVector<FieldOption> options{};    // Enumeration, Status, Category
    QString optionsSource{};           // dictionary the options come from: "crm.status:DEAL_STAGE_5"
    QVector<FieldOption> valueTypes{}; // Multifield: allowed value types (WORK, MOBILE…)
    QStringList linkEntityTypes{};     // EntityLink, Client: "crm:contact", "crm:company"
    QStringList sourceFields{};        // portal fields behind this one: Money {"opportunity", "currencyId"}
    std::vector<FieldDescriptor> children{}; // Composite: its parts
    FieldFormat format{};
    QVariantMap settings{};            // other type specifics kept as the portal sent them

    bool isRequired(bool creating) const
    {
        return required == FieldRequirement::Always
            || (creating ? required == FieldRequirement::OnCreate : required == FieldRequirement::OnUpdate);
    }
    bool editable() const { return !readOnly && type != FieldType::Opaque; }
    QString displayTitle() const { return title.isEmpty() ? code : title; }
    const FieldOption *option(const QString &id) const { return find(options, id); }
    const FieldOption *valueType(const QString &id) const { return find(valueTypes, id); }
    const FieldDescriptor *child(const QString &childCode) const
    {
        for (const FieldDescriptor &candidate : children)
            if (candidate.code == childCode)
                return &candidate;
        return nullptr;
    }

private:
    static const FieldOption *find(const QVector<FieldOption> &list, const QString &id)
    {
        for (const FieldOption &candidate : list)
            if (candidate.id == id)
                return &candidate;
        return nullptr;
    }
};

} // namespace bx
