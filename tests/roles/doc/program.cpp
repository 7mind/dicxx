// The application that docs/roles.md shows, as a program: the pieces of the document in the order
// in which a translation unit needs them.
#include <expected>
#include <string>

#include "dicxx/roles/roles.hpp"

namespace {

#include "components.inc"

#include "app.inc"

#include "check.inc"

}  // namespace

#include "main.inc"
