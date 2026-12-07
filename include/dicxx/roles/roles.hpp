// dicxx::roles runs an application that has several entrypoints, called roles, and lets every
// launch choose which of them to run. It is the counterpart of the role launcher of
// distage-framework. This header includes all of it; dicxx/dicxx.hpp does not include it, so an
// application that launches no roles does not pay for it.
//
// After the package roles of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal
// Mind) at revision 742f5dd.
//
// A role is a component that is started from the command line. There are two kinds: a task does
// its work and ends, a service keeps running until the application is stopped. Both are ordinary
// classes with a member function start; see task_type and service_type. The roles are declared
// beside the module that binds their components:
//
//     constexpr dicxx::Module shop_module() {
//         using namespace dicxx;
//         return module(make<Migration>(), make<ApiServer>(), make<Database>().tagged(Repo::prod).from<Postgres>(),
//                       make<Database>().tagged(Repo::dummy).from<InMemory>());
//     }
//
//     constexpr roles::Roles shop_roles() {
//         return roles::Roles(roles::task<Migration>(roles::Descriptor{.id = "migrate"}),
//                             roles::service<ApiServer>(roles::Descriptor{.id = "api", .doc = "serve the HTTP API"}),
//                             roles::bundled());   // :help, :all-tasks, :all-roles
//     }
//
//     constexpr roles::App shop() {
//         return roles::App{.name = "shop", .module = shop_module(), .roles = shop_roles()};
//     }
//
// One call in main launches whatever the command line asks for:
//
//     int main(int argc, char** argv) { return roles::main(shop(), argc, argv); }
//
//     shop -u repo:dummy :migrate :api --listen=:8080
//
// The roles named on the command line are the roots of one plan, so the components that several
// roles use exist once, and what no selected role needs is not constructed. Tasks run first, in
// the order of the command line; then the services are started. When the process receives SIGINT
// or SIGTERM, the services are stopped in the reverse order and the components end.
//
// The command line has the syntax of dicxx::cli. The options of the launcher are -u axis:choice
// (repeatable), which selects a choice on an axis of the application, -ll for the level of the log
// and -lf for its format. Options that are not declared, by the launcher, by the application or by
// a role, are errors.
//
// App::check verifies, without starting anything, that every role can be assembled under every
// activation, and check_static does so inside a static_assert.
//
// Of the headers below, main.hpp needs POSIX for the signals; the others are standard C++.
#pragma once

#include "dicxx/roles/activation.hpp"
#include "dicxx/roles/bundled.hpp"
#include "dicxx/roles/check.hpp"
#include "dicxx/roles/info.hpp"
#include "dicxx/roles/launcher.hpp"
#include "dicxx/roles/logger.hpp"
#include "dicxx/roles/main.hpp"
#include "dicxx/roles/role.hpp"
