#pragma once

#include <QStringList>

#include <vector>

namespace bx {

class FieldValue;

// Value of a Composite field: parts by child field code, in insertion order.
class FieldComposite {
public:
    FieldComposite();
    FieldComposite(const FieldComposite &other);
    FieldComposite &operator=(const FieldComposite &other);
    ~FieldComposite();

    void set(const QString &code, const FieldValue &value);
    FieldValue part(const QString &code) const;
    const QStringList &codes() const { return m_codes; }
    bool isEmpty() const;

    bool operator==(const FieldComposite &other) const;

private:
    QStringList m_codes;
    std::vector<FieldValue> m_values;
};

} // namespace bx
