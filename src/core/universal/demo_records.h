#pragma once

#include "core/universal/entity_schema.h"
#include "core/universal/record.h"

#include <QVector>

namespace bx {

// Demo entity for the universal list, card and form: one field of every FieldType (several hidden
// by default), title "title". Data for tests and screenshot tests through MemoryRecordSource.
EntitySchema demoRecordSchema();
// Five records filling the fields in different ways: empty values, several values, colours.
QVector<Record> demoRecords(const EntitySchema &schema);

} // namespace bx
