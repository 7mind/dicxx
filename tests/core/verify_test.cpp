// Verification at run time: the tests of verify_test.go of Gore (github.com/7mind/gore, MIT
// licence) at revision 742f5dd, each under the name of the Go test it comes from.
//
// Where Gore looks for a fragment of a rendered report, the whole report is compared here. The
// numbers of examined pairs in those reports are what Gore reports for the same modules: the
// solver visits keys and partial activations in Gore's order.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <source_location>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "core/verify_app.hpp"
#include "core/verify_generator.hpp"
#include "core/verify_modules.hpp"
#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;
using app::Repo;
using app::Scene;
using app::World;
using modules::passed;

using Line = std::uint_least32_t;

// next_line is the line after the one of the call: where the definition that follows is written.
constexpr Line next_line(std::source_location here = std::source_location::current()) { return here.line() + 1; }

// at renders a line of this file the way reports render the origin of a binding.
std::string at(Line line) { return "core/verify_test.cpp:" + std::to_string(line); }

std::string joined(const std::vector<std::string>& parts, std::string_view separator) {
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out += separator;
        }
        out += parts[i];
    }
    return out;
}

std::string keys(const std::vector<Key>& keys, std::string_view separator) {
    std::vector<std::string> parts;
    for (const Key& key : keys) {
        parts.push_back(key.to_string());
    }
    return joined(parts, separator);
}

// condition renders the tags of a binding, sorted: tagString of Gore.
std::string condition(const Binding& binding) {
    std::vector<std::string> parts;
    for (const Choice& tag : binding.tags()) {
        parts.push_back(tag.to_string());
    }
    std::ranges::sort(parts);
    return joined(parts, ", ");
}

}  // namespace

// From TestVerifyFindsAnActivationDependentFailure.
TEST(verify_finds_an_activation_dependent_failure) {
    app::constructed = 0;
    const Module application = modules::verified_app();
    const Injector injector;
    const Report report = verify(injector, application, modules::orders());
    CHECK(!report.ok());
    CHECK(report.ran());
    CHECK(report.invalid_definitions.empty());
    CHECK(report.invalid_options.empty());
    CHECK(!report.incomplete);
    CHECK(report.unused.empty());
    CHECK_EQ(report.examined, 11);
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    const VerificationFailure& failure = report.failures[0];
    CHECK(failure.issue.kind == IssueKind::missing_binding);
    CHECK(failure.issue.key == key_of<app::DBConfig>());
    CHECK_EQ(failure.under.to_string(), "repo:prod, scene:provided");
    CHECK_EQ(failure.regions, 1);
    CHECK_EQ(keys(failure.issue.path, " > "), "app::Orders > app::Repository > app::DB > app::DBConfig");
    // the counterexample is complete, and planning under it fails in the way the report says
    CHECK_EQ(failure.counterexample.choices().size(), std::size_t{3});
    CHECK_EQ(failure.counterexample.to_string(), "repo:prod, scene:provided, world:real");
    const auto planned = injector.plan(application, failure.counterexample, roots<app::Orders>());
    REQUIRE(!planned.has_value());
    REQUIRE_EQ(planned.error().issues.size(), std::size_t{1});
    CHECK(planned.error().issues[0].kind == IssueKind::missing_binding);
    CHECK(planned.error().issues[0].key == key_of<app::DBConfig>());
    CHECK_EQ(planned.error().issues[0].to_string(), failure.issue.to_string());

    const Binding& database = application.bindings()[modules::database_binding];
    CHECK(database.key() == key_of<app::DB>());
    REQUIRE_EQ(failure.issue.bindings.size(), std::size_t{1});
    CHECK(failure.issue.bindings[0] == database);
    CHECK_EQ(report.to_string(), "verification failed: 1 failure, 0 unused bindings\n"
                                 "\n"
                                 "missing binding: app::DBConfig\n"
                                 "    path: app::Orders -> app::Repository -> app::DB -> app::DBConfig\n"
                                 "    needed by:\n"
                                 "        make app::DB := app::DB(app::DBConfig) -> app::DB (" +
                                     modules::origin(database) +
                                     ")\n"
                                     "    under: repo:prod, scene:provided\n"
                                     "    counterexample: repo:prod, scene:provided, world:real");
    CHECK_EQ(failure.to_string(), report.to_string().substr(report.to_string().find("missing binding")));
    // the report is the same without an injector
    CHECK_EQ(verify(application, modules::orders()).to_string(), report.to_string());

    // the combination is not one the application runs under: forbid it
    const Report excluded = verify(injector, application, modules::orders().exclude(Repo::prod, Scene::provided));
    CHECK(excluded.ok());
    CHECK(excluded.failures.empty());
    CHECK_EQ(excluded.to_string(), passed(10));
    // or the surroundings provide the configuration
    const Report provided = verify(injector, application, modules::orders().provided<app::DBConfig>());
    CHECK(provided.ok());
    CHECK_EQ(provided.to_string(), passed(11));
    CHECK(verify(injector, application, modules::orders().provided(key_of<app::DBConfig>())).ok());
    // a provided key of another name is another key
    CHECK(!verify(injector, application, modules::orders().provided(key_of<app::DBConfig>("replica"))).ok());
    // a root that does not need the database is fine as it is
    const Report logger = verify(injector, application, Verification().roots<app::Logger>());
    CHECK(logger.ok());
    CHECK_EQ(logger.to_string(), passed(3));
    // forbidding one choice of an axis alone
    const Report without_prod = verify(injector, application, modules::orders().exclude(Repo::prod));
    CHECK(without_prod.ok());
    CHECK_EQ(without_prod.to_string(), passed(6));
    // nothing was constructed
    CHECK_EQ(app::constructed, 0);
}

// From TestVerifyWithAParentLocator.
TEST(verify_with_a_parent_locator) {
    app::constructed = 0;
    const Module application = modules::verified_app();
    const Injector outer;
    const Module configuration = module(make<app::DBConfig>().from_value(app::DBConfig{"x"}));
    const auto plan = outer.plan(configuration, Activation{}, roots<app::DBConfig>());
    REQUIRE(plan.has_value());
    auto parent = outer.produce(*plan);
    REQUIRE(parent.has_value());
    const Injector inner(*parent);
    // the parent has the configuration
    const Report report = verify(inner, application, modules::orders());
    CHECK(report.ok());
    CHECK_EQ(report.to_string(), passed(11));
    // without the injector nobody asks the parent
    CHECK(!verify(application, modules::orders()).ok());
    // what the verification names as provided comes in addition to what the parent has
    const Module also_a_request = module(application, make<app::Handler>());
    const Verification both = Verification().roots<app::Orders, app::Handler>();
    const Report without_request = verify(inner, also_a_request, both);
    REQUIRE_EQ(without_request.failures.size(), std::size_t{1});
    CHECK(without_request.failures[0].issue.key == key_of<app::Request>());
    CHECK(verify(inner, also_a_request, both.provided<app::Request>()).ok());
    CHECK(!verify(outer, also_a_request, both.provided<app::Request>()).ok());
    CHECK_EQ(app::constructed, 0);
}

// From TestVerifyFindsHolesAcrossTwoAxes: two bindings that cover each axis but not their product;
// the verifier of upstream distage 1.2.25 passes this module.
TEST(verify_finds_holes_across_two_axes) {
    const Module holes = module(make<int>().tagged(Repo::prod, World::mock).from_value(1),
                                make<int>().tagged(Repo::dummy, World::real).from_value(2));
    const Verification number = Verification().roots<int>();
    // one defect, in both uncovered corners; the first is the counterexample
    Report report = verify(holes, number);
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    CHECK(report.failures[0].issue.kind == IssueKind::missing_binding);
    CHECK_EQ(report.failures[0].regions, 2);
    CHECK_EQ(report.failures[0].under.to_string(), "repo:prod, world:real");
    CHECK_EQ(report.examined, 7);
    CHECK_EQ(report.to_string(), "verification failed: 1 failure, 0 unused bindings\n"
                                 "\n"
                                 "missing binding: int\n"
                                 "    under: repo:prod, world:real (and under 1 more)\n"
                                 "    counterexample: repo:prod, world:real");
    // with one corner forbidden the other is the counterexample
    report = verify(holes, number.exclude(Repo::prod, World::real));
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    CHECK_EQ(report.failures[0].regions, 1);
    CHECK_EQ(report.failures[0].counterexample.to_string(), "repo:dummy, world:mock");
    CHECK_EQ(report.examined, 6);
    CHECK_EQ(report.to_string(), "verification failed: 1 failure, 0 unused bindings\n"
                                 "\n"
                                 "missing binding: int\n"
                                 "    under: repo:dummy, world:mock\n"
                                 "    counterexample: repo:dummy, world:mock");
    // with both corners forbidden nothing is left to find
    CHECK(verify(holes, number.exclude(Repo::prod, World::real).exclude(Repo::dummy, World::mock)).ok());
}

// From TestVerifyUnusedBindings.
TEST(verify_unused_bindings) {
    const Line fallback_line = next_line();
    const auto fallback = make<int>().from_value(0);
    const auto for_prod = make<int>().tagged(Repo::prod).from_value(1);
    const Line for_dummy_line = next_line();
    const auto for_dummy = make<int>().tagged(Repo::dummy).from_value(2);
    const Module fork = module(for_prod, for_dummy);
    const Verification number = Verification().roots<int>();
    const Injector injector;
    const std::string unused_fallback = "\n\nnever selected under any permitted activation:\n"
                                        "    make int := value() -> int (" +
                                        at(fallback_line) + ")";

    // both choices of the axis have a binding of their own: the default is never selected
    Report report = verify(injector, module(fallback, fork), number);
    CHECK(!report.ok());
    CHECK(report.failures.empty());
    REQUIRE_EQ(report.unused.size(), std::size_t{1});
    CHECK(report.unused[0].tags().empty());
    CHECK(report.unused[0] == fallback.definitions()[0]);
    CHECK_EQ(report.to_string(), "verification failed: 0 failures, 1 unused binding" + unused_fallback);
    const Report allowed = verify(injector, module(fallback, fork), number.allow_unused());
    CHECK(allowed.ok());
    CHECK_EQ(allowed.unused.size(), std::size_t{1});
    CHECK_EQ(allowed.to_string(), passed(3) + unused_fallback);
    // The choices of an axis are its enumerators. Beside a binding for prod alone the default is
    // what dummy gets; upstream, which infers the choices from the tags, calls it shadowed.
    report = verify(injector, module(fallback, for_prod), number);
    CHECK(report.ok());
    CHECK_EQ(report.to_string(), passed(3));
    // with dummy forbidden the default is unused again
    report = verify(injector, module(fallback, for_prod), number.exclude(Repo::dummy));
    CHECK(!report.ok());
    CHECK_EQ(report.unused.size(), std::size_t{1});
    CHECK_EQ(report.to_string(), "verification failed: 0 failures, 1 unused binding" + unused_fallback);
    // a binding whose condition is forbidden is not reported: it could not apply anyway
    report = verify(injector, fork, number.exclude(Repo::prod));
    CHECK(report.ok());
    CHECK(report.unused.empty());
    CHECK_EQ(report.to_string(), passed(2));
    // a binding whose condition never holds where its key is needed is reported
    const Line corner_line = next_line();
    const auto corner = make<int>().tagged(Repo::dummy, World::mock).from_value(3);
    const Module gated = module(make<std::string>().tagged(Repo::prod).from([](int) { return std::string(); }),
                                make<std::string>().tagged(Repo::dummy).from_value("d"), fork, corner);
    report = verify(injector, gated, Verification().roots<std::string>());
    CHECK(!report.ok());
    REQUIRE_EQ(report.unused.size(), std::size_t{2});
    CHECK_EQ(condition(report.unused[0]), "repo:dummy");
    CHECK_EQ(condition(report.unused[1]), "repo:dummy, world:mock");
    CHECK_EQ(report.to_string(), "verification failed: 0 failures, 2 unused bindings\n"
                                 "\n"
                                 "never selected under any permitted activation:\n"
                                 "    make int {repo:dummy} := value() -> int (" +
                                     at(for_dummy_line) +
                                     ")\n"
                                     "    make int {repo:dummy, world:mock} := value() -> int (" +
                                     at(corner_line) + ")");
    // a binding that a failure names is not listed a second time
    const Line first_line = next_line();
    const auto first = make<int>().from_value(1);
    const Line second_line = next_line();
    const auto second = make<int>().from_value(2);
    const Report conflict = verify(injector, module(first, second), number);
    REQUIRE_EQ(conflict.failures.size(), std::size_t{1});
    CHECK(conflict.failures[0].issue.kind == IssueKind::conflicting_bindings);
    CHECK_EQ(conflict.failures[0].issue.bindings.size(), std::size_t{2});
    CHECK(conflict.unused.empty());
    CHECK_EQ(conflict.to_string(), "verification failed: 1 failure, 0 unused bindings\n"
                                   "\n"
                                   "conflicting bindings: int\n"
                                   "    candidates:\n"
                                   "        make int := value() -> int (" +
                                       at(first_line) +
                                       ")\n"
                                       "        make int := value() -> int (" +
                                       at(second_line) +
                                       ")\n"
                                       "    under: (empty)\n"
                                       "    counterexample: (empty)");
    // what the roots cannot need is not looked at
    const Module with_texts = module(fork, make<std::string>().from_value("a"), make<std::string>().from_value("b"));
    report = verify(injector, with_texts, number);
    CHECK(report.ok());
    CHECK_EQ(report.to_string(), passed(3));
}

// From TestVerifyCycles.
TEST(verify_cycles) {
    app::constructed = 0;
    const Verification from_x = Verification().root(key_of<std::string>("x"));
    const Verification from_y = Verification().root(key_of<std::string>("y"));
    const auto never = functoid<&app::never_text>();
    const auto needs_x = never.add_dependency<std::string>("x");
    const auto needs_y = never.add_dependency<std::string>("y");
    const Line x_for_prod_line = next_line();
    const auto x_for_prod = make<std::string>().named("x").tagged(Repo::prod).from(needs_y);
    const auto x_for_dummy = make<std::string>().named("x").tagged(Repo::dummy).from(never);
    const Line y_line = next_line();
    const auto y = make<std::string>().named("y").from(needs_x);

    // x needs y under prod only, y always needs x
    const Module real = module(x_for_prod, x_for_dummy, y);
    Report report = verify(real, from_y);
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    const VerificationFailure& failure = report.failures[0];
    CHECK(failure.issue.kind == IssueKind::dependency_cycle);
    CHECK_EQ(keys(failure.issue.cycle, " > "), "std::string@y > std::string@x");
    CHECK_EQ(failure.issue.bindings.size(), std::size_t{2});
    CHECK_EQ(failure.under.to_string(), "repo:prod");
    CHECK_EQ(failure.counterexample.to_string(), "repo:prod");
    CHECK_EQ(report.examined, 10);
    CHECK_EQ(report.to_string(),
             "verification failed: 1 failure, 0 unused bindings\n"
             "\n"
             "dependency cycle: std::string@y\n"
             "    cycle: std::string@y -> std::string@x -> std::string@y\n"
             "    bindings:\n"
             "        make std::string@y := app::never_text(+std::string@x) -> std::string (" +
                 at(y_line) +
                 ")\n"
                 "        make std::string@x {repo:prod} := app::never_text(+std::string@y) -> std::string (" +
                 at(x_for_prod_line) +
                 ")\n"
                 "    under: repo:prod\n"
                 "    counterexample: repo:prod");
    report = verify(real, from_y.exclude(Repo::prod));
    CHECK(report.ok());
    CHECK_EQ(report.to_string(), passed(7));

    // x needs y under prod, y needs x under dummy: the edges exist, but never together
    const Line y_for_dummy_line = next_line();
    const auto y_for_dummy = make<std::string>().named("y").tagged(Repo::dummy).from(needs_x);
    const auto y_for_prod = make<std::string>().named("y").tagged(Repo::prod).from(never);
    const Module apart = module(x_for_prod, x_for_dummy, y_for_dummy, y_for_prod);
    report = verify(apart, from_x.root(key_of<std::string>("y")));
    CHECK(report.ok());
    CHECK_EQ(report.to_string(), passed(12));
    // with x as the only root, y is needed under prod only: its binding for dummy never applies
    report = verify(apart, from_x);
    CHECK(report.failures.empty());
    REQUIRE_EQ(report.unused.size(), std::size_t{1});
    CHECK_EQ(condition(report.unused[0]), "repo:dummy");
    CHECK_EQ(report.examined, 8);
    CHECK_EQ(report.to_string(),
             "verification failed: 0 failures, 1 unused binding\n"
             "\n"
             "never selected under any permitted activation:\n"
             "    make std::string@y {repo:dummy} := app::never_text(+std::string@x) -> std::string (" +
                 at(y_for_dummy_line) + ")");
    CHECK_EQ(app::constructed, 0);
}

// From TestVerifyRefusesFaultyInput.
TEST(verify_refuses_faulty_input) {
    const Module good = module(make<int>().tagged(Repo::prod).from_value(1),
                               make<int>().tagged(Repo::dummy).from_value(2));
    const Verification number = Verification().roots<int>();
    struct Refusal {
        Verification verification;
        std::vector<std::string> reasons;
    };
    const int not_an_enumerator = 7;
    const std::vector<Refusal> refusals = {
        {Verification(), {"verification needs at least one root"}},
        {Verification().root(Key{}), {"root 0 has no type"}},
        {number.exclude(), {"exclusion 0 has no choices: it would forbid every activation"}},
        {number.exclude(static_cast<Repo>(not_an_enumerator)),
         {"exclusion 0: a value that is not an enumerator was given as a choice of the axis \"repo\""}},
        {number.exclude(Repo::prod, Repo::dummy),
         {"exclusion 0: two choices of the axis \"repo\": \"prod\" and \"dummy\""}},
        {number.exclude(Choice{}), {"exclusion 0: the default Choice is not a choice of any axis"}},
        {number.budget(0), {"the budget must be positive, got 0"}},
        {number.budget(-5), {"the budget must be positive, got -5"}},
        {number.exclude(World::mock).exclude(World::mock, World::real),
         {"exclusion 1: two choices of the axis \"world\": \"mock\" and \"real\""}},
        // everything that is wrong is reported, in the order of Gore
        {Verification().exclude().budget(0).exclude(Repo::prod, Repo::dummy),
         {"exclusion 0 has no choices: it would forbid every activation",
          "exclusion 1: two choices of the axis \"repo\": \"prod\" and \"dummy\"",
          "verification needs at least one root", "the budget must be positive, got 0"}},
    };
    for (const Refusal& refusal : refusals) {
        const Report report = verify(good, refusal.verification);
        CHECK(!report.ok());
        CHECK(!report.ran());
        CHECK(report.invalid_definitions.empty());
        CHECK_EQ(joined(report.invalid_options, " | "), joined(refusal.reasons, " | "));
        CHECK_EQ(report.to_string(), "verification did not run:\n    " + joined(refusal.reasons, "\n    "));
        CHECK(report.failures.empty());
        CHECK_EQ(report.examined, 0);
    }
    // two enumerations with one axis name cannot be told apart: Gore's axis that is declared twice
    Report report = verify(good, number.exclude(app::Staging::staging));
    CHECK(!report.ok());
    CHECK(!report.ran());
    CHECK(report.invalid_options.empty());
    REQUIRE_EQ(report.invalid_definitions.size(), std::size_t{1});
    CHECK_EQ(report.invalid_definitions[0].message,
             "the axis name \"repo\" is used by two enumerations: app::Repo and app::Staging");
    CHECK(report.to_string().starts_with("verification did not run:\n    "));
    CHECK(report.to_string().ends_with(report.invalid_definitions[0].message));
    // mistakes in definitions, wherever they are
    const Line faulty_line = next_line();
    const auto faulty = make<std::string>().tagged(Repo::prod, Repo::dummy).from_value("x");
    report = verify(module(good, faulty), number);
    CHECK(!report.ok());
    CHECK(!report.ran());
    CHECK(report.invalid_options.empty());
    REQUIRE_EQ(report.invalid_definitions.size(), std::size_t{1});
    CHECK(report.invalid_definitions[0].key == key_of<std::string>());
    CHECK_EQ(report.to_string(),
             "verification did not run:\n    " + at(faulty_line) +
                 ": binding of std::string: two choices of the axis \"repo\": \"prod\" and \"dummy\"");
    // also in the module of a subcontext
    const Module with_subcontext = module(good, make_subcontext<int>(module(faulty)));
    report = verify(with_subcontext, number);
    CHECK(!report.ran());
    CHECK_EQ(report.invalid_definitions.size(), std::size_t{1});
    // the same choice twice in an exclusion is one choice
    report = verify(good, number.exclude(Repo::prod, Repo::prod));
    CHECK(report.ok());
    CHECK_EQ(report.to_string(), passed(2));
}

// From TestVerifyBudget.
TEST(verify_budget) {
    app::constructed = 0;
    const Module application = modules::verified_app();
    const Verification permitted = modules::orders().exclude(Repo::prod, Scene::provided);
    const Report report = verify(application, permitted.budget(2));
    CHECK(!report.ok());
    CHECK(report.ran());
    CHECK(report.incomplete);
    CHECK_EQ(report.examined, 2);
    CHECK(report.unused.empty());
    CHECK_EQ(report.to_string(), "verification is incomplete: the budget was exhausted after 2 pairs of a key and a "
                                 "partial activation; nothing is proved");
    const int plenty = 1000;
    const Report enough = verify(application, permitted.budget(plenty));
    CHECK(enough.ok());
    CHECK(enough.examined < plenty);
    CHECK_EQ(enough.to_string(), passed(10));

    // The verification needs ten pairs. A budget below that leaves it incomplete after exactly the
    // budget, the budget of ten suffices.
    const int needed = 10;
    for (int budget = 1; budget < needed; ++budget) {
        const Report cut = verify(application, permitted.budget(budget));
        CHECK(!cut.ok());
        CHECK(cut.incomplete);
        CHECK_EQ(cut.examined, budget);
        CHECK(cut.failures.empty());
        CHECK(cut.unused.empty());
    }
    const Report exact = verify(application, permitted.budget(needed));
    CHECK(exact.ok());
    CHECK_EQ(exact.examined, needed);

    // An incomplete report keeps the failures that were found before the budget ran out, and is
    // not a success with allow_unused either.
    const Line text_line = next_line();
    const auto text = make<std::string>().from([](int) { return std::string(); });
    const Module holes = module(make<int>().tagged(Repo::prod, World::mock).from_value(1),
                                make<int>().tagged(Repo::dummy, World::real).from_value(2), text);
    const Verification from_text = Verification().roots<std::string>();
    const int before_the_second_corner = 7;
    const Report partial = verify(holes, from_text.budget(before_the_second_corner).allow_unused());
    CHECK(!partial.ok());
    CHECK(partial.incomplete);
    CHECK_EQ(partial.examined, before_the_second_corner);
    REQUIRE_EQ(partial.failures.size(), std::size_t{1});
    CHECK_EQ(partial.failures[0].regions, 1);
    CHECK(partial.to_string().starts_with("verification is incomplete: the budget was exhausted after 7 pairs of a key "
                                          "and a partial activation; nothing is proved\n"
                                          "\n"
                                          "missing binding: int\n"
                                          "    path: std::string -> int\n"
                                          "    needed by:\n"
                                          "        make std::string := "));
    CHECK(partial.to_string().ends_with(" (" + at(text_line) +
                                        ")\n"
                                        "    under: repo:prod, world:real\n"
                                        "    counterexample: repo:prod, world:real"));
    const Report whole = verify(holes, from_text.budget(before_the_second_corner + 1));
    CHECK(!whole.incomplete);
    CHECK_EQ(whole.examined, before_the_second_corner + 1);
    REQUIRE_EQ(whole.failures.size(), std::size_t{1});
    CHECK_EQ(whole.failures[0].regions, 2);
    CHECK_EQ(app::constructed, 0);
}

// Beyond verify_test.go: what the options mean at their edges. The expected reports are what Gore
// gives for the same modules.
TEST(verify_options_at_their_edges) {
    app::constructed = 0;
    const Module application = modules::verified_app();
    const Report failing = verify(application, modules::orders());
    // a root that is given twice is one root
    const Report twice = verify(application, Verification().roots<app::Orders, app::Orders, app::Logger>());
    CHECK_EQ(twice.to_string(), failing.to_string());
    CHECK_EQ(twice.examined, failing.examined);
    const Report reordered = verify(application, Verification().roots<app::Logger, app::Orders>());
    CHECK_EQ(reordered.to_string(), failing.to_string());
    CHECK_EQ(reordered.examined, failing.examined);
    // a provided key that the module binds is made by the module: its bindings do not become unused
    const Report provided = verify(application, modules::orders().provided<app::Logger, app::DBConfig>());
    CHECK(provided.ok());
    CHECK(provided.unused.empty());
    CHECK_EQ(provided.to_string(), passed(11));
    // Exclusions that forbid every activation leave nothing that could fail. Gore passes such a
    // verification; here it is said to be vacuous, and that is not a success.
    const Report nothing = verify(application, modules::orders().exclude(Repo::prod).exclude(Repo::dummy));
    CHECK(nothing.vacuous);
    CHECK(!nothing.ok());
    CHECK(nothing.failures.empty());
    CHECK_EQ(nothing.to_string(),
             "verification is vacuous: the exclusions forbid every activation, so nothing was verified");
    // an exclusion may name an axis that no binding mentions: the axis is part of the activations
    const Verification number = Verification().roots<int>();
    const Report elsewhere = verify(module(make<int>().from_value(1)), number.exclude(Repo::prod));
    CHECK(elsewhere.ok());
    CHECK_EQ(elsewhere.to_string(), passed(1));
    const Module in_the_real_world = module(make<int>().tagged(World::real).from_value(1));
    Report report = verify(in_the_real_world, number);
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    CHECK_EQ(report.failures[0].under.to_string(), "world:mock");
    CHECK_EQ(report.failures[0].counterexample.to_string(), "world:mock");
    report = verify(in_the_real_world, number.exclude(Repo::prod));
    REQUIRE_EQ(report.failures.size(), std::size_t{1});
    CHECK_EQ(report.failures[0].under.to_string(), "world:mock");
    CHECK_EQ(report.failures[0].counterexample.to_string(), "repo:dummy, world:mock");
    CHECK_EQ(report.examined, 3);
    CHECK_EQ(app::constructed, 0);
}

// ---- the gate at the level of the public interface ----

namespace {

using generated::Axis;

bool has_choice(const std::vector<Choice>& choices, const Choice& choice) {
    return std::ranges::find(choices, choice) != choices.end();
}

// has_all reports that an activation has every choice of a conjunction.
bool has_all(const std::vector<Choice>& activation, const std::vector<Choice>& conjunction) {
    return std::ranges::all_of(conjunction, [&](const Choice& choice) { return has_choice(activation, choice); });
}

bool on_axis(const std::vector<Choice>& choices, const Axis& axis) {
    return std::ranges::any_of(choices, [&](const Choice& choice) { return choice.axis() == axis.front().axis(); });
}

// complete_over reports that an activation has exactly one choice of every axis and nothing else.
bool complete_over(const std::vector<Choice>& activation, const std::vector<Axis>& axes) {
    return activation.size() == axes.size() && std::ranges::all_of(axes, [&](const Axis& axis) {
        return std::ranges::count_if(axis, [&](const Choice& choice) { return has_choice(activation, choice); }) == 1;
    });
}

// complete_activations lists every combination of one choice per axis.
std::vector<std::vector<Choice>> complete_activations(const std::vector<Axis>& axes) {
    std::vector<std::vector<Choice>> out{{}};
    for (const Axis& axis : axes) {
        std::vector<std::vector<Choice>> longer;
        for (const std::vector<Choice>& partial : out) {
            for (const Choice& choice : axis) {
                longer.push_back(partial);
                longer.back().push_back(choice);
            }
        }
        out = std::move(longer);
    }
    return out;
}

// excluding adds one exclusion to a verification. A conjunction has at most one choice per axis of
// a model.
Verification excluding(const Verification& verification, const std::vector<Choice>& conjunction) {
    switch (conjunction.size()) {
    case 1:
        return verification.exclude(conjunction[0]);
    case 2:
        return verification.exclude(conjunction[0], conjunction[1]);
    case 3:
        return verification.exclude(conjunction[0], conjunction[1], conjunction[2]);
    default:
        throw std::logic_error("a conjunction of " + std::to_string(conjunction.size()) + " choices");
    }
}

// identity names a defect that is not a cycle the way the solver tells defects apart: by kind, key
// and, for conflicts and modifications without a binding, the bindings concerned. The bindings of
// a missing binding are those that ask for it, which depends on the activation.
std::string identity(const Issue& issue, const std::vector<Binding>& bindings) {
    std::string out = std::string(to_string(issue.kind)) + " " + issue.key.to_string();
    if (issue.kind != IssueKind::missing_binding) {
        for (const Binding& binding : issue.bindings) {
            out += " #" + std::to_string(std::ranges::find(bindings, binding) - bindings.begin());
        }
    }
    return out;
}

bool same_issue(const Issue& a, const Issue& b) {
    return a.kind == b.kind && a.key == b.key && a.path == b.path && a.bindings == b.bindings && a.axis == b.axis &&
           a.cycle == b.cycle;
}

bool is_cycle(const Issue& issue) { return issue.kind == IssueKind::dependency_cycle; }

// Planned is the outcome of planning under one complete activation; no issues means a plan.
struct Planned {
    std::vector<Choice> activation;
    std::vector<Issue> issues;
};

// Everywhere is what planning under every permitted complete activation shows.
struct Everywhere {
    std::vector<Planned> outcomes;
    // a_plan is the first plan that was made, if any
    std::optional<Plan> a_plan;
    // in_plans are the bindings of the plans, made are the keys of their steps
    std::vector<Binding> in_plans;
    std::vector<Key> made;
    // defects names the defects that are not cycles, each once
    std::vector<std::string> defects;
    bool cycles = false;
    bool fails = false;
};

// Tally counts what a run of the comparison met.
struct Tally {
    int models = 0;
    int activations = 0;
    int failing = 0;
    int with_exclusions = 0;
    int counterexamples = 0;
    int cycles = 0;
    int conflicts = 0;
    int modifications_without_binding = 0;
    int unused = 0;
    int unused_told_exactly = 0;
    int produced = 0;
    int vacuous = 0;
};

// compare_with_planning verifies random modules and compares each report with planning under
// every complete activation that the exclusions permit:
//
//   - the report has failures exactly if some plan fails, and the defects it lists are the
//     defects that planning shows, each once;
//   - every counterexample is complete and permitted, planning under it reports the issue of the
//     failure, and planning fails that way under every permitted activation that agrees with the
//     partial activation of the failure;
//   - no binding reported as unused is in any plan or named in a failure; when no plan fails, the
//     unused bindings are exactly those that no plan uses, whose key some plan makes and whose
//     tags some permitted activation satisfies;
//   - neither verification nor planning runs a provider, although the providers count their runs:
//     producing a plan runs each of its providers once.
Tally compare_with_planning(const generated::Shape& shape, std::uint64_t seed, int models) {
    // how often an axis takes part in an exclusion, and how many exclusions a verification has at
    // most
    constexpr double excluded_axis = 0.5;
    constexpr int most_exclusions = 2;
    // one model in so many has a plan produced, as a control of the count of provider runs
    constexpr int produced_every = 10;

    generated::Random random(seed);
    const Injector injector;
    Tally tally;
    for (int number = 0; number < models; ++number) {
        const generated::Model model = generated::generate(random, shape);
        int runs = 0;
        const generated::Built built = generated::build(model, &runs);
        std::vector<Key> roots;
        Verification verification;
        for (int root : model.roots) {
            roots.push_back(built.keys[static_cast<std::size_t>(root)]);
            verification = verification.root(roots.back());
        }
        // every other model is verified with exclusions, over any axes of the model
        std::vector<std::vector<Choice>> exclusions;
        if (number % 2 == 1) {
            for (int count = random.below(most_exclusions + 1); count > 0; --count) {
                std::vector<Choice> conjunction;
                for (const Axis& axis : model.axes) {
                    if (random.chance(excluded_axis)) {
                        conjunction.push_back(generated::any_of(random, axis));
                    }
                }
                if (!conjunction.empty()) {
                    exclusions.push_back(conjunction);
                    verification = excluding(verification, conjunction);
                }
            }
        }
        const Report report = verify(injector, built.module, verification);

        // require ends the case, with the model, when something does not hold
        auto require = [&](bool held, const std::string& what,
                           std::source_location where = std::source_location::current()) {
            ++::testing::progress().checks;
            if (held) {
                return;
            }
            std::string model_text = "model " + std::to_string(number) + " of seed " + std::to_string(seed) + ":\n" +
                                     built.module.to_string() + "\nroots: " + keys(roots, ", ");
            for (const std::vector<Choice>& conjunction : exclusions) {
                model_text += "\nexcluded: " + Activation(conjunction).to_string();
            }
            ::testing::report(where, what + "\n" + model_text + "\n" + report.to_string());
            throw ::testing::Abort{};
        };
        require(report.ran() && !report.incomplete, "the verification did not finish");

        // the axes of the verification: those that a binding or an exclusion mentions
        std::vector<Axis> space;
        for (const Axis& axis : model.axes) {
            auto excludes = [&](const std::vector<Choice>& conjunction) { return on_axis(conjunction, axis); };
            auto tests = [&](const generated::Bind& bind) { return on_axis(bind.tags, axis); };
            if (std::ranges::any_of(exclusions, excludes) || std::ranges::any_of(model.binds, tests)) {
                space.push_back(axis);
            }
        }
        auto permitted = [&](const std::vector<Choice>& activation) {
            auto forbids = [&](const std::vector<Choice>& conjunction) { return has_all(activation, conjunction); };
            return std::ranges::none_of(exclusions, forbids);
        };

        // planning under every permitted complete activation
        Everywhere planning;
        for (const std::vector<Choice>& activation : complete_activations(space)) {
            if (!permitted(activation)) {
                continue;
            }
            ++tally.activations;
            const auto planned = injector.plan(built.module, Activation(activation), roots);
            if (planned.has_value()) {
                if (!planning.a_plan.has_value()) {
                    planning.a_plan = *planned;
                }
                planning.outcomes.push_back(Planned{activation, {}});
                std::vector<Binding>& in_plans = planning.in_plans;
                for (const Step& step : planned->steps()) {
                    planning.made.push_back(step.key);
                    if (step.binding.has_value()) {
                        in_plans.push_back(*step.binding);
                    }
                    in_plans.insert(in_plans.end(), step.modifications.begin(), step.modifications.end());
                    in_plans.insert(in_plans.end(), step.elements.begin(), step.elements.end());
                }
                continue;
            }
            const PlanningError& error = planned.error();
            require(error.definition_errors.empty() && error.activation_errors.empty() && !error.issues.empty(),
                    "planning under " + Activation(activation).to_string() + " was refused: " + error.to_string());
            planning.fails = true;
            planning.outcomes.push_back(Planned{activation, error.issues});
            for (const Issue& issue : error.issues) {
                require(issue.kind != IssueKind::unset_axis, "an unset axis under a complete activation");
                const std::string name = identity(issue, built.bindings);
                if (is_cycle(issue)) {
                    planning.cycles = true;
                } else if (!std::ranges::contains(planning.defects, name)) {
                    planning.defects.push_back(name);
                }
            }
        }
        require(report.failures.empty() == !planning.fails,
                std::to_string(report.failures.size()) + " failures reported, planning " +
                    (planning.fails ? "fails somewhere" : "never fails"));
        // no activation was planned exactly when the exclusions forbid them all
        require(report.vacuous == planning.outcomes.empty(),
                std::string("the report is ") + (report.vacuous ? "" : "not ") + "vacuous, and " +
                    std::to_string(planning.outcomes.size()) + " activations are permitted");
        require(report.ok() == (!planning.fails && report.unused.empty() && !report.vacuous),
                "ok() does not follow from the failures, the unused bindings and the permitted activations");
        tally.vacuous += report.vacuous ? 1 : 0;
        tally.models += 1;
        tally.failing += planning.fails ? 1 : 0;
        tally.with_exclusions += exclusions.empty() ? 0 : 1;

        // the failures are the defects that planning shows, each once
        std::vector<std::string> reported;
        for (const VerificationFailure& failure : report.failures) {
            if (!is_cycle(failure.issue)) {
                const std::string name = identity(failure.issue, built.bindings);
                require(!std::ranges::contains(reported, name), "the defect '" + name + "' is reported twice");
                reported.push_back(name);
            }
        }
        const bool reported_cycles =
            std::ranges::any_of(report.failures, [](const auto& failure) { return is_cycle(failure.issue); });
        std::ranges::sort(reported);
        std::ranges::sort(planning.defects);
        require(reported == planning.defects && reported_cycles == planning.cycles,
                "reported: " + joined(reported, "; ") + (reported_cycles ? "; cycles" : "") + "\nplanning shows: " +
                    joined(planning.defects, "; ") + (planning.cycles ? "; cycles" : ""));

        for (const VerificationFailure& failure : report.failures) {
            ++tally.counterexamples;
            const IssueKind kind = failure.issue.kind;
            tally.cycles += kind == IssueKind::dependency_cycle ? 1 : 0;
            tally.conflicts += kind == IssueKind::conflicting_bindings ? 1 : 0;
            tally.modifications_without_binding += kind == IssueKind::modification_without_binding ? 1 : 0;
            const std::vector<Choice>& example = failure.counterexample.choices();
            const std::string shown = failure.counterexample.to_string();
            const std::string under = failure.under.to_string();
            const std::string rendered = failure.to_string();
            require(complete_over(example, space) && permitted(example),
                    "the counterexample " + shown + " is not a complete permitted activation");
            require(has_all(example, failure.under.choices()),
                    "the counterexample " + shown + " does not agree with " + under);
            require(failure.regions >= 1, "a failure without a region");
            const auto planned = injector.plan(built.module, failure.counterexample, roots);
            require(!planned.has_value(), "planning succeeds under the counterexample " + shown + " of\n" + rendered);
            const std::vector<Issue>& found = planned.error().issues;
            require(std::ranges::any_of(found, [&](const Issue& issue) { return same_issue(issue, failure.issue); }),
                    "under " + shown + " planning reports\n" + planned.error().to_string() + "\nand not\n" + rendered);
            // every permitted activation that agrees with the partial activation fails that way
            for (const Planned& outcome : planning.outcomes) {
                if (!has_all(outcome.activation, failure.under.choices())) {
                    continue;
                }
                const std::string name = identity(failure.issue, built.bindings);
                const bool fails_that_way = std::ranges::any_of(outcome.issues, [&](const Issue& issue) {
                    return is_cycle(failure.issue) ? is_cycle(issue) : identity(issue, built.bindings) == name;
                });
                require(fails_that_way, "planning under " + Activation(outcome.activation).to_string() +
                                            ", which agrees with " + under + ", does not fail like\n" + rendered);
            }
        }

        for (const Binding& unused : report.unused) {
            ++tally.unused;
            const std::string shown = unused.to_string();
            require(std::ranges::contains(built.bindings, unused), shown + " is not a binding of the model");
            require(!std::ranges::contains(planning.in_plans, unused), shown + " is unused and is part of a plan");
            // a binding that a failure names is not listed a second time
            for (const VerificationFailure& failure : report.failures) {
                require(!std::ranges::contains(failure.issue.bindings, unused),
                        shown + " is unused and is named in\n" + failure.to_string());
            }
        }
        if (!planning.fails) {
            // every plan was seen whole, so what is unused can be told exactly
            std::vector<Binding> never_selected;
            std::string expected;
            for (std::size_t i = 0; i < model.binds.size(); ++i) {
                const Binding& binding = built.bindings[i];
                const bool could_apply = std::ranges::any_of(planning.outcomes, [&](const Planned& outcome) {
                    return has_all(outcome.activation, model.binds[i].tags);
                });
                const bool key_is_made = std::ranges::contains(planning.made, binding.key());
                if (key_is_made && could_apply && !std::ranges::contains(planning.in_plans, binding)) {
                    never_selected.push_back(binding);
                    expected += "\n    " + binding.to_string();
                }
            }
            require(report.unused == never_selected,
                    "the bindings that no plan selects although they could apply are:" + expected);
            ++tally.unused_told_exactly;
        }
        require(runs == 0, "verification or planning ran " + std::to_string(runs) + " providers");

        // The control: the count is not zero for want of counting. When a plan is produced, the
        // provider of every binding of the plan runs once.
        if (number % produced_every == 0 && planning.a_plan.has_value()) {
            std::size_t providers = 0;
            for (const Step& step : planning.a_plan->steps()) {
                providers += (step.kind == StepKind::make ? 1 : 0) + step.modifications.size() + step.elements.size();
            }
            const auto produced = injector.produce(*planning.a_plan);
            require(produced.has_value(), "the plan cannot be produced:\n" + planning.a_plan->to_string());
            require(static_cast<std::size_t>(runs) == providers,
                    std::to_string(runs) + " providers ran, the plan has " + std::to_string(providers) + ":\n" +
                        planning.a_plan->to_string());
            ++tally.produced;
        }
    }
    return tally;
}

void print(const char* name, const Tally& tally) {
    std::fprintf(stderr,
                 "    %s: %d modules, %d activations planned: %d fail somewhere, %d with exclusions,\n"
                 "    %d counterexamples replayed (%d cycles, %d conflicts, %d modifications without a binding),\n"
                 "    %d unused bindings, %d modules with the unused bindings told exactly, %d plans produced,\n"
                 "    %d modules whose exclusions forbid every activation\n",
                 name, tally.models, tally.activations, tally.failing, tally.with_exclusions, tally.counterexamples,
                 tally.cycles, tally.conflicts, tally.modifications_without_binding, tally.unused,
                 tally.unused_told_exactly, tally.produced, tally.vacuous);
}

// The models of both runs have up to seven keys, sets and modifications, over up to three axes.
constexpr int most_axes = 3;

}  // namespace

// From TestVerifyAgainstPlanning: the models have the shape of Gore's, without cycles and with an
// untagged definition for every key that is modified.
TEST(verify_against_planning) {
    const int models = 1500;
    const std::uint64_t seed = 77;
    const generated::Shape like_gore{.max_keys = generated::key_types,
                                     .max_axes = most_axes,
                                     .sets = true,
                                     .mutators = true,
                                     .back_edges = false,
                                     .bare_mutators = false};
    const Tally tally = compare_with_planning(like_gore, seed, models);
    print("the shape of Gore", tally);
    // the test must not lose its subject
    CHECK(tally.failing >= models / 4);
    CHECK(tally.counterexamples >= models / 4);
    CHECK(tally.unused >= models / 10);
    CHECK(tally.with_exclusions >= models / 5);
    CHECK(tally.unused_told_exactly >= models / 10);
    CHECK(tally.produced >= models / 50);
    // some exclusions forbid everything, and most do not
    CHECK(tally.vacuous >= 1);
    CHECK(tally.vacuous <= models / 10);
}

// Beyond TestVerifyAgainstPlanning: the same comparison on models whose bindings can depend on each
// other in a circle and whose modified keys may lack a definition, as the random problems of
// Gore's internal/solver/verify_test.go have them.
TEST(verify_against_planning_with_cycles_and_bare_modifications) {
    const int models = 1500;
    const std::uint64_t seed = 1984;
    const generated::Shape with_cycles{.max_keys = generated::key_types,
                                       .max_axes = most_axes,
                                       .sets = true,
                                       .mutators = true,
                                       .back_edges = true,
                                       .bare_mutators = true};
    const Tally tally = compare_with_planning(with_cycles, seed, models);
    print("with cycles", tally);
    CHECK(tally.failing >= models / 4);
    CHECK(tally.cycles >= models / 20);
    CHECK(tally.modifications_without_binding >= models / 50);
    CHECK(tally.unused >= models / 10);
}
