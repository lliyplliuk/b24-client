#pragma once

#include "core/universal/field_descriptor.h"
#include "core/universal/field_value.h"
#include "core/universal/record_rights.h"

#include <QHash>
#include <QMetaType>

namespace bx {

// One entity record: id, values by field code and rights. Values pass FieldValue::check on write.
class Record {
public:
    QString id;
    RecordRights rights;

    bool set(const FieldDescriptor &field, const FieldValue &value);
    void remove(const QString &code) { m_values.remove(code); }
    FieldValue value(const QString &code) const { return m_values.value(code); }
    bool has(const QString &code) const { return m_values.contains(code); }
    const QHash<QString, FieldValue> &values() const { return m_values; }

private:
    QHash<QString, FieldValue> m_values;
};

} // namespace bx

Q_DECLARE_METATYPE(bx::Record)
