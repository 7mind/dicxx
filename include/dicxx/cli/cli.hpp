// dicxx::cli parses the command line of an application that has several entrypoints, called roles.
// It is a port of the parser of the distage role launcher and gives the same results. This header
// includes all of it; dicxx/dicxx.hpp does not include it.
//
// After the package cli of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal
// Mind) at revision 742f5dd.
//
// Syntax:
//
//     [OPTION...] [ROLE...]
//
//     OPTION is one of
//       --flag-name
//       --value-name=value
//       -flag
//       -name value
//
//     ROLE is :role-name [OPTION...] [--] [<role-argument>...]
//
// For example:
//
//     app -u repo:dummy --log-format=json :api --listen=:8080 :convert -- input.txt output.jpg
//
// What precedes the first role belongs to the application; every role has options and free
// arguments of its own. A role may be named once.
//
// parse applies the rules of the syntax and nothing more: it does not know which options exist.
// Which options an application or a role accepts is declared with a ParserDef; ParserDef::check
// compares parsed arguments with it, and make_docs renders the help.
#pragma once

#include "dicxx/cli/args.hpp"
#include "dicxx/cli/check.hpp"
#include "dicxx/cli/format.hpp"
#include "dicxx/cli/parser.hpp"
#include "dicxx/cli/schema.hpp"
