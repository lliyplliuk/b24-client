#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace bx {

// Format constraints exactly as the portal declares them (OpenAPI, userfield settings, Rest View).
// Absent means "no constraint known"; the client never invents one.
struct FieldFormat {
    std::optional<int> minLength;  // String, Text, Url: characters
    std::optional<int> maxLength;
    QString pattern{};             // regular expression the whole text must match
    std::optional<double> minimum; // Integer, Double
    std::optional<double> maximum;
    std::optional<int> precision;  // Double: digits after the decimal point
    std::optional<int> minItems;   // multiple fields
    std::optional<int> maxItems;
    std::optional<qint64> maxFileSize; // File: bytes
    QStringList fileExtensions{};      // File: allowed extensions without the dot
};

} // namespace bx
