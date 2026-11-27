#pragma once

#include "core/universal/field_error.h"

#include <QString>

namespace bx::ui {

// What the form says about one field error: the portal's (or editor's) own text when there is one,
// otherwise a plain phrase for the kind. An error of the whole record (empty field) reads as such.
QString fieldErrorText(const FieldError &error);

} // namespace bx::ui
