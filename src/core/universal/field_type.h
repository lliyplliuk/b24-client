#pragma once

namespace bx {

// One internal set of field types; every portal dialect (crm.item.fields, userfieldconfig, Rest
// Integration View, REST v3, EntityEditor JSON) maps onto it. Taken from the portal's mobile field
// model mobile/lib/Field/Type/*. Opaque stays last.
enum class FieldType {
    String,
    Text,
    Integer,
    Double,
    Boolean,
    Date,
    DateTime,
    Money,
    Url,
    Address,
    File,
    Enumeration,
    User,
    Department,
    EntityLink,
    Status,
    Category,
    IblockElement,
    IblockSection,
    HlblockElement,  // userfield "hlblock": element of a highload block (settings: hlblockId)
    Html,
    Multifield,      // phones, e-mails, sites, messengers: items {id, valueType, value}; FieldDescriptor::subtype says which
    Client,          // CRM client bindings: an ordered list of company / contact links
    ResourceBooking, // userfield "resourcebooking": resource or user, time slot, service
    Composite,       // nested object with known parts (Rest View "datatype", OpenAPI "object"); FieldDescriptor::children
    Opaque,          // type not recognised: shown as text, never edited; FieldDescriptor::portalType keeps the code
};

} // namespace bx
