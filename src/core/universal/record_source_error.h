#pragma once

#include <QMetaType>
#include <QString>

namespace bx {

enum class RecordSourceErrorKind {
    NotFound,      // no such record (or not readable)
    Forbidden,     // rights deny the operation
    InvalidCursor, // cursor not issued by this source
    InvalidQuery,  // sort or filter the source cannot do
    Transport,     // network, timeout, 5xx
    Portal,        // the portal answered with an error; detail carries its text
};

// A failed request. Field-level save refusals go to saveRejected, not here.
struct RecordSourceError {
    quint64 request = 0;
    QString recordId{}; // empty when the request is not about one record
    RecordSourceErrorKind kind = RecordSourceErrorKind::Portal;
    QString detail{};
};

} // namespace bx

Q_DECLARE_METATYPE(bx::RecordSourceError)
