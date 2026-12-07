// Verification during constant evaluation: verify_static inside static_assert, for modules that
// pass and for modules that fail in each way, and the same verifications at run time.
//
// The expected reports are what Gore (github.com/7mind/gore, MIT licence) at revision 742f5dd
// reports for the same modules, in the renderings of C++: its verify_test.go for the application,
// and runs of its verifier on the other modules.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "core/verify_app.hpp"
#include "core/verify_modules.hpp"
#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;
using app::Repo;
using app::Scene;
using app::World;
using modules::passed;

// at renders the position of a binding of this file the way reports do.
constexpr std::string at(const Binding& binding) { return modules::origin_in("core/static_verify_test.cpp", binding); }

// has reports whether a text contains another. It compares characters: std::string_view::find
// compares addresses, which is not a constant expression for static text under every set of flags
// (see docs/upstream-reference.md).
constexpr bool has(std::string_view text, std::string_view part) {
    for (std::size_t start = 0; start + part.size() <= text.size(); ++start) {
        if (text.substr(start, part.size()) == part) {
            return true;
        }
    }
    return false;
}

constexpr bool ends_with(std::string_view text, std::string_view end) {
    return text.size() >= end.size() && text.substr(text.size() - end.size()) == end;
}

// ---- a module function, a module value, a closure ----

constexpr Verification permitted_orders() { return modules::orders().exclude(Repo::prod, Scene::provided); }

constexpr StaticReport by_function = verify_static(modules::verified_app, permitted_orders());
static_assert(by_function.ok, by_function.message);
static_assert(by_function);
static_assert(by_function.message == passed(10));

constexpr StaticReport by_value = verify_static(modules::verified_app(), permitted_orders());
static_assert(by_value.ok, by_value.message);
static_assert(by_value.message == by_function.message);

constexpr StaticReport by_closure = verify_static([] { return modules::verified_app(); }, permitted_orders());
static_assert(by_closure.ok, by_closure.message);
static_assert(by_closure.message == by_function.message);

// one module value serves several verifications of one constant evaluation
consteval bool one_module_is_verified_twice() {
    const Module application = modules::verified_app();
    const StaticReport permitted = verify_static(application, permitted_orders());
    const StaticReport everything = verify_static(application, modules::orders());
    return permitted.ok && !everything.ok && !static_cast<bool>(everything);
}
static_assert(one_module_is_verified_twice());

// ---- the scenarios ----
//
// A scenario is a module, a verification, the verdict, and the whole report. Each is verified
// during constant evaluation, here, and at run time, in the test below.

struct Missing {
    static constexpr Module build() { return modules::verified_app(); }
    static constexpr Verification verification() { return modules::orders(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module& module) {
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "missing binding: app::DBConfig\n"
               "    path: app::Orders -> app::Repository -> app::DB -> app::DBConfig\n"
               "    needed by:\n"
               "        make app::DB := app::DB(app::DBConfig) -> app::DB (" +
               modules::origin(module.bindings()[modules::database_binding]) +
               ")\n"
               "    under: repo:prod, scene:provided\n"
               "    counterexample: repo:prod, scene:provided, world:real";
    }
};

struct Excluded {
    static constexpr Module build() { return modules::verified_app(); }
    static constexpr Verification verification() { return permitted_orders(); }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(10); }
};

struct OneChoiceExcluded {
    static constexpr Module build() { return modules::verified_app(); }
    static constexpr Verification verification() { return modules::orders().exclude(Repo::prod); }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(6); }
};

struct Provided {
    static constexpr Module build() { return modules::verified_app(); }
    static constexpr Verification verification() { return modules::orders().provided<app::DBConfig>(); }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(11); }
};

struct AnotherRoot {
    static constexpr Module build() { return modules::verified_app(); }
    static constexpr Verification verification() { return Verification().roots<app::Logger>(); }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(3); }
};

// The counterexample of a defect that every activation has is the first activation.
struct RootWithoutBinding {
    static constexpr Module build() { return modules::verified_app(); }
    static constexpr Verification verification() { return Verification().roots<app::Logger, app::Request>(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module&) {
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "missing binding: app::Request\n"
               "    under: (empty)\n"
               "    counterexample: repo:prod, scene:managed, world:real";
    }
};

struct Conflict {
    static constexpr Module build() {
        return module(
            make<int>().from_value(1),
            make<int>().from_value(2));
    }
    static constexpr Verification verification() { return Verification().roots<int>(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module& module) {
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "conflicting bindings: int\n"
               "    candidates:\n"
               "        make int := value() -> int (" +
               at(module.bindings()[0]) +
               ")\n"
               "        make int := value() -> int (" +
               at(module.bindings()[1]) +
               ")\n"
               "    under: (empty)\n"
               "    counterexample: (empty)";
    }
};

// Two bindings that cover each axis but not their product.
struct Holes {
    static constexpr Module build() {
        return module(make<int>().tagged(Repo::prod, World::mock).from_value(1),
                      make<int>().tagged(Repo::dummy, World::real).from_value(2));
    }
    static constexpr Verification verification() { return Verification().roots<int>(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module&) {
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "missing binding: int\n"
               "    under: repo:prod, world:real (and under 1 more)\n"
               "    counterexample: repo:prod, world:real";
    }
};

// The number exists in the dummy assembly only. One exclusion leaves a part of prod permitted.
struct ForbiddenInPart {
    static constexpr Module build() { return module(make<int>().tagged(Repo::dummy).from_value(1)); }
    static constexpr Verification verification() {
        return Verification().roots<int>().exclude(Repo::prod, World::real);
    }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module&) {
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "missing binding: int\n"
               "    under: repo:prod\n"
               "    counterexample: repo:prod, world:mock";
    }
};

// Two exclusions forbid all of prod only together: neither covers it alone.
struct ForbiddenOnlyTogether {
    static constexpr Module build() { return ForbiddenInPart::build(); }
    static constexpr Verification verification() {
        return ForbiddenInPart::verification().exclude(Repo::prod, World::mock);
    }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(3); }
};

// The choices of an axis are the enumerators by position, under the names they declare.
struct SparseEnumeration {
    static constexpr Module build() { return module(make<int>().tagged(app::Tier::free).from_value(1)); }
    static constexpr Verification verification() { return Verification().roots<int>(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module&) {
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "missing binding: int\n"
               "    under: Tier:premium\n"
               "    counterexample: Tier:premium";
    }
};

struct SparseEnumerationExcluded {
    static constexpr Module build() { return SparseEnumeration::build(); }
    static constexpr Verification verification() { return SparseEnumeration::verification().exclude(app::Tier::paid); }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(2); }
};

// x needs y under prod only, y always needs x.
struct Cycle {
    static constexpr Module build() {
        const auto never = functoid<&app::never_text>();
        return module(
            make<std::string>().named("x").tagged(Repo::prod).from(never.add_dependency<std::string>("y")),
            make<std::string>().named("x").tagged(Repo::dummy).from(never),
            make<std::string>().named("y").from(never.add_dependency<std::string>("x")));
    }
    static constexpr Verification verification() { return Verification().root(key_of<std::string>("y")); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module& module) {
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "dependency cycle: std::string@y\n"
               "    cycle: std::string@y -> std::string@x -> std::string@y\n"
               "    bindings:\n"
               "        make std::string@y := app::never_text(+std::string@x) -> std::string (" +
               at(module.bindings()[2]) +
               ")\n"
               "        make std::string@x {repo:prod} := app::never_text(+std::string@y) -> std::string (" +
               at(module.bindings()[0]) +
               ")\n"
               "    under: repo:prod\n"
               "    counterexample: repo:prod";
    }
};

struct CycleExcluded {
    static constexpr Module build() { return Cycle::build(); }
    static constexpr Verification verification() { return Cycle::verification().exclude(Repo::prod); }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(7); }
};

// Both choices of the axis have a binding of their own: the default is never selected.
struct Unused {
    static constexpr Module build() {
        return module(
            make<int>().from_value(0),
            make<int>().tagged(Repo::prod).from_value(1),
            make<int>().tagged(Repo::dummy).from_value(2));
    }
    static constexpr Verification verification() { return Verification().roots<int>(); }
    static constexpr bool ok = false;
    static constexpr std::string listed(const Module& module) {
        return "\n"
               "\n"
               "never selected under any permitted activation:\n"
               "    make int := value() -> int (" +
               at(module.bindings()[0]) + ")";
    }
    static constexpr std::string expected(const Module& module) {
        return "verification failed: 0 failures, 1 unused binding" + listed(module);
    }
};

struct UnusedAllowed {
    static constexpr Module build() { return Unused::build(); }
    static constexpr Verification verification() { return Unused::verification().allow_unused(); }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module& module) { return passed(3) + Unused::listed(module); }
};

struct OnlyModified {
    static constexpr Module build() { return module(modify<app::Logger>().by<&app::stamp>()); }
    static constexpr Verification verification() { return Verification().roots<app::Logger>(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module& module) {
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "modification without a binding: app::Logger\n"
               "    modifications:\n"
               "        modify app::Logger := app::stamp(app::Logger) -> void (" +
               at(module.bindings()[0]) +
               ")\n"
               "    under: (empty)\n"
               "    counterexample: (empty)";
    }
};

// The logger is made in the real world only and modified everywhere.
struct ModifiedWhereNothingMakes {
    static constexpr Module build() {
        return module(
            make<app::Logger>().tagged(World::real).from<&app::real_logger>(),
            modify<app::Logger>().by<&app::stamp>(),
            make<app::Audit>());
    }
    static constexpr Verification verification() { return Verification().roots<app::Audit>(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module& module) {
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "modification without a binding: app::Logger\n"
               "    path: app::Audit -> app::Logger\n"
               "    modifications:\n"
               "        modify app::Logger := app::stamp(app::Logger) -> void (" +
               at(module.bindings()[1]) +
               ")\n"
               "    under: world:mock\n"
               "    counterexample: world:mock";
    }
};

struct ModifiedWhereNothingMakesExcluded {
    static constexpr Module build() { return ModifiedWhereNothingMakes::build(); }
    static constexpr Verification verification() {
        return ModifiedWhereNothingMakes::verification().exclude(World::mock);
    }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(3); }
};

// Without the logger of the real world, the modification lacks its binding under prod and the
// logger is missing under dummy: two defects.
struct ModifiedUnderOneChoice {
    static constexpr Module build() {
        return module(
            make<app::Logger>().tagged(World::real).from<&app::real_logger>(),
            modify<app::Logger>().tagged(Repo::prod).by<&app::stamp>(),
            make<app::Audit>());
    }
    static constexpr Verification verification() { return Verification().roots<app::Audit>(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module& module) {
        return "verification failed: 2 failures, 0 unused bindings\n"
               "\n"
               "modification without a binding: app::Logger\n"
               "    path: app::Audit -> app::Logger\n"
               "    modifications:\n"
               "        modify app::Logger {repo:prod} := app::stamp(app::Logger) -> void (" +
               at(module.bindings()[1]) +
               ")\n"
               "    under: repo:prod, world:mock\n"
               "    counterexample: repo:prod, world:mock\n"
               "\n"
               "missing binding: app::Logger\n"
               "    path: app::Audit -> app::Logger\n"
               "    needed by:\n"
               "        make app::Audit := app::Audit(app::Logger) -> app::Audit (" +
               at(module.bindings()[2]) +
               ")\n"
               "    under: repo:dummy, world:mock\n"
               "    counterexample: repo:dummy, world:mock";
    }
};

// A set with elements under conditions: a set is bound under every activation.
struct SetOfNotes {
    static constexpr Module build() {
        return module(many<app::Note>()
                          .add_value(app::Note{"a"})
                          .add_value(app::Note{"b"})
                          .tagged(Repo::prod)
                          .add_value(app::Note{"c"})
                          .tagged(Repo::dummy, World::mock),
                      make<int>().from([](const Set<app::Note>& notes) { return static_cast<int>(notes.size()); }));
    }
    static constexpr Verification verification() { return Verification().roots<int>(); }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(6); }
};

struct SetOfNotesExcluded {
    static constexpr Module build() { return SetOfNotes::build(); }
    static constexpr Verification verification() {
        return SetOfNotes::verification().exclude(Repo::dummy, World::mock);
    }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(5); }
};

// An element that needs the database, which nothing binds, under prod.
struct ElementNeedsDatabase {
    // the declaration of the set and its first element come before the element at fault
    static constexpr std::size_t element_at_fault = 2;
    static constexpr Module build() {
        return module(many<app::Note>().add_value(app::Note{"a"}).add<&app::database_note>().tagged(Repo::prod),
                      make<int>().from([](const Set<app::Note>& notes) { return static_cast<int>(notes.size()); }));
    }
    static constexpr Verification verification() { return Verification().roots<int>(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module& module) {
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "missing binding: app::DB\n"
               "    path: int -> dicxx::Set<app::Note> -> app::DB\n"
               "    needed by:\n"
               "        element dicxx::Set<app::Note> {repo:prod} := app::database_note(app::DB) -> app::Note (" +
               at(module.bindings()[element_at_fault]) +
               ")\n"
               "    under: repo:prod\n"
               "    counterexample: repo:prod";
    }
};

// ---- subcontexts ----

constexpr Module handlers() { return module(make<app::Handler>()); }

// A handler is made per request: the request is local to a run, the logger comes from the module
// around the subcontext.
struct Served {
    static constexpr Module build() {
        return module(
            make<app::Logger>().tagged(World::real).from<&app::real_logger>(),
            make<app::Logger>().tagged(World::mock).from<&app::mock_logger>(),
            make_subcontext<app::Handler>(handlers()).local<app::Request>());
    }
    static constexpr Verification verification() { return Verification().roots<Subcontext<app::Handler>>(); }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(7); }
};

// The request is not declared as local, and nothing binds it.
struct LocalNotDeclared {
    static constexpr Module build() {
        return module(
            make<app::Logger>().tagged(World::real).from<&app::real_logger>(),
            make<app::Logger>().tagged(World::mock).from<&app::mock_logger>(),
            make_subcontext<app::Handler>(handlers()));
    }
    static constexpr Verification verification() { return Verification().roots<Subcontext<app::Handler>>(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module&) {
        const Module inner = handlers();
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "missing binding: app::Request\n"
               "    path: dicxx::Subcontext<app::Handler> -> app::Handler -> app::Request\n"
               "    needed by:\n"
               "        make app::Handler := app::Handler(app::Request, app::Logger) -> app::Handler (" +
               at(inner.bindings()[0]) +
               ")\n"
               "    under: (empty)\n"
               "    counterexample: world:real";
    }
};

// The module around the subcontext has no logger in the mocked world.
struct HoleAroundTheSubcontext {
    static constexpr Module build() {
        return module(
            make<app::Logger>().tagged(World::real).from<&app::real_logger>(),
            make_subcontext<app::Handler>(handlers()).local<app::Request>());
    }
    static constexpr Verification verification() { return Verification().roots<Subcontext<app::Handler>>(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module&) {
        const Module inner = handlers();
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "missing binding: app::Logger\n"
               "    path: dicxx::Subcontext<app::Handler> -> app::Handler -> app::Logger\n"
               "    needed by:\n"
               "        make app::Handler := app::Handler(app::Request, app::Logger) -> app::Handler (" +
               at(inner.bindings()[0]) +
               ")\n"
               "    under: world:mock\n"
               "    counterexample: world:mock";
    }
};

struct HoleAroundTheSubcontextProvided {
    static constexpr Module build() { return HoleAroundTheSubcontext::build(); }
    static constexpr Verification verification() {
        return HoleAroundTheSubcontext::verification().provided<app::Logger>();
    }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(7); }
};

struct HoleAroundTheSubcontextExcluded {
    static constexpr Module build() { return HoleAroundTheSubcontext::build(); }
    static constexpr Verification verification() {
        return HoleAroundTheSubcontext::verification().exclude(World::mock);
    }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(6); }
};

// The handlers of a subcontext whose request is local under a name.
constexpr Module handlers_of_the_current_request() {
    return module(make<app::Handler>().from<app::Handler>().annotate_arg(0, "current"));
}

// notes_of_requests has a subcontext whose runs make a note: extract_with computes it from the
// handler of the run. The handler that the module around binds is never needed.
constexpr Module notes_of_requests(bool local_under_its_name) {
    const auto notes = make_subcontext<app::Note>(handlers_of_the_current_request())
                           .named("notes")
                           .extract_with([](app::Handler& handler) { return app::Note{handler.line}; });
    return module(
        make<app::Logger>().tagged(World::real).from<&app::real_logger>(),
        make<app::Logger>().tagged(World::mock).from<&app::mock_logger>(),
        make<app::Handler>().from([] {
            app::Logger nobody;
            return app::Handler(app::Request{}, nobody);
        }),
        local_under_its_name ? notes.local<app::Request>("current") : notes.local<app::Request>());
}

struct Extracted {
    static constexpr Module build() { return notes_of_requests(true); }
    static constexpr Verification verification() { return Verification().root(key_of<Subcontext<app::Note>>("notes")); }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(7); }
};

// The request is declared as local without its name: the named request that the handler needs is
// another key, and nothing binds it.
struct ExtractedWithoutItsLocal {
    static constexpr Module build() { return notes_of_requests(false); }
    static constexpr Verification verification() { return Extracted::verification(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module&) {
        const Module inner = handlers_of_the_current_request();
        return "verification failed: 1 failure, 0 unused bindings\n"
               "\n"
               "missing binding: app::Request@current\n"
               "    path: dicxx::Subcontext<app::Note>@notes -> app::Handler -> app::Request@current\n"
               "    needed by:\n"
               "        make app::Handler := app::Handler(app::Request@current, app::Logger) -> app::Handler (" +
               at(inner.bindings()[0]) +
               ")\n"
               "    under: (empty)\n"
               "    counterexample: world:real";
    }
};

// One module serves two subcontexts; its default is selected in neither, and is listed once.
struct SharedBySubcontexts {
    static constexpr Module shared() {
        return module(
            make<std::string>().tagged(Repo::prod).from_value("p"),
            make<std::string>().tagged(Repo::dummy).from_value("d"),
            make<std::string>().from_value("default"));
    }
    static constexpr Module build() {
        const Module inner = shared();
        return module(make_subcontext<std::string>(inner).named("a").tagged(World::real),
                      make_subcontext<std::string>(inner).named("a").tagged(World::mock));
    }
    static constexpr Verification verification() { return Verification().root(key_of<Subcontext<std::string>>("a")); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module&) {
        const Module inner = shared();
        return "verification failed: 0 failures, 1 unused binding\n"
               "\n"
               "never selected under any permitted activation:\n"
               "    make std::string := value() -> std::string (" +
               at(inner.bindings()[2]) + ")";
    }
};

// One module serves two subcontexts. Its default is selected in the first, under dummy, and never
// in the second, which exists under prod only: selected somewhere is not unused.
struct UnevenSubcontexts {
    static constexpr Module fork() {
        return module(
            make<std::string>().tagged(Repo::prod).from_value("p"),
            make<std::string>().from_value("default"));
    }
    static constexpr Module build() {
        const Module inner = fork();
        return module(make_subcontext<std::string>(inner).named("a").tagged(World::real),
                      make_subcontext<std::string>(inner).named("a").tagged(World::mock, Repo::prod));
    }
    static constexpr Verification verification() {
        return Verification().root(key_of<Subcontext<std::string>>("a")).exclude(World::mock, Repo::dummy);
    }
    static constexpr bool ok = true;
    static constexpr std::string expected(const Module&) { return passed(8); }
};

// Without the first subcontext nothing selects the default.
struct UnevenSubcontextsWithoutTheFirst {
    static constexpr Module build() { return UnevenSubcontexts::build(); }
    static constexpr Verification verification() { return UnevenSubcontexts::verification().exclude(World::real); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module&) {
        const Module inner = UnevenSubcontexts::fork();
        return "verification failed: 0 failures, 1 unused binding\n"
               "\n"
               "never selected under any permitted activation:\n"
               "    make std::string := value() -> std::string (" +
               at(inner.bindings()[1]) + ")";
    }
};

// ---- verifications that do not finish or do not run ----

struct OutOfBudget {
    static constexpr Module build() { return modules::verified_app(); }
    static constexpr Verification verification() { return permitted_orders().budget(2); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module&) {
        return "verification is incomplete: the budget was exhausted after 2 pairs of a key and a partial activation; "
               "nothing is proved";
    }
};

struct WithoutRoots {
    static constexpr Module build() { return modules::verified_app(); }
    static constexpr Verification verification() { return Verification().exclude(Repo::prod, Repo::dummy); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module&) {
        return "verification did not run:\n"
               "    exclusion 0: two choices of the axis \"repo\": \"prod\" and \"dummy\"\n"
               "    verification needs at least one root";
    }
};

struct FaultyDefinition {
    static constexpr Module build() {
        return module(
            make<int>().from_value(1),
            make<std::string>().tagged(Repo::prod, Repo::dummy).from_value("x"));
    }
    static constexpr Verification verification() { return Verification().roots<int>(); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module& module) {
        return "verification did not run:\n    " + at(module.bindings()[1]) +
               ": binding of std::string: two choices of the axis \"repo\": \"prod\" and \"dummy\"";
    }
};

// What is wrong with the definitions comes before what is wrong with the options.
struct FaultyDefinitionAndOptions {
    static constexpr Module build() { return FaultyDefinition::build(); }
    static constexpr Verification verification() { return Verification().exclude().budget(-1); }
    static constexpr bool ok = false;
    static constexpr std::string expected(const Module& module) {
        return FaultyDefinition::expected(module) + "\n"
                                                    "    exclusion 0 has no choices: it would forbid every activation\n"
                                                    "    verification needs at least one root\n"
                                                    "    the budget must be positive, got -1";
    }
};

// static_report is the verification of a scenario during constant evaluation.
template <class Scenario>
constexpr StaticReport static_report = verify_static(Scenario::build, Scenario::verification());

// Checked asserts, where it is instantiated, that the static report of a scenario is the expected
// one. When it is not, the compiler prints the report that was computed.
template <class Scenario> struct Checked {
    static constexpr StaticReport computed = static_report<Scenario>;
    static_assert(computed.message == Scenario::expected(Scenario::build()), computed.message);
    static_assert(computed.ok == Scenario::ok, computed.message);

    // at_run_time verifies again and compares with the expectation and with the static report.
    static void at_run_time() {
        const Module module = Scenario::build();
        const Report report = verify(module, Scenario::verification());
        CHECK_EQ(report.to_string(), Scenario::expected(module));
        CHECK_EQ(report.to_string(), std::string(computed.message));
        CHECK_EQ(report.ok(), Scenario::ok);
    }
};

template <class... Scenarios> void check_all() { (Checked<Scenarios>::at_run_time(), ...); }

// what a program writes: the assertion with the report as its message
static_assert(static_report<Excluded>.ok, static_report<Excluded>.message);
static_assert(static_report<Served>.ok, static_report<Served>.message);
static_assert(!static_report<Missing>.ok, static_report<Missing>.message);

// ---- the report as a value, during constant evaluation ----

// The counterexample of a failure is a complete activation under which planning fails in the way
// the failure says: TestVerifyFindsAnActivationDependentFailure of Gore, in a constant expression.
consteval bool the_counterexample_fails_planning() {
    const Module application = modules::verified_app();
    const Report report = verify(Injector(), application, modules::orders());
    if (report.ok() || !report.ran() || report.incomplete || report.failures.size() != 1 || !report.unused.empty()) {
        return false;
    }
    const VerificationFailure& failure = report.failures[0];
    const auto planned = plan(application, failure.counterexample, roots<app::Orders>());
    return failure.issue.kind == IssueKind::missing_binding && failure.issue.key == key_of<app::DBConfig>() &&
           failure.under.to_string() == "repo:prod, scene:provided" && failure.regions == 1 &&
           failure.counterexample.choices().size() == 3 &&
           failure.counterexample.to_string() == "repo:prod, scene:provided, world:real" && report.examined == 11 &&
           failure.issue.bindings.size() == 1 &&
           failure.issue.bindings[0] == application.bindings()[modules::database_binding] &&
           !planned.has_value() && planned.error().issues.size() == 1 &&
           planned.error().issues[0].to_string() == failure.issue.to_string();
}
static_assert(the_counterexample_fails_planning());

// An unused binding is the binding of the module, by identity, also during constant evaluation.
consteval bool the_unused_binding_is_the_default() {
    const Module module = Unused::build();
    const Report report = verify(module, Unused::verification());
    return report.unused.size() == 1 && report.unused[0] == module.bindings()[0] && report.unused[0].tags().empty() &&
           report.failures.empty() && report.examined == 3;
}
static_assert(the_unused_binding_is_the_default());

// Verification concerns complete activations. Planning the same module under an activation that
// leaves an axis open fails where every completion succeeds: whether an element is in the set
// depends on the open axis.
consteval bool an_open_axis_fails_planning_and_not_verification() {
    const Module module = SetOfNotes::build();
    const auto planned = plan(module, Activation{}, roots<int>());
    if (!verify(module, SetOfNotes::verification()).ok() || planned.has_value() || planned.error().issues.empty()) {
        return false;
    }
    for (const Issue& issue : planned.error().issues) {
        if (issue.kind != IssueKind::unset_axis) {
            return false;
        }
    }
    return true;
}
static_assert(an_open_axis_fails_planning_and_not_verification());

// OPEN: the key of a set of texts renders as "dicxx::Set<std::string >". The name of a type is what
// the compiler prints, with the spelling of std::string that a program uses; the compiler prints a
// space between two closing brackets, and the replacement leaves it there. Whether such names are
// to be normalised is not settled, so the scenarios above use a set of notes.
#if 0
static_assert(key_of<Set<std::string>>().to_string() == "dicxx::Set<std::string>");
#endif

// A Verification is a value: every member function returns a new one and leaves its receiver as
// it was.
constexpr bool a_verification_is_a_value() {
    const int pairs = 5;
    const Verification base = Verification().roots<int>();
    const Verification more = base.root(key_of<std::string>("x"))
                                  .exclude(Repo::prod, World::mock)
                                  .exclude(Scene::managed)
                                  .provided<app::DBConfig>()
                                  .provided(key_of<app::Logger>("audit"))
                                  .budget(pairs)
                                  .allow_unused();
    return base.root_keys() == std::vector<Key>{key_of<int>()} && base.exclusions().empty() &&
           base.provided_keys().empty() && !base.budget_given() && !base.unused_allowed() &&
           more.root_keys() == std::vector<Key>{key_of<int>(), key_of<std::string>("x")} &&
           more.exclusions() == std::vector<std::vector<Choice>>{{Repo::prod, World::mock}, {Scene::managed}} &&
           more.provided_keys() == std::vector<Key>{key_of<app::DBConfig>(), key_of<app::Logger>("audit")} &&
           more.budget_given() && more.budget_pairs() == pairs && more.unused_allowed();
}
static_assert(a_verification_is_a_value());

// ---- a module of sixty keys over four axes ----

namespace sixty {

using layered::Layer;

inline constexpr std::size_t layers = 60;

// A branch is a layer that only the layer before it needs, and only under the last choice of that
// layer's axis.
constexpr bool is_branch(std::size_t layer) { return layer % 10 == 9; }
// Three layers in ten fork: they have a binding per choice of one axis.
constexpr bool is_fork(std::size_t layer) { return layer % 10 == 2 || layer % 10 == 5 || layer % 10 == 8; }
constexpr std::size_t axes = 4;
constexpr std::size_t fork_axis(std::size_t layer) { return (layer / 3) % axes; }
// Every other branch forks too, on the axis two after the axis of the layer that needs it.
constexpr bool is_forking_branch(std::size_t layer) { return layer % 20 == 9; }
constexpr std::size_t branch_axis(std::size_t layer) { return (fork_axis(layer - 1) + 2) % axes; }
// next is the layer below that is not a branch.
constexpr std::size_t next(std::size_t layer) { return is_branch(layer + 1) ? layer + 2 : layer + 1; }

using Axes = std::tuple<layered::Axis0, layered::Axis1, layered::Axis2, layered::Axis3>;
inline constexpr std::size_t choices[axes] = {2, 3, 2, 3};

// The hole: the branch at layer 29, which forks on the fourth axis, has bindings for the first and
// the third choice only.
inline constexpr std::size_t hole_layer = 29;
inline constexpr std::index_sequence<0, 2> with_the_hole{};

// provider makes a layer; the layer needs the two layers below it and, if asked, its branch.
template <std::size_t Depth, bool WithBranch> constexpr Functoid<Layer<Depth>> provider() {
    std::vector<Key> needs;
    if constexpr (next(Depth) < layers) {
        needs.push_back(key_of<Layer<next(Depth)>>());
    }
    if constexpr (next(next(Depth)) < layers) {
        needs.push_back(key_of<Layer<next(next(Depth))>>());
    }
    if constexpr (WithBranch) {
        needs.push_back(key_of<Layer<Depth + 1>>());
    }
    return functoid([] { return Layer<Depth>(); }).add_dependencies(needs);
}

// for_choice is the binding of a layer under one choice of an axis. The last choice of a fork
// before a branch also needs the branch.
template <std::size_t Depth, std::size_t Axis, std::size_t Choice> constexpr auto for_choice() {
    constexpr bool with_branch = is_fork(Depth) && is_branch(Depth + 1) && Choice + 1 == choices[Axis];
    constexpr auto choice = static_cast<std::tuple_element_t<Axis, Axes>>(Choice);
    return make<Layer<Depth>>().tagged(choice).from(provider<Depth, with_branch>());
}

template <std::size_t Depth, std::size_t Axis, std::size_t... Choices>
constexpr Module forked(std::index_sequence<Choices...>) {
    return module(for_choice<Depth, Axis, Choices>()...);
}

// layer is the definition of one layer: a binding, or a module of one binding per choice.
template <std::size_t Depth> constexpr auto layer() {
    if constexpr (Depth == hole_layer) {
        return forked<Depth, branch_axis(Depth)>(with_the_hole);
    } else if constexpr (is_fork(Depth)) {
        return forked<Depth, fork_axis(Depth)>(std::make_index_sequence<choices[fork_axis(Depth)]>());
    } else if constexpr (is_branch(Depth) && is_forking_branch(Depth)) {
        return forked<Depth, branch_axis(Depth)>(std::make_index_sequence<choices[branch_axis(Depth)]>());
    } else {
        return make<Layer<Depth>>().from(provider<Depth, false>());
    }
}

template <std::size_t... Depths> constexpr Module layers_of(std::index_sequence<Depths...>) {
    return module(layer<Depths>()...);
}

// all is the module of all layers: 89 bindings.
constexpr Module all() { return layers_of(std::make_index_sequence<layers>()); }

constexpr Verification from_the_top() { return Verification().roots<Layer<0>>(); }

}  // namespace sixty

// With the combination of the hole forbidden, every activation gives a plan. Gore examines 110
// pairs for the same module.
//
// Building the module costs about 14 million operations of constant evaluation and a verification
// 10 to 12 million more; GCC allows 33,554,432 per evaluation unless -fconstexpr-ops-limit says
// otherwise. A Layer has two constructors: for a class with a constructor of its own to use,
// make<Layer<N>>() would prepare the binding by that constructor as well, and building the module
// would cost 24 million operations.
constexpr StaticReport sixty_layers =
    verify_static(sixty::all, sixty::from_the_top().exclude(layered::Axis1::c2, layered::Axis3::c1));
static_assert(sixty_layers.ok, sixty_layers.message);
static_assert(sixty_layers.message == passed(110));

// As it is, the module has a hole 28 layers down, under one combination of choices on two of the
// four axes.
constexpr StaticReport sixty_layers_as_they_are = verify_static(sixty::all, sixty::from_the_top());
static_assert(!sixty_layers_as_they_are.ok);
constexpr std::string_view hole = sixty_layers_as_they_are.message;
static_assert(has(hole, "verification failed: 1 failure, 0 unused bindings\n"
                        "\n"
                        "missing binding: layered::Layer<29>\n"
                        "    path: layered::Layer<0> -> layered::Layer<1> -> "));
static_assert(has(hole, " -> layered::Layer<27> -> layered::Layer<28> -> layered::Layer<29>\n"
                        "    needed by:\n"
                        "        make layered::Layer<28> {Axis1:c2} := "));
static_assert(has(hole, "(+layered::Layer<30>, +layered::Layer<31>, +layered::Layer<29>) -> layered::Layer<28> "
                        "(core/static_verify_test.cpp:"));
static_assert(ends_with(hole, ")\n"
                              "    under: Axis1:c2, Axis3:c1\n"
                              "    counterexample: Axis0:c0, Axis1:c2, Axis2:c0, Axis3:c1"));

}  // namespace

// Instantiating the checks of the scenarios also asserts their static reports.
TEST(the_static_reports_equal_the_reports_at_run_time) {
    app::constructed = 0;
    check_all<Missing, Excluded, OneChoiceExcluded, Provided, AnotherRoot, RootWithoutBinding, Conflict, Holes,
              ForbiddenInPart, ForbiddenOnlyTogether, SparseEnumeration, SparseEnumerationExcluded, Cycle,
              CycleExcluded, Unused, UnusedAllowed, OnlyModified, ModifiedWhereNothingMakes,
              ModifiedWhereNothingMakesExcluded, ModifiedUnderOneChoice, SetOfNotes, SetOfNotesExcluded,
              ElementNeedsDatabase, Served, LocalNotDeclared, HoleAroundTheSubcontext, HoleAroundTheSubcontextProvided,
              HoleAroundTheSubcontextExcluded, Extracted, ExtractedWithoutItsLocal, SharedBySubcontexts,
              UnevenSubcontexts, UnevenSubcontextsWithoutTheFirst, OutOfBudget, WithoutRoots, FaultyDefinition,
              FaultyDefinitionAndOptions>();
    CHECK_EQ(app::constructed, 0);
}

TEST(the_forms_of_verify_static_agree) {
    CHECK_EQ(std::string(by_function.message), verify(modules::verified_app(), permitted_orders()).to_string());
    CHECK_EQ(by_value.message, by_function.message);
    CHECK_EQ(by_closure.message, by_function.message);
    CHECK(one_module_is_verified_twice());
    CHECK(a_verification_is_a_value());
}

// What was verified during constant evaluation is the module the program runs with.
TEST(the_verified_application_is_produced) {
    app::constructed = 0;
    const Injector injector;
    const Activation activation{Repo::prod, Scene::managed, World::real};
    const auto described = injector.run(modules::verified_app(), activation, [](app::Orders& orders) {
        const int some_order = 7;
        return orders.describe(some_order);
    });
    REQUIRE(described.has_value());
    CHECK_EQ(*described, "real: managed/7");
    // the configuration, the database, the repository, the logger and the orders
    const int components = 5;
    CHECK_EQ(app::constructed, components);
    // the activation that verification names as the counterexample gives no plan
    const Activation counterexample{Repo::prod, Scene::provided, World::real};
    CHECK(!injector.plan(modules::verified_app(), counterexample, roots<app::Orders>()).has_value());
}
