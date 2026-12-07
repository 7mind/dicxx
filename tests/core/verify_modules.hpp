// What the tests of verification at run time and during constant evaluation share: the module of
// the application, and how the expected reports are put together.
//
// The module is adapted from verify_test.go of Gore (github.com/7mind/gore, MIT licence) at
// revision 742f5dd.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "core/verify_app.hpp"
#include "dicxx/dicxx.hpp"

namespace modules {

// verified_app is verifiedApp of Gore: orders need a repository and a logger; the production
// repository needs the database, and the configuration of the database exists only where the
// scene is managed.
constexpr dicxx::Module verified_app() {
    using namespace dicxx;
    return module(
        make<app::Repository>().tagged(app::Repo::prod).from<app::SqlRepository>(),
        make<app::Repository>().tagged(app::Repo::dummy).from<app::MemoryRepository>(),
        make<app::DB>(),
        make<app::DBConfig>().tagged(app::Scene::managed).from<&app::managed_config>(),
        make<app::Orders>(),
        make<app::Logger>().tagged(app::World::real).from<&app::real_logger>(),
        make<app::Logger>().tagged(app::World::mock).from<&app::mock_logger>());
}

// database_binding is the position of the binding of app::DB in verified_app.
inline constexpr std::size_t database_binding = 2;

// orders is the verification of the root that needs everything.
constexpr dicxx::Verification orders() { return dicxx::Verification().roots<app::Orders>(); }

// decimal renders a number, also during constant evaluation.
constexpr std::string decimal(std::uint64_t value) {
    constexpr std::uint64_t base = 10;
    std::string digits;
    do {
        digits.insert(digits.begin(), static_cast<char>('0' + value % base));
        value /= base;
    } while (value != 0);
    return digits;
}

// origin_in renders the position of a binding the way reports do: the file with the directory it
// is in, and the line.
constexpr std::string origin_in(std::string_view file, const dicxx::Binding& binding) {
    return std::string(file) + ":" + decimal(binding.origin().line());
}

// origin renders the position of a binding of this file.
constexpr std::string origin(const dicxx::Binding& binding) { return origin_in("core/verify_modules.hpp", binding); }

// passed is the report of a verification that examined so many pairs and found nothing.
constexpr std::string passed(std::uint64_t pairs) {
    return "verification passed: every permitted activation gives a plan (" + decimal(pairs) +
           " pairs of a key and a partial activation examined)";
}

}  // namespace modules
