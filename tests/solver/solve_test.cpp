// The tests of planning: which binding every reached key gets under one activation.
//
// A port of internal/solver/solve_test.go of Gore (github.com/7mind/gore, MIT licence) at revision
// 742f5dd: every test, with the same cases and expectations; each case names the Go test it comes
// from. The two tests on random models draw from another generator than Go's, so their models are
// not Gore's; the guards that such a test has not lost its subject are kept.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/solver/problem.hpp"
#include "dicxx/solver/solve.hpp"
#include "solver/model.hpp"
#include "solver/random.hpp"
#include "solver/reporting.hpp"
#include "solver/upstream_expectations.hpp"

namespace {

namespace solver = dicxx::solver;

using namespace notation;
using conformance::position;
using reporting::error;
using reporting::fatal;
using reporting::note;
using solver::Index;
using solver::IssueKind;
using solver::Status;

using Indices = std::vector<Index>;

// planned translates a model and plans it under an activation; an error ends the case.
Planned planned(conformance::Model& m, const conformance::Activation& a,
                std::source_location where = std::source_location::current()) {
    std::expected<Planned, std::string> p = plan(m, a);
    if (!p) {
        fatal(p.error(), where);
    }
    return std::move(*p);
}

// solved plans a problem under an activation; an error ends the case.
solver::Solution solved(const solver::Compiled& c, const solver::Activation& a,
                        std::source_location where = std::source_location::current()) {
    std::expected<solver::Solution, std::string> sol = solver::solve(c, a);
    if (!sol) {
        fatal(sol.error(), where);
    }
    return std::move(*sol);
}

bool contains(const Indices& xs, Index x) {
    for (Index y : xs) {
        if (x == y) {
            return true;
        }
    }
    return false;
}

// Gore: TestUpstreamInjectorExpectations. The expectations are transcribed from upstream tests at
// izumi 27fc6cf7: distage-core/src/test/scala/izumi/distage/injector/AxisTest.scala and the
// injector assertions inside PlanVerifierTest.scala; the table is in upstream_expectations.hpp. A
// key that upstream leaves as an import shows as "import:key".
TEST(upstream_injector_expectations) {
    std::vector<upstream::InjectorCase> tests = upstream::injector_cases();
    for (upstream::InjectorCase& tt : tests) {
        for (const upstream::Expect& c : tt.cases) {
            const Planned p = planned(tt.model, act(c.act));
            const std::string got = render(tt.model, p.translation, p.solution);
            if (got != c.want) {
                error(std::format("{}\n  activation {{{}}}: got \"{}\", want \"{}\"; issues {}", tt.name, c.act, got,
                                  c.want, p.solution.issues));
            }
        }
    }
}

// Gore: TestMutators. Mutators are applied in declaration order when satisfied, dropped when
// contradicted, an error when their axis is unset, and their dependencies are reached.
TEST(mutators) {
    conformance::Model m = model("X", "",
                                 {def("x", "X", ""), mut("m1", "X", ""), mut("m2", "X", "repo:prod", "Y"),
                                  mut("m3", "X", ""), def("y", "Y", "")});
    declare(m, "repo", "dummy");
    Planned p = planned(m, act("repo:prod"));
    const std::size_t x = position(p.translation.key_index("X"));
    if (!p.solution.ok() || p.solution.mutators[x] != Indices{1, 2, 3} ||
        p.solution.status[position(p.translation.key_index("Y"))] != Status::bound) {
        fatal(std::format("prod: issues={} mutators={}", p.solution.issues, p.solution.mutators[x]));
    }
    p = planned(m, act("repo:dummy"));
    if (!p.solution.ok() || p.solution.mutators[x] != Indices{1, 3} ||
        p.solution.status[position(p.translation.key_index("Y"))] != Status::unreached) {
        fatal(std::format("dummy: issues={} mutators={}", p.solution.issues, p.solution.mutators[x]));
    }
    p = planned(m, act(""));
    if (p.solution.issues.size() != 1 || p.solution.issues[0].kind != IssueKind::undetermined_mutator ||
        p.solution.issues[0].axis != 0) {
        fatal(std::format("unset axis: {}", p.solution.issues));
    }

    // a mutator whose key has no definition under the activation
    m = model("X", "", {def("x", "X", "repo:prod"), mut("m1", "X", "")});
    declare(m, "repo", "dummy");
    p = planned(m, act("repo:dummy"));
    if (p.solution.issues.size() != 1 || p.solution.issues[0].kind != IssueKind::mutator_without_definition) {
        fatal(std::format("mutator without a definition: {}", p.solution.issues));
    }
}

// Gore: TestUnreachedBindingsAreNotExamined. A set element or a mutator on an unset axis fails only
// when its key is reached. Upstream refuses such a module wherever the binding is.
TEST(unreached_bindings_are_not_examined) {
    conformance::Model m = model("R", "S",
                                 {def("r", "R", ""), elem("e", "S", "repo:prod"), def("u", "U", ""),
                                  mut("mu", "U", "repo:prod"),
                                  // an outright conflict, unreached as well
                                  def("c1", "C", ""), def("c2", "C", "")});
    const Planned p = planned(m, act(""));
    if (!p.solution.ok()) {
        fatal(std::format("unreached keys were examined: {}", kinds(p.solution)));
    }
    const std::expected<solver::Activation, std::string> sa = p.translation.activation(act(""));
    if (!sa) {
        fatal(sa.error());
    }
    if (!conformance::upstream_module_wide_failure(m, p.translation, *sa)) {
        fatal("the model was meant to be one that upstream refuses");
    }
}

// Gore: TestProvidedFallbackAndMissing.
TEST(provided_fallback_and_missing) {
    // A depends on B and C; nothing binds B or C
    const conformance::Model m = model("A", "", {def("a", "A", "", "B", "C")});
    const std::expected<conformance::Translation, std::string> tr = conformance::translate(m);
    if (!tr) {
        fatal(tr.error());
    }
    const solver::Problem p = tr->problem();
    const Index a = tr->key_index("A");
    const Index b = tr->key_index("B");
    const Index c = tr->key_index("C");

    auto solve_with = [&p](auto&& modify) {
        solver::Problem q = p;
        // one more key, standing for B in an enclosing scope
        ++q.keys;
        q.is_set.push_back(false);
        q.provided.push_back(false);
        q.fallback.push_back(solver::none);
        modify(q);
        const std::expected<solver::Compiled, std::string> compiled = solver::compile(std::move(q));
        if (!compiled) {
            fatal(compiled.error());
        }
        return solved(*compiled, solver::Activation{});
    };
    const Index outer = p.keys;

    solver::Solution sol = solve_with([](solver::Problem&) {});
    if (sol.issues.size() != 2 || sol.issues[0].kind != IssueKind::missing || sol.issues[0].key != b ||
        sol.issues[1].key != c) {
        fatal(std::format("both unbound: {}", sol.issues));
    }
    // a failed key is recorded and the others are still resolved
    if (sol.status[position(a)] != Status::bound || sol.status[position(b)] != Status::failed) {
        fatal(std::format("statuses: {}", sol.status));
    }
    if (const Indices got = sol.path(c); got != Indices{a, c}) {
        fatal(std::format("path to C = {}", got));
    }

    sol = solve_with([b, c](solver::Problem& q) {
        q.provided[position(b)] = true;
        q.provided[position(c)] = true;
    });
    if (!sol.ok() || sol.status[position(b)] != Status::imported || sol.order != Indices{b, c, a}) {
        fatal(std::format("provided: issues={} status={} order={}", sol.issues, sol.status, sol.order));
    }

    // B falls back to the outer key, which is provided there; C stays unbound
    sol = solve_with([b, outer](solver::Problem& q) {
        q.fallback[position(b)] = outer;
        q.provided[position(outer)] = true;
    });
    if (sol.issues.size() != 1 || sol.issues[0].key != c || sol.status[position(b)] != Status::delegated ||
        sol.status[position(outer)] != Status::imported) {
        fatal(std::format("fallback: issues={} status={}", sol.issues, sol.status));
    }
    // a fallback is used only when nothing binds the key here
    solver::Problem q = p;
    q.bindings.push_back(solver::Binding{b, solver::Kind::define, {}, {}});
    q.fallback[position(b)] = c;
    const std::expected<solver::Compiled, std::string> compiled = solver::compile(std::move(q));
    if (!compiled) {
        fatal(compiled.error());
    }
    sol = solved(*compiled, solver::Activation{});
    if (sol.status[position(b)] != Status::bound) {
        fatal(std::format("a bound key delegated: {}", sol.status));
    }
}

// Not in Gore: its tests and its generators never give one key both a fallback and a provider
// outside, so the order of the two, which Gore's solver and its specification fix (the fallback
// first), was held by nothing.
TEST(a_fallback_comes_before_what_the_outside_provides) {
    // A depends on B; nothing binds B; B has a fallback and is also provided from outside
    const conformance::Model m = model("A", "", {def("a", "A", "", "B")});
    const std::expected<conformance::Translation, std::string> tr = conformance::translate(m);
    if (!tr) {
        fatal(tr.error());
    }
    solver::Problem q = tr->problem();
    const Index b = tr->key_index("B");
    const Index outer = q.keys;
    ++q.keys;
    q.is_set.push_back(false);
    q.provided.push_back(true);
    q.fallback.push_back(solver::none);
    q.fallback[position(b)] = outer;
    q.provided[position(b)] = true;
    const std::expected<solver::Compiled, std::string> compiled = solver::compile(std::move(q));
    if (!compiled) {
        fatal(compiled.error());
    }
    const solver::Solution sol = solved(*compiled, solver::Activation{});
    if (!sol.ok() || sol.status[position(b)] != Status::delegated || sol.status[position(outer)] != Status::imported) {
        fatal(std::format("issues={} status={}", sol.issues, sol.status));
    }
}

// Gore: TestCycle.
TEST(cycle) {
    conformance::Model m = model(
        "A", "", {def("a", "A", "", "B"), def("b", "B", "", "C"), def("c1", "C", "x:1", "A"), def("c2", "C", "x:2")});
    Planned p = planned(m, act("x:1"));
    if (p.solution.issues.size() != 1 || p.solution.issues[0].kind != IssueKind::cycle) {
        fatal(std::format("expected one cycle, got {}", p.solution.issues));
    }
    const Indices want{p.translation.key_index("A"), p.translation.key_index("B"), p.translation.key_index("C")};
    if (p.solution.issues[0].cycle != want) {
        fatal(std::format("cycle = {}, want {}", p.solution.issues[0].cycle, want));
    }
    // the cycle exists only under x:1
    p = planned(m, act("x:2"));
    if (!p.solution.ok()) {
        fatal(std::format("no cycle under x:2, got {}", p.solution.issues));
    }
    // a key that depends on itself
    conformance::Model self = model("A", "", {def("a", "A", "", "A")});
    p = planned(self, act(""));
    if (p.solution.issues.size() != 1 || p.solution.issues[0].kind != IssueKind::cycle) {
        fatal(std::format("self-dependency: {}", p.solution.issues));
    }
}

// Gore: TestUndeterminedSelectionIsReported.
TEST(undetermined_selection_is_reported) {
    conformance::Model m = model("T", "", {def("only", "T", "repo:prod")});
    Planned p = planned(m, act(""));
    if (!p.solution.ok() || p.solution.undetermined != Indices{0}) {
        fatal(std::format("issues={} undetermined={}", p.solution.issues, p.solution.undetermined));
    }
    p = planned(m, act("repo:prod"));
    if (!p.solution.undetermined.empty()) {
        fatal(std::format("a satisfied binding reported as undetermined: {}", p.solution.undetermined));
    }
}

// Gore: TestCompileRejectsMalformedProblems.
TEST(compile_rejects_malformed_problems) {
    using solver::Binding;
    using solver::Kind;
    using solver::Problem;
    // a value that no kind of binding has
    constexpr Kind unknown_kind = static_cast<Kind>(9);
    auto base = [] {
        return Problem{.axes = {2},
                       .keys = 2,
                       .bindings = {},
                       .is_set = {false, true},
                       .provided = {false, false},
                       .fallback = {solver::none, solver::none},
                       .roots = {}};
    };
    struct Malformed {
        std::string_view name;
        void (*modify)(Problem&);
    };
    const std::vector<Malformed> bad{
        {"per-key slice length", [](Problem& p) { p.is_set.resize(1); }},
        {"axis without choices", [](Problem& p) { p.axes[0] = 0; }},
        {"binding key", [](Problem& p) { p.bindings = {Binding{5, Kind::define, {}, {}}}; }},
        {"tag axis", [](Problem& p) { p.bindings = {Binding{0, Kind::define, {{3, 0}}, {}}}; }},
        {"tag choice", [](Problem& p) { p.bindings = {Binding{0, Kind::define, {{0, 2}}, {}}}; }},
        {"two tags on one axis", [](Problem& p) { p.bindings = {Binding{0, Kind::define, {{0, 0}, {0, 1}}, {}}}; }},
        {"dependency", [](Problem& p) { p.bindings = {Binding{0, Kind::define, {}, {9}}}; }},
        {"definition of a set", [](Problem& p) { p.bindings = {Binding{1, Kind::define, {}, {}}}; }},
        {"mutator of a set", [](Problem& p) { p.bindings = {Binding{1, Kind::mutate, {}, {}}}; }},
        {"element of a non-set", [](Problem& p) { p.bindings = {Binding{0, Kind::element, {}, {}}}; }},
        {"root", [](Problem& p) { p.roots = {2}; }},
        {"fallback to itself", [](Problem& p) { p.fallback[0] = 0; }},
        {"fallback out of range", [](Problem& p) { p.fallback[0] = 7; }},
        {"unknown kind of binding", [](Problem& p) { p.bindings = {Binding{0, unknown_kind, {}, {}}}; }},
        // Not in Gore, which refuses a negative number of keys because no length equals it: the
        // port compares the lengths as unsigned numbers and has a branch of its own for the sign.
        {"negative number of keys",
         [](Problem& p) {
             p.keys = -1;
             p.is_set.clear();
             p.provided.clear();
             p.fallback.clear();
         }},
    };
    if (const auto compiled = solver::compile(base()); !compiled) {
        fatal(std::format("the base problem is valid: {}", compiled.error()));
    }
    for (const Malformed& malformed : bad) {
        Problem p = base();
        malformed.modify(p);
        if (solver::compile(std::move(p))) {
            error(std::format("{}: accepted", malformed.name));
        }
    }
    const std::expected<solver::Compiled, std::string> c = solver::compile(base());
    struct Unfit {
        std::string_view name;
        solver::Activation activation;
    };
    for (const Unfit& unfit : std::vector<Unfit>{{"too short", {}}, {"choice out of range", {2}}, {"negative", {-2}}}) {
        if (solver::solve(*c, unfit.activation)) {
            error(std::format("activation {}: accepted", unfit.name));
        }
    }
}

// The random models of TestOrderIsTopologicalAndDeterministic.
constexpr std::uint64_t order_seed = 1;
constexpr int order_models = 3000;
constexpr conformance::GenOptions order_options{.sets = true, .mutators = true, .max_keys = 10, .max_axes = 4};
// Not in Gore: the least number of pairs of a key and a dependency that the test must have
// compared, so that a generator which stops producing plans is noticed.
constexpr int least_ordered_pairs = 4000;

// Gore: TestOrderIsTopologicalAndDeterministic. Order lists every key after its dependencies, and
// solving twice gives the same solution.
TEST(order_is_topological_and_deterministic) {
    // the position of a key that the order does not list
    constexpr int not_ordered = -1;
    sampling::Source r(order_seed);
    int plans = 0;
    int ordered_pairs = 0;
    for (int i = 0; i < order_models; ++i) {
        const conformance::Model m = conformance::generate(r, std::format("m{}", i), order_options);
        const std::expected<conformance::Translation, std::string> tr = conformance::translate(m);
        if (!tr) {
            fatal(tr.error());
        }
        for (const conformance::Activation& a : conformance::activations(m, false)) {
            const std::expected<solver::Activation, std::string> sa = tr->activation(a);
            if (!sa) {
                fatal(sa.error());
            }
            const solver::Solution sol = solved(tr->compiled, *sa);
            const solver::Solution again = solved(tr->compiled, *sa);
            if (sol != again) {
                fatal(std::format("model {}: two runs differ", i));
            }
            if (!sol.ok()) {
                continue;
            }
            ++plans;
            std::vector<int> pos(tr->keys.size(), not_ordered);
            for (std::size_t j = 0; j < sol.order.size(); ++j) {
                pos[position(sol.order[j])] = static_cast<int>(j);
            }
            for (Index k : sol.order) {
                Indices deps;
                auto add_deps = [&](Index binding) {
                    const Indices& of_binding = tr->problem().bindings[position(binding)].deps;
                    deps.insert(deps.end(), of_binding.begin(), of_binding.end());
                };
                if (const Index d = sol.def[position(k)]; d != solver::none) {
                    add_deps(d);
                }
                for (Index binding : sol.mutators[position(k)]) {
                    add_deps(binding);
                }
                for (Index binding : sol.members[position(k)]) {
                    add_deps(binding);
                }
                for (Index d : deps) {
                    ++ordered_pairs;
                    if (pos[position(d)] == not_ordered || pos[position(d)] >= pos[position(k)]) {
                        fatal(std::format("model {} under {{{}}}: {} is ordered before its dependency {}\n{}", i,
                                          a.to_string(), tr->keys[position(k)], tr->keys[position(d)],
                                          conformance::protocol(m, {}, {})));
                    }
                }
            }
        }
    }
    if (ordered_pairs < least_ordered_pairs) {
        fatal(std::format("the test lost its subject: {} plans, {} dependencies compared", plans, ordered_pairs));
    }
    note(std::format("{} models: {} successful plans, {} pairs of a key and a dependency in the right order",
                     order_models, plans, ordered_pairs));
}

// The random models of TestCompletionsPreserveASuccessfulPlan.
constexpr std::uint64_t completions_seed = 99;
constexpr int completions_models = 4000;
constexpr conformance::GenOptions completions_options{.sets = true,
                                                      .mutators = true,
                                                      .max_keys = conformance::default_max_keys,
                                                      .max_axes = conformance::default_max_axes};
// The least number of pairs of a successful partial plan and a completion that the test must have
// compared.
constexpr int least_checked_pairs = 5000;

// Gore: TestCompletionsPreserveASuccessfulPlan. A plan that succeeds under a partial activation
// survives every completion of it: no key gets another binding and nothing new is reached. The only
// possible change is that a definition which was the sole candidate while one of its axes was unset
// disappears.
TEST(completions_preserve_a_successful_plan) {
    sampling::Source r(completions_seed);
    int checked = 0;
    int identical = 0;
    int shrunk = 0;
    for (int i = 0; i < completions_models; ++i) {
        const conformance::Model m = conformance::generate(r, std::format("m{}", i), completions_options);
        const std::expected<conformance::Translation, std::string> tr = conformance::translate(m);
        if (!tr) {
            fatal(tr.error());
        }
        auto solve_named = [&tr](const conformance::Activation& named) {
            const std::expected<solver::Activation, std::string> activation = tr->activation(named);
            if (!activation) {
                fatal(activation.error());
            }
            return solved(tr->compiled, *activation);
        };
        const std::vector<conformance::Activation> complete = conformance::activations(m, false);
        for (const conformance::Activation& a : conformance::activations(m, true)) {
            if (a.size() == m.axes.size()) {
                continue;
            }
            const solver::Solution base = solve_named(a);
            if (!base.ok()) {
                continue;
            }
            for (const conformance::Activation& c : complete) {
                bool extends = true;
                for (const conformance::Point& point : a.points()) {
                    const std::string* value = c.find(point.axis);
                    extends = extends && value != nullptr && *value == point.value;
                }
                if (!extends) {
                    continue;
                }
                ++checked;
                const solver::Solution got = solve_named(c);
                bool same = true;
                for (const solver::Issue& is : got.issues) {
                    // the only admissible change: a key lost its sole, undetermined definition
                    if (is.kind != IssueKind::missing || base.def[position(is.key)] == solver::none ||
                        !contains(base.undetermined, base.def[position(is.key)])) {
                        fatal(std::format(
                            "model {}: the plan under {{{}}} succeeds, under {{{}}} there is {} for {}\n{}", i,
                            a.to_string(), c.to_string(), is.kind, tr->keys[position(is.key)],
                            conformance::protocol(m, {}, {})));
                    }
                    same = false;
                }
                for (std::size_t k = 0; k < got.status.size(); ++k) {
                    if (got.status[k] != Status::bound) {
                        continue;
                    }
                    if (base.status[k] != Status::bound || got.def[k] != base.def[k] ||
                        got.mutators[k] != base.mutators[k] || got.members[k] != base.members[k]) {
                        fatal(std::format(
                            "model {}: key {} is resolved differently under {{{}}} and under its completion {{{}}}\n{}",
                            i, tr->keys[k], a.to_string(), c.to_string(), conformance::protocol(m, {}, {})));
                    }
                }
                if (same) {
                    ++identical;
                } else {
                    ++shrunk;
                }
            }
        }
    }
    if (checked < least_checked_pairs || shrunk == 0) {
        fatal(std::format("the test lost its subject: {} pairs checked, {} with a lost binding", checked, shrunk));
    }
    note(std::format("{} (successful partial plan, completion) pairs: {} identical, {} lost a definition that was "
                     "selected with an unset axis",
                     checked, identical, shrunk));
}

}  // namespace
