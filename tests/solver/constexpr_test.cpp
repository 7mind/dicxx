// The solver during constant evaluation.
//
// The functions that plan and verify at run time are evaluated by the compiler here: on small
// problems for which every field of the answer is written out, and on the tables of
// upstream_expectations.hpp. The same checks are made again at run time, and the answers that the
// compiler computed for the small problems are carried into the program and compared there with
// the answers of the running code.
//
// The problems are written in the notation of model.hpp or directly. The expected solutions and
// verdicts are also what the solver of Gore (github.com/7mind/gore) at revision 742f5dd answers to
// the same problems.
//
// constexpr_failure_test.cpp, the other part of this program, has the message of a verification
// that fails during constant evaluation.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <expected>
#include <format>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/solver/problem.hpp"
#include "dicxx/solver/solve.hpp"
#include "dicxx/solver/verify.hpp"
#include "solver/model.hpp"
#include "solver/reporting.hpp"
#include "solver/static_text.hpp"
#include "solver/upstream_expectations.hpp"

namespace {

namespace solver = dicxx::solver;

using conformance::position;
using notation::act;
using notation::conjunction;
using notation::declare;
using notation::def;
using notation::elem;
using notation::model;
using notation::mut;
using notation::plan;
using notation::render;
using notation::unused_ids;
using solver::Index;
using solver::none;
using solver::Problem;
using solver::Solution;
using solver::unset;
using solver::Verdict;
using solver::VerifyOptions;

// ---- what the solver is asked, and what it must answer ----

// Plan is a problem, an activation, and every field of the solution that the solver must return.
struct Plan {
    std::string_view name;
    Problem problem;
    solver::Activation activation;
    Solution expected;
};

// Verification is a problem, the options of a verification, and every field of the verdict that
// the solver must return.
struct Verification {
    std::string_view name;
    Problem problem;
    VerifyOptions options;
    Verdict expected;
};

// planned makes a plan of a model and an activation of the notation. A choice that only the
// activation names is declared first, as in the tests of planning.
constexpr Plan planned(std::string_view name, conformance::Model m, std::string_view activation, Solution expected) {
    const conformance::Activation named = act(activation);
    const std::expected<notation::Planned, std::string> p = plan(m, named);
    if (!p) {
        throw std::logic_error(p.error());
    }
    std::expected<solver::Activation, std::string> a = p->translation.activation(named);
    if (!a) {
        throw std::logic_error(a.error());
    }
    return Plan{name, p->translation.problem(), std::move(*a), std::move(expected)};
}

// verified makes a verification of a model and exclusions of the notation.
constexpr Verification verified(std::string_view name, const conformance::Model& m,
                                const std::vector<std::string_view>& exclusions, int budget, bool keep_all_findings,
                                Verdict expected) {
    const std::expected<conformance::Translation, std::string> tr = conformance::translate(m);
    if (!tr) {
        throw std::logic_error(tr.error());
    }
    VerifyOptions options{.excluded = {}, .budget = budget, .keep_all_findings = keep_all_findings};
    for (std::string_view exclusion : exclusions) {
        options.excluded.push_back(conjunction(*tr, exclusion));
    }
    return Verification{name, tr->problem(), std::move(options), std::move(expected)};
}

constexpr Solution answer(const Problem& problem, const solver::Activation& activation) {
    const std::expected<solver::Compiled, std::string> c = solver::compile(problem);
    if (!c) {
        throw std::logic_error(c.error());
    }
    std::expected<Solution, std::string> sol = solver::solve(*c, activation);
    if (!sol) {
        throw std::logic_error(sol.error());
    }
    return std::move(*sol);
}

constexpr Verdict answer(const Problem& problem, const VerifyOptions& options) {
    const std::expected<solver::Compiled, std::string> c = solver::compile(problem);
    if (!c) {
        throw std::logic_error(c.error());
    }
    std::expected<Verdict, std::string> v = solver::verify(*c, options);
    if (!v) {
        throw std::logic_error(v.error());
    }
    return std::move(*v);
}

// ---- the modules ----

// application has a chain of definitions, a mutator and a set. Its keys are numbered Plugins 0,
// App 1, Repo 2, Db 3; its axes mode (fast 0, slow 1) and repo (dummy 0, prod 1); its bindings in
// the order of the list.
constexpr conformance::Model application() {
    conformance::Model m = model("App", "Plugins",
                                 {def("app", "App", "", "Repo", "Plugins"), def("prodRepo", "Repo", "repo:prod", "Db"),
                                  def("dummyRepo", "Repo", "repo:dummy"), mut("cached", "Repo", "mode:fast"),
                                  def("db", "Db", ""), elem("metrics", "Plugins", "", "Db"),
                                  elem("audit", "Plugins", "repo:prod")});
    declare(m, "mode", "slow");
    return m;
}

// sole has one definition of T, tagged on two axes.
constexpr conformance::Model sole() {
    return model("T", "", {def("only", "T", "repo:prod mode:prod", "U"), def("u", "U", "")});
}

// preferred has a default beside a binding for repo:prod; repo has a second choice, dummy 0.
constexpr conformance::Model preferred() {
    conformance::Model m = model("T", "", {def("default", "T", ""), def("prod", "T", "repo:prod")});
    declare(m, "repo", "dummy");
    return m;
}

// unmade has a mutator of X and a definition of X for repo:prod only; repo has a second choice,
// dummy 0.
constexpr conformance::Model unmade() {
    conformance::Model m = model("X", "", {def("x", "X", "repo:prod"), mut("m1", "X", "")});
    declare(m, "repo", "dummy");
    return m;
}

// holes binds K in two corners of two axes and leaves the other two uncovered, although each axis
// taken alone is covered.
constexpr conformance::Model holes() {
    return model("K", "", {def("b10", "K", "x0:v1 x1:v0"), def("b11", "K", "x0:v0 x1:v1")});
}

// circle has a cycle of X (key 0) and Y (key 1) under repo:prod only; repo is dummy 0, prod 1.
constexpr conformance::Model circle() {
    return model("Y", "", {def("xp", "X", "repo:prod", "Y"), def("xd", "X", "repo:dummy"), def("y", "Y", "", "X")});
}

// region fails under s:v1 q:v0, where nothing binds K. Its keys are R 0, K 1, Y 2, Z 3; its axes
// p, q and s, with v0 0 and v1 1.
constexpr conformance::Model region() {
    return model("R", "",
                 {def("r0", "R", "s:v0", "K"), def("r1", "R", "s:v1", "K"), def("k1", "K", "q:v1"),
                  def("y", "Y", "q:v0"), def("z0", "Z", "p:v0"), def("z1", "Z", "p:v1")});
}

// outside is written directly, with what a model cannot say: A (key 0) needs B and C, nothing binds
// them; B falls back to key 3, which the outside provides, as it provides C.
constexpr Problem outside() {
    return Problem{.axes = {},
                   .keys = 4,
                   .bindings = {{0, solver::Kind::define, {}, {1, 2}}},
                   .is_set = {false, false, false, false},
                   .provided = {false, false, true, true},
                   .fallback = {none, 3, none, none},
                   .roots = {0}};
}

// ---- the plans ----

constexpr std::vector<Plan> plans() {
    using enum solver::IssueKind;
    using enum solver::Status;
    std::vector<Plan> out;
    out.push_back(planned("planning under a complete activation", application(), "repo:prod mode:fast",
                          Solution{.status = {bound, bound, bound, bound},
                                   .def = {none, 0, 1, 4},
                                   .mutators = {{}, {}, {3}, {}},
                                   .members = {{5, 6}, {}, {}, {}},
                                   .order = {3, 2, 0, 1},
                                   .parent = {1, none, 1, 2},
                                   .undetermined = {},
                                   .issues = {}}));
    out.push_back(planned("planning under another complete activation", application(), "repo:dummy mode:slow",
                          Solution{.status = {bound, bound, bound, bound},
                                   .def = {none, 0, 2, 4},
                                   .mutators = {{}, {}, {}, {}},
                                   .members = {{5}, {}, {}, {}},
                                   .order = {2, 3, 0, 1},
                                   .parent = {1, none, 1, 0},
                                   .undetermined = {},
                                   .issues = {}}));
    out.push_back(planned("planning under a partial activation: the sole definition is selected with an unset axis",
                          sole(), "mode:prod",
                          Solution{.status = {bound, bound},
                                   .def = {0, 1},
                                   .mutators = {{}, {}},
                                   .members = {{}, {}},
                                   .order = {1, 0},
                                   .parent = {none, 0},
                                   .undetermined = {0},
                                   .issues = {}}));
    out.push_back(planned("a completion removes the definition that was selected with an unset axis", sole(),
                          "mode:prod repo:dummy",
                          Solution{.status = {failed, unreached},
                                   .def = {none, none},
                                   .mutators = {{}, {}},
                                   .members = {{}, {}},
                                   .order = {},
                                   .parent = {none, none},
                                   .undetermined = {},
                                   .issues = {{missing, 0, {}, none, {}}}}));
    out.push_back(planned("a mutator on an unset axis", application(), "repo:dummy",
                          Solution{.status = {bound, bound, failed, bound},
                                   .def = {none, 0, none, 4},
                                   .mutators = {{}, {}, {}, {}},
                                   .members = {{5}, {}, {}, {}},
                                   .order = {3, 0, 1},
                                   .parent = {1, none, 1, 0},
                                   .undetermined = {},
                                   .issues = {{undetermined_mutator, 2, {3}, 0, {}}}}));
    out.push_back(planned("specificity: the tagged binding beside a default, under its choice", preferred(),
                          "repo:prod",
                          Solution{.status = {bound},
                                   .def = {1},
                                   .mutators = {{}},
                                   .members = {{}},
                                   .order = {0},
                                   .parent = {none},
                                   .undetermined = {},
                                   .issues = {}}));
    out.push_back(planned("specificity: the default beside a tagged binding, under another choice", preferred(),
                          "repo:dummy",
                          Solution{.status = {bound},
                                   .def = {0},
                                   .mutators = {{}},
                                   .members = {{}},
                                   .order = {0},
                                   .parent = {none},
                                   .undetermined = {},
                                   .issues = {}}));
    out.push_back(planned("specificity: a default and a tagged binding conflict without a choice", preferred(), "",
                          Solution{.status = {failed},
                                   .def = {none},
                                   .mutators = {{}},
                                   .members = {{}},
                                   .order = {},
                                   .parent = {none},
                                   .undetermined = {},
                                   .issues = {{conflict, 0, {0, 1}, none, {}}}}));
    out.push_back(planned("specificity: {a:1,b:1} does not beat {c:1}",
                          model("T", "", {def("ab", "T", "a:1 b:1"), def("c", "T", "c:1")}), "a:1 b:1 c:1",
                          Solution{.status = {failed},
                                   .def = {none},
                                   .mutators = {{}},
                                   .members = {{}},
                                   .order = {},
                                   .parent = {none},
                                   .undetermined = {},
                                   .issues = {{conflict, 0, {0, 1}, none, {}}}}));
    out.push_back(planned("specificity: {a:1,b:1} beats {a:1}",
                          model("T", "", {def("a", "T", "a:1"), def("ab", "T", "a:1 b:1")}), "a:1 b:1",
                          Solution{.status = {bound},
                                   .def = {1},
                                   .mutators = {{}},
                                   .members = {{}},
                                   .order = {0},
                                   .parent = {none},
                                   .undetermined = {},
                                   .issues = {}}));
    out.push_back(planned("a missing binding", model("A", "", {def("a", "A", "", "B", "C"), def("c", "C", "")}), "",
                          Solution{.status = {bound, failed, bound},
                                   .def = {0, none, 1},
                                   .mutators = {{}, {}, {}},
                                   .members = {{}, {}, {}},
                                   .order = {2, 0},
                                   .parent = {none, 0, 0},
                                   .undetermined = {},
                                   .issues = {{missing, 1, {}, none, {}}}}));
    out.push_back(planned("a conflict of two untagged bindings",
                          model("F1", "", {def("1", "F1", ""), def("2", "F1", "")}), "",
                          Solution{.status = {failed},
                                   .def = {none},
                                   .mutators = {{}},
                                   .members = {{}},
                                   .order = {},
                                   .parent = {none},
                                   .undetermined = {},
                                   .issues = {{conflict, 0, {0, 1}, none, {}}}}));
    out.push_back(planned("an element on an unset axis",
                          model("S", "S", {elem("e1", "S", "repo:prod"), elem("e5", "S", "")}), "",
                          Solution{.status = {failed},
                                   .def = {none},
                                   .mutators = {{}},
                                   .members = {{}},
                                   .order = {},
                                   .parent = {none},
                                   .undetermined = {},
                                   .issues = {{undetermined_element, 0, {0}, 0, {}}}}));
    out.push_back(planned("the elements of a set under a choice",
                          model("S", "S", {elem("e1", "S", "repo:prod"), elem("e5", "S", "")}), "repo:prod",
                          Solution{.status = {bound},
                                   .def = {none},
                                   .mutators = {{}},
                                   .members = {{0, 1}},
                                   .order = {0},
                                   .parent = {none},
                                   .undetermined = {},
                                   .issues = {}}));
    out.push_back(planned("a cycle",
                          model("A", "",
                                {def("a", "A", "", "B"), def("b", "B", "", "C"), def("c1", "C", "x:1", "A"),
                                 def("c2", "C", "x:2")}),
                          "x:1",
                          Solution{.status = {bound, bound, bound},
                                   .def = {0, 1, 2},
                                   .mutators = {{}, {}, {}},
                                   .members = {{}, {}, {}},
                                   .order = {2, 1, 0},
                                   .parent = {none, 0, 1},
                                   .undetermined = {},
                                   .issues = {{cycle, 0, {}, none, {0, 1, 2}}}}));
    out.push_back(Plan{"a fallback and keys that the outside provides", outside(), solver::Activation{},
                       Solution{.status = {bound, delegated, imported, imported},
                                .def = {0, none, none, none},
                                .mutators = {{}, {}, {}, {}},
                                .members = {{}, {}, {}, {}},
                                .order = {3, 1, 2, 0},
                                .parent = {none, 0, 0, 1},
                                .undetermined = {},
                                .issues = {}}});
    return out;
}

// ---- the verifications ----

// The options of a verification that asks for nothing special.
constexpr int whole_budget = solver::default_budget;
constexpr bool findings_once = false;
constexpr bool every_finding = true;
// A budget that ends a verification after the first pair of a key and a partial activation.
constexpr int one_pair = 1;

// plain_options are the options of a verification without exclusions.
constexpr VerifyOptions plain_options() {
    return VerifyOptions{.excluded = {}, .budget = whole_budget, .keep_all_findings = findings_once};
}

constexpr std::vector<Verification> verifications() {
    using enum solver::IssueKind;
    const solver::Issue k_is_missing{missing, 0, {}, none, {}};
    std::vector<Verification> out;
    out.push_back(verified("verification over all complete activations that passes",
                           model("F1", "",
                                 {def("A", "F1", "a1:a"), def("B", "F1", "a1:b", "F2"), def("C", "F2", "a2:c"),
                                  def("D", "F2", "a2:d")}),
                           {}, whole_budget, findings_once,
                           Verdict{.findings = {},
                                   .reached = {true, true},
                                   .used = {true, true, true, true},
                                   .unused = {},
                                   .incomplete = false,
                                   .examined = 6,
                                   .all = {}}));
    out.push_back(verified("verification that fails: the finding, its cube and its counterexample", holes(), {},
                           whole_budget, findings_once,
                           Verdict{.findings = {{k_is_missing, {0, 0}, {0, 0}, 2}},
                                   .reached = {true},
                                   .used = {true, true},
                                   .unused = {},
                                   .incomplete = false,
                                   .examined = 7,
                                   .all = {}}));
    out.push_back(verified("every finding as it is made", holes(), {}, whole_budget, every_finding,
                           Verdict{.findings = {{k_is_missing, {0, 0}, {0, 0}, 2}},
                                   .reached = {true},
                                   .used = {true, true},
                                   .unused = {},
                                   .incomplete = false,
                                   .examined = 7,
                                   .all = {{k_is_missing, {0, 0}, {0, 0}, 0}, {k_is_missing, {1, 1}, {1, 1}, 0}}}));
    out.push_back(verified("exclusions that remove the failure", holes(), {"x0:v0 x1:v0", "x0:v1 x1:v1"}, whole_budget,
                           findings_once,
                           Verdict{.findings = {},
                                   .reached = {true},
                                   .used = {true, true},
                                   .unused = {},
                                   .incomplete = false,
                                   .examined = 5,
                                   .all = {}}));
    out.push_back(verified("an exclusion that removes one of two regions of a failure", holes(), {"x0:v0 x1:v0"},
                           whole_budget, findings_once,
                           Verdict{.findings = {{k_is_missing, {1, 1}, {1, 1}, 1}},
                                   .reached = {true},
                                   .used = {true, true},
                                   .unused = {},
                                   .incomplete = false,
                                   .examined = 6,
                                   .all = {}}));
    out.push_back(verified("an unused binding: a default beside bindings for every choice",
                           model("F1", "", {def("A", "F1", ""), def("A2", "F1", "a1:a"), def("A3", "F1", "a1:b")}), {},
                           whole_budget, findings_once,
                           Verdict{.findings = {},
                                   .reached = {true},
                                   .used = {false, true, true},
                                   .unused = {0},
                                   .incomplete = false,
                                   .examined = 3,
                                   .all = {}}));
    out.push_back(verified("a cycle that one choice realises", circle(), {}, whole_budget, findings_once,
                           Verdict{.findings = {{{cycle, 0, {}, none, {0, 1}}, {1}, {1}, 1}},
                                   .reached = {true, true},
                                   .used = {true, true, true},
                                   .unused = {},
                                   .incomplete = false,
                                   .examined = 10,
                                   .all = {}}));
    out.push_back(verified("a cycle whose choice is excluded", circle(), {"repo:prod"}, whole_budget, findings_once,
                           Verdict{.findings = {},
                                   .reached = {true, true},
                                   .used = {false, true, true},
                                   .unused = {},
                                   .incomplete = false,
                                   .examined = 7,
                                   .all = {}}));
    out.push_back(verified("a cycle whose choice two exclusions forbid only together",
                           model("Y", "",
                                 {def("xp", "X", "repo:prod", "Y"), def("xd", "X", "repo:dummy"),
                                  def("y", "Y", "", "X"), def("z0", "Z", "p:v0"), def("z1", "Z", "p:v1")}),
                           {"repo:prod p:v0", "repo:prod p:v1"}, whole_budget, findings_once,
                           Verdict{.findings = {},
                                   .reached = {true, true, false},
                                   .used = {false, true, true, false, false},
                                   .unused = {},
                                   .incomplete = false,
                                   .examined = 10,
                                   .all = {}}));
    out.push_back(verified("a mutator and the elements of a set, under every choice", application(), {}, whole_budget,
                           findings_once,
                           Verdict{.findings = {},
                                   .reached = {true, true, true, true},
                                   .used = {true, true, true, true, true, true, true},
                                   .unused = {},
                                   .incomplete = false,
                                   .examined = 13,
                                   .all = {}}));
    out.push_back(verified("a mutator whose key has no definition under one choice", unmade(), {}, whole_budget,
                           findings_once,
                           Verdict{.findings = {{{mutator_without_definition, 0, {1}, none, {}}, {0}, {0}, 1}},
                                   .reached = {true},
                                   .used = {true, true},
                                   .unused = {},
                                   .incomplete = false,
                                   .examined = 3,
                                   .all = {}}));
    out.push_back(verified("conflicts: one finding for every set of candidates, and bindings that are never selected",
                           model("F1", "",
                                 {def("1", "F1", "a1:a"), def("2", "F1", "a1:b"), def("3", "F1", "a2:c"),
                                  def("4", "F1", "a2:d")}),
                           {}, whole_budget, findings_once,
                           Verdict{.findings = {{{conflict, 0, {0, 2}, none, {}}, {0, 0}, {0, 0}, 1},
                                                {{conflict, 0, {0, 3}, none, {}}, {0, 1}, {0, 1}, 1},
                                                {{conflict, 0, {1, 2}, none, {}}, {1, 0}, {1, 0}, 1},
                                                {{conflict, 0, {1, 3}, none, {}}, {1, 1}, {1, 1}, 1}},
                                   .reached = {true},
                                   .used = {false, false, false, false},
                                   .unused = {0, 1, 2, 3},
                                   .incomplete = false,
                                   .examined = 7,
                                   .all = {}}));
    out.push_back(verified("a budget that does not suffice", holes(), {}, one_pair, findings_once,
                           Verdict{.findings = {},
                                   .reached = {false},
                                   .used = {false, false},
                                   .unused = {},
                                   .incomplete = true,
                                   .examined = 1,
                                   .all = {}}));
    out.push_back(verified("a region that two exclusions forbid only together", region(),
                           {"p:v0 s:v0 q:v0", "p:v1 s:v0 q:v0"}, whole_budget, findings_once,
                           Verdict{.findings = {{{missing, 1, {}, none, {}}, {unset, 0, 1}, {0, 0, 1}, 1}},
                                   .reached = {true, true, false, false},
                                   .used = {true, true, true, false, false, false},
                                   .unused = {},
                                   .incomplete = false,
                                   .examined = 9,
                                   .all = {}}));
    out.push_back(Verification{"a fallback and keys that the outside provides", outside(), plain_options(),
                               Verdict{.findings = {},
                                       .reached = {true, true, true, true},
                                       .used = {true},
                                       .unused = {},
                                       .incomplete = false,
                                       .examined = 4,
                                       .all = {}}});
    return out;
}

// ---- the checks, for the compiler and for the program ----

// failed_plans names the plans for which the solver does not return the expected solution.
constexpr std::string failed_plans() {
    std::string out;
    for (const Plan& p : plans()) {
        if (answer(p.problem, p.activation) != p.expected) {
            out += std::string(p.name) + "; ";
        }
    }
    return out;
}

// failed_verifications names the verifications for which the solver does not return the expected
// verdict.
constexpr std::string failed_verifications() {
    std::string out;
    for (const Verification& v : verifications()) {
        if (answer(v.problem, v.options) != v.expected) {
            out += std::string(v.name) + "; ";
        }
    }
    return out;
}

// failed_injector_expectations names the plans of the upstream injector that the solver does not
// make: the cases of TestUpstreamInjectorExpectations.
constexpr std::string failed_injector_expectations() {
    std::string out;
    std::vector<upstream::InjectorCase> tests = upstream::injector_cases();
    for (upstream::InjectorCase& tt : tests) {
        for (const upstream::Expect& c : tt.cases) {
            const std::expected<notation::Planned, std::string> p = plan(tt.model, act(c.act));
            if (!p || render(tt.model, p->translation, p->solution) != c.want) {
                out += std::string(tt.name) + " under {" + std::string(c.act) + "}; ";
            }
        }
    }
    return out;
}

// failed_verifier_expectations names the modules of the upstream verifier test that the solver
// does not judge as expected: the cases of TestUpstreamVerifierExpectations.
constexpr std::string failed_verifier_expectations() {
    std::string out;
    for (const upstream::VerifierCase& tc : upstream::verifier_cases()) {
        const std::expected<conformance::Translation, std::string> tr = conformance::translate(tc.model);
        if (!tr) {
            out += std::string(tc.name) + ": " + tr.error() + "; ";
            continue;
        }
        const Verdict v = answer(tr->problem(), plain_options());
        if (v.ok() != tc.ok || unused_ids(tc.model, v) != tc.unused) {
            out += std::string(tc.name) + "; ";
        }
    }
    return out;
}

// Each list of failures is computed once and kept: a failed assertion names what failed.
#if DICXX_DEFINE_STATIC
constexpr std::string_view plan_failures = static_text::stored(failed_plans());
constexpr std::string_view verification_failures = static_text::stored(failed_verifications());
constexpr std::string_view injector_failures = static_text::stored(failed_injector_expectations());
constexpr std::string_view verifier_failures = static_text::stored(failed_verifier_expectations());
#else
constexpr std::string_view plan_failures = static_text::kept<&failed_plans>();
constexpr std::string_view verification_failures = static_text::kept<&failed_verifications>();
constexpr std::string_view injector_failures = static_text::kept<&failed_injector_expectations>();
constexpr std::string_view verifier_failures = static_text::kept<&failed_verifier_expectations>();
#endif
static_assert(plan_failures.empty(), plan_failures);
static_assert(verification_failures.empty(), verification_failures);
static_assert(injector_failures.empty(), injector_failures);
static_assert(verifier_failures.empty(), verifier_failures);

// path_follows_parents checks the path to a key of the first plan: Db was reached through Repo,
// and Repo through the root App.
constexpr bool path_follows_parents() {
    Solution s;
    s.parent = {1, none, 1, 2};
    return s.path(3) == std::vector<Index>{1, 2, 3} && s.path(1) == std::vector<Index>{1};
}
static_assert(path_follows_parents());

// ---- answers that leave constant evaluation ----
//
// A solution and a verdict hold vectors, so no constant of these types outlives the evaluation that
// computes it. Their fields are written to one sequence of integers, which std::define_static_array
// turns into static storage; the program reads the sequence back into values that operator==
// compares with what the same functions return at run time.

// Answers are the solutions of the plans and the verdicts of the verifications of this file, in
// the order of the two lists.
struct Answers {
    std::vector<Solution> solutions;
    std::vector<Verdict> verdicts;

    constexpr bool operator==(const Answers&) const = default;
};

constexpr Answers answers() {
    Answers out;
    for (const Plan& p : plans()) {
        out.solutions.push_back(answer(p.problem, p.activation));
    }
    for (const Verification& v : verifications()) {
        out.verdicts.push_back(answer(v.problem, v.options));
    }
    return out;
}

using Numbers = std::vector<Index>;

constexpr void write(Numbers& out, Index value) { out.push_back(value); }
constexpr void write(Numbers& out, bool value) { out.push_back(value ? 1 : 0); }
constexpr void write(Numbers& out, solver::Status value) { out.push_back(static_cast<Index>(value)); }
constexpr void write(Numbers& out, solver::IssueKind value) { out.push_back(static_cast<Index>(value)); }

// The vector is defined before anything writes one, and what it may hold is declared before it:
// Clang instantiates a constexpr function template where it is first used, with what is defined
// by then, and calls a function "undefined" in a constant expression when the definition of its
// template came later (GCC instantiates it when the constant expression needs it).
constexpr void write(Numbers& out, const solver::Issue& issue);
constexpr void write(Numbers& out, const solver::Finding& finding);
constexpr void write(Numbers& out, const Solution& s);
constexpr void write(Numbers& out, const Verdict& v);

// A vector is written as its length and its elements.
template <class T> constexpr void write(Numbers& out, const std::vector<T>& values) {
    write(out, static_cast<Index>(values.size()));
    for (const auto& value : values) {
        write(out, static_cast<const T&>(value));
    }
}

constexpr void write(Numbers& out, const solver::Issue& issue) {
    write(out, issue.kind);
    write(out, issue.key);
    write(out, issue.bindings);
    write(out, issue.axis);
    write(out, issue.cycle);
}

constexpr void write(Numbers& out, const solver::Finding& finding) {
    write(out, finding.issue);
    write(out, finding.cube);
    write(out, finding.example);
    write(out, finding.regions);
}

constexpr void write(Numbers& out, const Solution& s) {
    write(out, s.status);
    write(out, s.def);
    write(out, s.mutators);
    write(out, s.members);
    write(out, s.order);
    write(out, s.parent);
    write(out, s.undetermined);
    write(out, s.issues);
}

constexpr void write(Numbers& out, const Verdict& v) {
    write(out, v.findings);
    write(out, v.reached);
    write(out, v.used);
    write(out, v.unused);
    write(out, v.incomplete);
    write(out, v.examined);
    write(out, v.all);
}

constexpr void write(Numbers& out, const Answers& a) {
    write(out, a.solutions);
    write(out, a.verdicts);
}

// Reader takes the integers of a written value one by one.
struct Reader {
    std::span<const Index> numbers;
    std::size_t at = 0;

    constexpr Index next() {
        if (at >= numbers.size()) {
            throw std::out_of_range("the written answers end before the value does");
        }
        return numbers[at++];
    }
};

constexpr void read(Reader& in, Index& value) { value = in.next(); }
constexpr void read(Reader& in, bool& value) { value = in.next() != 0; }
constexpr void read(Reader& in, solver::Status& value) { value = static_cast<solver::Status>(in.next()); }
constexpr void read(Reader& in, solver::IssueKind& value) { value = static_cast<solver::IssueKind>(in.next()); }

// as for write: the vector before anything reads one, and what it may hold declared before it
constexpr void read(Reader& in, solver::Issue& issue);
constexpr void read(Reader& in, solver::Finding& finding);
constexpr void read(Reader& in, Solution& s);
constexpr void read(Reader& in, Verdict& v);

template <class T> constexpr void read(Reader& in, std::vector<T>& values) {
    const Index length = in.next();
    values.clear();
    for (Index i = 0; i < length; ++i) {
        T value{};
        read(in, value);
        values.push_back(std::move(value));
    }
}

constexpr void read(Reader& in, solver::Issue& issue) {
    read(in, issue.kind);
    read(in, issue.key);
    read(in, issue.bindings);
    read(in, issue.axis);
    read(in, issue.cycle);
}

constexpr void read(Reader& in, solver::Finding& finding) {
    read(in, finding.issue);
    read(in, finding.cube);
    read(in, finding.example);
    read(in, finding.regions);
}

constexpr void read(Reader& in, Solution& s) {
    read(in, s.status);
    read(in, s.def);
    read(in, s.mutators);
    read(in, s.members);
    read(in, s.order);
    read(in, s.parent);
    read(in, s.undetermined);
    read(in, s.issues);
}

constexpr void read(Reader& in, Verdict& v) {
    read(in, v.findings);
    read(in, v.reached);
    read(in, v.used);
    read(in, v.unused);
    read(in, v.incomplete);
    read(in, v.examined);
    read(in, v.all);
}

constexpr void read(Reader& in, Answers& a) {
    read(in, a.solutions);
    read(in, a.verdicts);
}

constexpr Numbers written(const Answers& a) {
    Numbers out;
    write(out, a);
    return out;
}

// read_back reads answers and requires that nothing is left over.
constexpr Answers read_back(std::span<const Index> numbers) {
    Reader in{numbers};
    Answers a;
    read(in, a);
    if (in.at != numbers.size()) {
        throw std::logic_error("the written answers go on after the value ends");
    }
    return a;
}

// Writing and reading lose nothing: otherwise the comparison at run time could not see a difference
// in what was lost.
constexpr bool answers_survive_writing() {
    const Answers a = answers();
    return read_back(written(a)) == a;
}
static_assert(answers_survive_writing());

// The answers of constant evaluation, in static storage.
#if DICXX_DEFINE_STATIC
constexpr std::span<const Index> answers_of_the_compiler = std::define_static_array(written(answers()));
#else
constexpr std::span<const Index> answers_of_the_compiler = static_text::kept_values<[] { return written(answers()); }>();
#endif

// ---- the same at run time ----

using reporting::error;
using reporting::source;

TEST(plans_at_run_time) {
    for (const Plan& p : plans()) {
        const Solution got = answer(p.problem, p.activation);
        if (got != p.expected) {
            error(std::format("{}\n  got  {}\n  want {}", p.name, source(got), source(p.expected)));
        }
    }
    CHECK(failed_plans().empty());
}

TEST(verifications_at_run_time) {
    for (const Verification& v : verifications()) {
        const Verdict got = answer(v.problem, v.options);
        if (got != v.expected) {
            error(std::format("{}\n  got  {}\n  want {}", v.name, source(got), source(v.expected)));
        }
    }
    CHECK(failed_verifications().empty());
}

TEST(upstream_expectations_at_run_time) {
    CHECK_EQ(failed_injector_expectations(), "");
    CHECK_EQ(failed_verifier_expectations(), "");
}

TEST(answers_of_the_compiler_equal_the_answers_at_run_time) {
    const Answers compiled = read_back(answers_of_the_compiler);
    const Answers running = answers();
    REQUIRE_EQ(compiled.solutions.size(), running.solutions.size());
    REQUIRE_EQ(compiled.verdicts.size(), running.verdicts.size());
    for (std::size_t i = 0; i < running.solutions.size(); ++i) {
        if (compiled.solutions[i] != running.solutions[i]) {
            error(std::format("solution {}\n  the compiler: {}\n  the program:  {}", i, source(compiled.solutions[i]),
                              source(running.solutions[i])));
        }
    }
    for (std::size_t i = 0; i < running.verdicts.size(); ++i) {
        if (compiled.verdicts[i] != running.verdicts[i]) {
            error(std::format("verdict {}\n  the compiler: {}\n  the program:  {}", i, source(compiled.verdicts[i]),
                              source(running.verdicts[i])));
        }
    }
    CHECK(compiled == running);
    // every plan and every verification of this file was answered
    CHECK_EQ(running.solutions.size(), plans().size());
    CHECK_EQ(running.verdicts.size(), verifications().size());
}

}  // namespace
