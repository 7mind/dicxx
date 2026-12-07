// The application that docs/roles.md shows, as a program: the pieces of the document in the order
// in which a translation unit needs them.
//
// The application is that of roles/example_test.go of Gore (github.com/7mind/gore, MIT licence,
// Copyright (c) 2026 Septimal Mind) at revision 742f5dd.
#include <expected>
#include <string>

#include "dicxx/roles/roles.hpp"

namespace {

#include "components.inc"

#include "app.inc"

#include "check.inc"

}  // namespace

#include "main.inc"
