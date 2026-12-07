// The tests of verification: does planning the roots succeed under every permitted complete
// activation?
//
// A port of internal/solver/verify_test.go of Gore (github.com/7mind/gore, MIT licence) at revision
// 742f5dd: every test except FuzzVerify; each case names the Go test it comes from. The random
// problems are drawn from another generator than Go's, so they are not Gore's problems; the guards
// that a random test has not lost its subject are kept. The numbers of pairs that Gore's scale test
// expects belong to Go's generator: the scale test here checks the verdict, that two runs agree,
// and the time.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <algorithm>
#include <chrono>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <initializer_list>
#include <map>
#include <set>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/solver/problem.hpp"
#include "dicxx/solver/solve.hpp"
#include "dicxx/solver/verify.hpp"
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
using reporting::source;
using solver::Index;
using solver::IssueKind;
using solver::Status;

using Indices = std::vector<Index>;
using Excluded = std::vector<std::vector<solver::Point>>;

// ---- the oracle: plan under every complete permitted activation ----

// IssueKey identifies an issue that is not a cycle: its kind, its key and its bindings.
struct IssueKey {
    IssueKind kind = IssueKind::missing;
    Index key = solver::none;
    Indices bindings;

    auto operator<=>(const IssueKey&) const = default;
};

IssueKey issue_key(const solver::Issue& is) { return IssueKey{is.kind, is.key, is.bindings}; }

std::string show(const IssueKey& key) { return std::format("{}/{}/{}", key.kind, key.key, key.bindings); }

std::string show(const std::set<IssueKey>& keys) {
    std::string out = "[";
    for (const IssueKey& key : keys) {
        out += (out.size() > 1 ? ", " : "") + show(key);
    }
    return out + "]";
}

struct Oracle {
    // failing holds the complete permitted activations under which planning fails.
    std::set<solver::Activation> failing;
    // issues holds the issues that are not cycles.
    std::set<IssueKey> issues;
    bool cycles = false;
    std::vector<bool> used;
    std::vector<bool> reached;
    Indices unused;
    // space counts the complete permitted activations.
    int space = 0;
};

bool excluded(const Excluded& ex, const solver::Activation& a) {
    for (const std::vector<solver::Point>& conjunction : ex) {
        if (solver::eval(conjunction, a).state == solver::State::satisfied) {
            return true;
        }
    }
    return false;
}

// complete_activations enumerates the complete activations of a problem.
std::vector<solver::Activation> complete_activations(const solver::Problem& p) {
    std::vector<solver::Activation> acts{solver::Activation(p.axes.size(), 0)};
    for (std::size_t axis = 0; axis < p.axes.size(); ++axis) {
        std::vector<solver::Activation> next;
        for (const solver::Activation& a : acts) {
            for (Index choice = 0; choice < p.axes[axis]; ++choice) {
                solver::Activation b = a;
                b[axis] = choice;
                next.push_back(std::move(b));
            }
        }
        acts = std::move(next);
    }
    return acts;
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

Oracle exhaustive(const solver::Compiled& c, const Excluded& ex, std::source_location where) {
    const solver::Problem& p = c.problem();
    Oracle o;
    o.used.assign(p.bindings.size(), false);
    o.reached.assign(position(p.keys), false);
    const std::vector<solver::Activation> space = complete_activations(p);
    for (const solver::Activation& a : space) {
        if (excluded(ex, a)) {
            continue;
        }
        ++o.space;
        const solver::Solution sol = solved(c, a, where);
        if (!sol.ok()) {
            o.failing.insert(a);
        }
        for (const solver::Issue& is : sol.issues) {
            if (is.kind == IssueKind::cycle) {
                o.cycles = true;
            } else {
                o.issues.insert(issue_key(is));
            }
        }
        for (std::size_t k = 0; k < o.reached.size(); ++k) {
            if (sol.status.at(k) != Status::unreached) {
                o.reached[k] = true;
            }
            if (sol.status.at(k) != Status::bound) {
                continue;
            }
            if (const Index d = sol.def.at(k); d != solver::none) {
                o.used.at(position(d)) = true;
            }
            for (Index b : sol.mutators.at(k)) {
                o.used.at(position(b)) = true;
            }
            for (Index b : sol.members.at(k)) {
                o.used.at(position(b)) = true;
            }
        }
    }
    // never selected, although the key is reached and the tags hold somewhere that is permitted
    for (std::size_t i = 0; i < p.bindings.size(); ++i) {
        const solver::Binding& b = p.bindings[i];
        if (!o.reached[position(b.key)] || o.used[i]) {
            continue;
        }
        for (const solver::Activation& a : space) {
            if (solver::eval(b.tags, a).state == solver::State::satisfied && !excluded(ex, a)) {
                o.unused.push_back(static_cast<Index>(i));
                break;
            }
        }
    }
    return o;
}

bool covers(const solver::Activation& general, const solver::Activation& specific) {
    for (std::size_t axis = 0; axis < general.size(); ++axis) {
        if (general[axis] != solver::unset && general[axis] != specific.at(axis)) {
            return false;
        }
    }
    return true;
}

// real_cycle checks that the keys depend on each other in a circle under a solution.
bool real_cycle(const solver::Compiled& c, const solver::Solution& sol, const Indices& keys) {
    const solver::Problem& p = c.problem();
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const std::size_t k = position(keys[i]);
        const Index next = keys[(i + 1) % keys.size()];
        if (sol.status.at(k) != Status::bound && sol.status.at(k) != Status::delegated) {
            return false;
        }
        bool found = sol.status.at(k) == Status::delegated && p.fallback.at(k) == next;
        Indices selected = sol.mutators.at(k);
        selected.insert(selected.end(), sol.members.at(k).begin(), sol.members.at(k).end());
        if (const Index d = sol.def.at(k); d != solver::none) {
            selected.push_back(d);
        }
        for (Index b : selected) {
            for (Index d : p.bindings.at(position(b)).deps) {
                found = found || d == next;
            }
        }
        if (!found) {
            return false;
        }
    }
    return true;
}

// compare verifies a problem and checks the verdict against the oracle. It returns the verdict.
solver::Verdict compare(std::string_view what, const solver::Compiled& c, const Excluded& ex,
                        std::source_location where = std::source_location::current()) {
    const solver::Problem& p = c.problem();
    const solver::VerifyOptions options{.excluded = ex, .budget = solver::default_budget, .keep_all_findings = true};
    std::expected<solver::Verdict, std::string> verified = solver::verify(c, options);
    if (!verified) {
        fatal(std::format("{}: {}", what, verified.error()), where);
    }
    const solver::Verdict& v = *verified;
    // every finding in the order it was made: what the callback of the original collects
    const std::vector<solver::Finding>& all = v.all;
    const Oracle o = exhaustive(c, ex, where);
    auto fail = [&](const std::string& message) {
        fatal(std::format("{}: {}\nproblem: {}\nexcluded: {}", what, message, source(p), source(ex)), where);
    };
    if (v.incomplete) {
        fail(std::format("incomplete after {} pairs", v.examined));
    }
    // Not as in Gore: when the exclusions permit no activation the verdict is vacuous and not ok.
    if (v.vacuous != (o.space == 0)) {
        fail(std::format("verdict vacuous={}, but {} activations are permitted", v.vacuous, o.space));
    }
    if (v.ok() != (o.failing.empty() && o.space > 0)) {
        fail(std::format("verdict ok={}, but {} of {} permitted activations fail", v.ok(), o.failing.size(), o.space));
    }

    // every finding is true: wherever its cube is permitted, planning fails with that issue
    const std::vector<solver::Activation> space = complete_activations(p);
    std::map<solver::Activation, solver::Solution> solutions;
    std::set<solver::Activation> covered;
    for (const solver::Finding& f : all) {
        if (f.cube.size() != p.axes.size() || f.example.size() != p.axes.size() || !solver::complete(f.example) ||
            excluded(ex, f.example) || !covers(f.cube, f.example)) {
            fail(std::format("finding {}: the example is not a complete permitted activation inside the cube", f));
        }
        for (const solver::Activation& a : space) {
            if (excluded(ex, a) || !covers(f.cube, a)) {
                continue;
            }
            covered.insert(a);
            auto known = solutions.find(a);
            if (known == solutions.end()) {
                known = solutions.emplace(a, solved(c, a, where)).first;
            }
            const solver::Solution& sol = known->second;
            bool found = false;
            for (const solver::Issue& is : sol.issues) {
                if (f.issue.kind == IssueKind::cycle) {
                    found = found || (is.kind == IssueKind::cycle && real_cycle(c, sol, f.issue.cycle));
                } else {
                    found = found || issue_key(is) == issue_key(f.issue);
                }
            }
            if (!found) {
                fail(std::format("finding {} does not hold under {}: planning reports {}", f, a, sol.issues));
            }
        }
    }
    // and nothing is missed: every failing activation is inside the cube of a finding
    for (const solver::Activation& a : o.failing) {
        if (!covered.contains(a)) {
            fail(std::format("planning fails under {}, no finding covers it (findings: {})", a, all));
        }
    }
    // the reported findings are the distinct issues
    std::set<IssueKey> reported;
    bool cycles = false;
    for (const solver::Finding& f : v.findings) {
        if (f.issue.kind == IssueKind::cycle) {
            cycles = true;
            continue;
        }
        if (!reported.insert(issue_key(f.issue)).second) {
            fail(std::format("the issue {} is reported twice", show(issue_key(f.issue))));
        }
    }
    if (reported.size() != o.issues.size() || cycles != o.cycles) {
        fail(std::format("reported issues {} (cycles: {}), planning shows {} (cycles: {})", show(reported), cycles,
                         show(o.issues), o.cycles));
    }
    for (const IssueKey& is : o.issues) {
        if (!reported.contains(is)) {
            fail(std::format("the issue {} is not reported", show(is)));
        }
    }
    // which bindings are ever selected, which keys are ever reached
    if (v.used.size() != o.used.size() || v.reached.size() != o.reached.size()) {
        fail(std::format("the verdict has {} bindings and {} keys, the problem {} and {}", v.used.size(),
                         v.reached.size(), o.used.size(), o.reached.size()));
    }
    for (std::size_t b = 0; b < o.used.size(); ++b) {
        if (v.used[b] != o.used[b]) {
            fail(std::format("binding {}: used={}, planning says {}", b, static_cast<bool>(v.used[b]),
                             static_cast<bool>(o.used[b])));
        }
    }
    for (std::size_t k = 0; k < o.reached.size(); ++k) {
        if (v.reached[k] != o.reached[k]) {
            fail(std::format("key {}: reached={}, planning says {}", k, static_cast<bool>(v.reached[k]),
                             static_cast<bool>(o.reached[k])));
        }
    }
    if (v.unused != o.unused) {
        fail(std::format("unused bindings {}, planning says {}", v.unused, o.unused));
    }
    // a finding counts the partial activations under which it was made
    std::size_t regions = 0;
    for (const solver::Finding& f : v.findings) {
        regions += static_cast<std::size_t>(f.regions);
    }
    if (regions != all.size()) {
        fail(std::format("{} findings were made, the reported ones count {}", all.size(), regions));
    }
    // Not in Gore, where the callback that collects the findings is apart from the verdict: the
    // record of every finding is all that the option adds.
    solver::VerifyOptions without_record = options;
    without_record.keep_all_findings = false;
    const std::expected<solver::Verdict, std::string> plain = solver::verify(c, without_record);
    solver::Verdict expected = v;
    expected.all.clear();
    if (!plain || *plain != expected) {
        fail("the verdict without the record of every finding differs in more than the record");
    }
    return std::move(*verified);
}

// ---- random problems ----

// Exclusion is the kind of exclusions that a random problem is verified with.
enum class Exclusion : std::uint8_t {
    none,
    // independent: conjunctions drawn one by one.
    independent,
    // joint: conjunctions that forbid a region only together.
    joint,
};

struct Shape {
    // cycles: dependencies in any direction, also on the key itself.
    bool cycles;
    bool sets;
    bool mutators;
    // outside: provided keys and fallbacks.
    bool outside;
    int max_keys;
    int max_axes;
    Exclusion exclusion;
};

// The numbers that shape a random problem and its exclusions.
namespace drawn {

// An axis has two or three choices.
constexpr int least_choices = 2;
constexpr int choice_spread = 2;
constexpr int least_keys = 2;
constexpr double set_probability = 0.25;
// A set has up to three elements, a key up to three definitions.
constexpr int element_bound = 4;
constexpr int definition_bound = 4;
// The probability of a tag per axis, by the kind of the binding.
constexpr double element_tag_probability = 0.35;
constexpr double definition_tag_probability = 0.45;
constexpr double mutator_tag_probability = 0.3;
// A mutated key has one or two mutators.
constexpr double mutated_probability = 0.3;
constexpr int mutator_spread = 2;
// The probability of a dependency on a later key, on an earlier key and on the key itself.
constexpr double forward_probability = 0.35;
constexpr double backward_probability = 0.12;
constexpr double self_probability = 0.03;
// A draw below the first bound makes a key provided, one below the second gives it a fallback.
constexpr double provided_bound = 0.15;
constexpr double fallback_bound = 0.3;
constexpr double second_root_probability = 0.3;
// Up to two independent conjunctions, with a point on every axis in half of the cases.
constexpr int conjunction_bound = 3;
constexpr double conjunction_point_probability = 0.5;
// The probability that a choice of the pivot axis is left out of a joint exclusion.
constexpr double hole_probability = 0.15;

}  // namespace drawn

solver::Problem random_problem(sampling::Source& r, const Shape& s) {
    solver::Problem p;
    // the bound is drawn anew before every round, as in the original: the number of axes is not uniform
    for (int i = 0; i < 1 + r.intn(s.max_axes); ++i) {
        p.axes.push_back(static_cast<Index>(drawn::least_choices + r.intn(drawn::choice_spread)));
    }
    const int keys = drawn::least_keys + r.intn(s.max_keys - 1);
    p.keys = static_cast<Index>(keys);
    p.is_set.assign(static_cast<std::size_t>(keys), false);
    p.provided.assign(static_cast<std::size_t>(keys), false);
    p.fallback.assign(static_cast<std::size_t>(keys), solver::none);
    auto tags = [&](double probability) {
        std::vector<solver::Point> ts;
        for (std::size_t axis = 0; axis < p.axes.size(); ++axis) {
            if (r.float64() < probability) {
                ts.push_back(solver::Point{static_cast<Index>(axis), static_cast<Index>(r.intn(p.axes[axis]))});
            }
        }
        return ts;
    };
    auto deps = [&](int k) {
        Indices ds;
        for (int d = 0; d < keys; ++d) {
            if (d > k && r.float64() < drawn::forward_probability) {
                ds.push_back(static_cast<Index>(d));
            } else if (s.cycles && d < k && r.float64() < drawn::backward_probability) {
                ds.push_back(static_cast<Index>(d));
            } else if (s.cycles && d == k && r.float64() < drawn::self_probability) {
                ds.push_back(static_cast<Index>(d));
            }
        }
        return ds;
    };
    for (int k = 0; k < keys; ++k) {
        const Index key = static_cast<Index>(k);
        if (s.sets && r.float64() < drawn::set_probability) {
            p.is_set[static_cast<std::size_t>(k)] = true;
            for (int e = r.intn(drawn::element_bound); e > 0; --e) {
                std::vector<solver::Point> ts = tags(drawn::element_tag_probability);
                p.bindings.push_back(solver::Binding{key, solver::Kind::element, std::move(ts), deps(k)});
            }
            continue;
        }
        for (int d = r.intn(drawn::definition_bound); d > 0; --d) {
            std::vector<solver::Point> ts = tags(drawn::definition_tag_probability);
            p.bindings.push_back(solver::Binding{key, solver::Kind::define, std::move(ts), deps(k)});
        }
        if (s.mutators && r.float64() < drawn::mutated_probability) {
            for (int m = 1 + r.intn(drawn::mutator_spread); m > 0; --m) {
                // a mutator does not list the key it mutates
                Indices ds;
                for (Index d : deps(k)) {
                    if (d != key) {
                        ds.push_back(d);
                    }
                }
                std::vector<solver::Point> ts = tags(drawn::mutator_tag_probability);
                p.bindings.push_back(solver::Binding{key, solver::Kind::mutate, std::move(ts), std::move(ds)});
            }
        }
        if (s.outside) {
            const double x = r.float64();
            if (x < drawn::provided_bound) {
                p.provided[static_cast<std::size_t>(k)] = true;
            } else if (x < drawn::fallback_bound && keys > 1) {
                int f = r.intn(keys - 1);
                if (f >= k) {
                    ++f;
                }
                if (s.cycles || f > k) {
                    p.fallback[static_cast<std::size_t>(k)] = static_cast<Index>(f);
                }
            }
        }
    }
    p.roots = {0};
    if (r.float64() < drawn::second_root_probability) {
        p.roots.push_back(1);
    }
    return p;
}

Excluded random_exclusions(sampling::Source& r, const solver::Problem& p, Exclusion mode) {
    auto point = [&](std::size_t axis) {
        return solver::Point{static_cast<Index>(axis), static_cast<Index>(r.intn(p.axes[axis]))};
    };
    Excluded ex;
    auto independent = [&] {
        for (int n = r.intn(drawn::conjunction_bound); n > 0; --n) {
            std::vector<solver::Point> conjunction;
            for (std::size_t axis = 0; axis < p.axes.size(); ++axis) {
                if (r.float64() < drawn::conjunction_point_probability) {
                    conjunction.push_back(point(axis));
                }
            }
            if (!conjunction.empty()) {
                ex.push_back(std::move(conjunction));
            }
        }
    };
    switch (mode) {
    case Exclusion::none:
        break;
    case Exclusion::independent:
        independent();
        break;
    case Exclusion::joint: {
        // one conjunction per choice of a pivot axis, all with the same other points: together
        // they forbid a region that none of them forbids alone
        if (p.axes.size() < 2) {
            independent();
            break;
        }
        const std::size_t pivot = static_cast<std::size_t>(r.intn(static_cast<int>(p.axes.size())));
        std::vector<solver::Point> shared;
        for (std::size_t axis = 0; axis < p.axes.size(); ++axis) {
            if (axis != pivot && r.float64() < drawn::conjunction_point_probability) {
                shared.push_back(point(axis));
            }
        }
        for (Index choice = 0; choice < p.axes[pivot]; ++choice) {
            if (r.float64() < drawn::hole_probability) {
                continue;  // a hole now and then
            }
            std::vector<solver::Point> conjunction{solver::Point{static_cast<Index>(pivot), choice}};
            conjunction.insert(conjunction.end(), shared.begin(), shared.end());
            ex.push_back(std::move(conjunction));
        }
        independent();
        break;
    }
    }
    return ex;
}

// The random problems of TestVerifyAgreesWithExhaustivePlanning.
constexpr std::uint64_t agreement_seed = 20261206;
constexpr int agreement_problems = 40000;
// The guards of the random test, as fractions of the number of problems: between a quarter and nine
// tenths of the problems fail verification, a hundredth has a cycle that an activation realises, a
// twentieth has a binding that is never selected.
constexpr int least_failing_divisor = 4;
constexpr int most_failing_numerator = 9;
constexpr int most_failing_divisor = 10;
constexpr int least_cycles_divisor = 100;
constexpr int least_unused_divisor = 20;

// Gore: TestVerifyAgreesWithExhaustivePlanning. It is the gate of the verifier: on random problems
// its verdict is compared with planning under every complete permitted activation. Every finding
// must hold wherever its cube is permitted, every failing activation must be inside the cube of a
// finding, and the bindings ever selected and the keys ever reached must be the same.
TEST(verify_agrees_with_exhaustive_planning) {
    constexpr bool no = false;
    constexpr bool yes = true;
    // cycles, sets, mutators, outside, the most keys, the most axes, the exclusions
    const std::vector<Shape> shapes{
        {no, no, no, no, 6, 3, Exclusion::none},
        {no, yes, yes, no, 6, 3, Exclusion::none},
        {no, yes, yes, no, 6, 3, Exclusion::independent},
        {no, yes, yes, no, 6, 3, Exclusion::joint},
        {yes, no, no, no, 5, 3, Exclusion::none},
        {yes, yes, yes, no, 6, 3, Exclusion::independent},
        {yes, yes, yes, yes, 7, 4, Exclusion::joint},
        {no, yes, yes, yes, 8, 4, Exclusion::independent},
    };
    constexpr int n = agreement_problems;
    sampling::Source r(agreement_seed);
    int failing = 0;
    int with_cycles = 0;
    int with_exclusions = 0;
    int unused = 0;
    for (int i = 0; i < n; ++i) {
        const Shape& s = shapes[static_cast<std::size_t>(i) % shapes.size()];
        const solver::Problem p = random_problem(r, s);
        const std::expected<solver::Compiled, std::string> c = solver::compile(p);
        if (!c) {
            fatal(std::format("problem {}: {}", i, c.error()));
        }
        const Excluded ex = random_exclusions(r, p, s.exclusion);
        const solver::Verdict v = compare(std::format("problem {}", i), *c, ex);
        if (!v.ok()) {
            ++failing;
        }
        for (const solver::Finding& f : v.findings) {
            if (f.issue.kind == IssueKind::cycle) {
                ++with_cycles;
                break;
            }
        }
        if (!ex.empty()) {
            ++with_exclusions;
        }
        if (!v.unused.empty()) {
            ++unused;
        }
    }
    note(std::format("{} problems: {} fail verification, {} with a realisable cycle, {} with exclusions, {} with a "
                     "binding that is never selected",
                     n, failing, with_cycles, with_exclusions, unused));
    if (failing < n / least_failing_divisor || failing > n * most_failing_numerator / most_failing_divisor ||
        with_cycles < n / least_cycles_divisor || unused < n / least_unused_divisor) {
        fatal("the test lost its subject");
    }
}

// ---- hand-written cases ----

// Verified is a model as the solver sees it, and its verdict.
struct Verified {
    conformance::Translation translation;
    solver::Verdict verdict;
};

// verify_model verifies a model with exclusions written in the notation, and checks the verdict
// against the oracle.
Verified verify_model(const conformance::Model& m, std::initializer_list<std::string_view> exclusions,
                      std::source_location where = std::source_location::current()) {
    std::expected<conformance::Translation, std::string> tr = conformance::translate(m);
    if (!tr) {
        fatal(tr.error(), where);
    }
    Excluded ex;
    for (std::string_view exclusion : exclusions) {
        ex.push_back(conjunction(*tr, exclusion));
    }
    solver::Verdict v = compare(m.id, tr->compiled, ex, where);
    return Verified{std::move(*tr), std::move(v)};
}

// Gore: TestUpstreamVerifierExpectations. The expectations are transcribed from upstream
// PlanVerifierTest at izumi 27fc6cf7; the table is in upstream_expectations.hpp, with what the
// upstream verifier answers beside each case.
TEST(upstream_verifier_expectations) {
    for (const upstream::VerifierCase& tc : upstream::verifier_cases()) {
        const Verified got = verify_model(tc.model, {});
        if (got.verdict.ok() != tc.ok) {
            error(std::format("{}: ok={}, want {} (upstream: {}); findings {}", tc.name, got.verdict.ok(), tc.ok,
                              tc.upstream, got.verdict.findings));
        }
        if (const std::string unused = unused_ids(tc.model, got.verdict); unused != tc.unused) {
            error(std::format("{}: unused \"{}\", want \"{}\" (upstream: {})", tc.name, unused, tc.unused,
                              tc.upstream));
        }
    }
}

// Gore: TestDeclaredChoicesKeepADefaultAlive. The choices of an axis are declared, not inferred
// from the tags. An untagged default beside a binding for repo:prod is selected under every other
// choice of repo, if there is one.
TEST(declared_choices_keep_a_default_alive) {
    conformance::Model m = model("T", "", {def("I0", "T", ""), def("I1", "T", "repo:prod")});
    if (const Verified got = verify_model(m, {}); !got.verdict.ok() || unused_ids(m, got.verdict) != "I0") {
        fatal(std::format("with prod as the only choice the default is never selected: unused \"{}\", findings {}",
                          unused_ids(m, got.verdict), got.verdict.findings));
    }
    declare(m, "repo", "dummy");
    if (const Verified got = verify_model(m, {}); !got.verdict.ok() || unused_ids(m, got.verdict) != "") {
        fatal(std::format("with a second choice the default is selected: unused \"{}\", findings {}",
                          unused_ids(m, got.verdict), got.verdict.findings));
    }
    // with dummy excluded the default is unused again; with prod excluded the binding for prod
    // could not apply anyway, which is not worth a report
    if (const Verified got = verify_model(m, {"repo:dummy"}); unused_ids(m, got.verdict) != "I0") {
        fatal(std::format("dummy excluded: unused \"{}\"", unused_ids(m, got.verdict)));
    }
    if (const Verified got = verify_model(m, {"repo:prod"}); !got.verdict.ok() || unused_ids(m, got.verdict) != "") {
        fatal(std::format("prod excluded: unused \"{}\"", unused_ids(m, got.verdict)));
    }
    // a binding of a key that the roots never reach is not unused: it is not looked at
    const conformance::Model far =
        model("T", "", {def("t", "T", ""), def("u", "U", ""), def("w", "W", "repo:prod", "U")});
    if (const Verified got = verify_model(far, {}); !got.verdict.ok() || unused_ids(far, got.verdict) != "") {
        fatal(std::format("bindings out of reach were reported: {}", unused_ids(far, got.verdict)));
    }
}

// Gore: TestHolesAcrossTwoAxesAreFound. The two holes of the upstream verifier that Gore's
// docs/activation-semantics.md describes: a product of two axes that is not covered, although each
// axis taken alone is.
TEST(holes_across_two_axes_are_found) {
    const conformance::Model m = model("K", "", {def("b10", "K", "x0:v1 x1:v0"), def("b11", "K", "x0:v0 x1:v1")});
    const Verified got = verify_model(m, {});
    const solver::Verdict& v = got.verdict;
    // one issue, found in both uncovered corners
    if (v.ok() || v.findings.size() != 1 || v.findings[0].issue.kind != IssueKind::missing ||
        v.findings[0].regions != 2) {
        fatal(std::format("findings = {}", v.findings));
    }
    // the counterexample is one of the two uncovered corners
    const solver::Activation& example = v.findings[0].example;
    if (example.at(0) != example.at(1)) {
        fatal(std::format("counterexample {} on axes {}", example, got.translation.axes));
    }
}

// Gore: TestJointlyExcludedRegion. A region that only several exclusions forbid together must not
// count as examined: the same part of the graph is reached again where it is permitted, and fails
// there. Random problems rarely have this shape.
TEST(jointly_excluded_region) {
    const conformance::Model m = model("R", "",
                                       {def("r0", "R", "s:v0", "K"), def("r1", "R", "s:v1", "K"),
                                        // nothing for q:v0
                                        def("k1", "K", "q:v1"), def("y", "Y", "q:v0"), def("z0", "Z", "p:v0"),
                                        def("z1", "Z", "p:v1")});
    if (const Verified got = verify_model(m, {"p:v0 s:v0 q:v0", "p:v1 s:v0 q:v0"});
        got.verdict.ok() || got.verdict.findings.size() != 1 ||
        got.verdict.findings[0].issue.kind != IssueKind::missing) {
        fatal(std::format("the failure under s:v1 q:v0 was missed: findings {}", got.verdict.findings));
    }
    // with the other half forbidden as well, nothing fails
    if (const Verified got = verify_model(m, {"p:v0 s:v0 q:v0", "p:v1 s:v0 q:v0", "s:v1 q:v0"}); !got.verdict.ok()) {
        fatal(std::format("findings = {}", got.verdict.findings));
    }
}

// Gore: TestCyclesMustBeRealisable. A cycle among the possible dependencies is a failure only if
// some activation selects all its edges at once.
TEST(cycles_must_be_realisable) {
    // x depends on y under prod only, y depends on x always: a cycle under prod
    const conformance::Model real =
        model("Y", "", {def("xp", "X", "repo:prod", "Y"), def("xd", "X", "repo:dummy"), def("y", "Y", "", "X")});
    Verified got = verify_model(real, {});
    if (got.verdict.findings.size() != 1 || got.verdict.findings[0].issue.kind != IssueKind::cycle ||
        got.verdict.findings[0].issue.cycle.size() != 2) {
        fatal(std::format("findings = {}", got.verdict.findings));
    }
    const Index repo = got.translation.find_axis("repo");
    const Index prod = got.translation.find_choice(repo, "prod");
    if (const solver::Finding& f = got.verdict.findings[0];
        f.cube.at(position(repo)) != prod || f.example.at(position(repo)) != prod) {
        fatal(std::format("the cycle is under repo:prod, found under {} (axes {})", f.cube, got.translation.axes));
    }
    if (got = verify_model(real, {"repo:prod"}); !got.verdict.ok()) {
        fatal(std::format("with prod excluded nothing fails: {}", got.verdict.findings));
    }
    // x depends on y under prod, y on x under dummy: no activation has both edges
    const conformance::Model never = model("X", "",
                                           {def("xp", "X", "repo:prod", "Y"), def("xd", "X", "repo:dummy"),
                                            def("yd", "Y", "repo:dummy", "X"), def("yp", "Y", "repo:prod")});
    if (got = verify_model(never, {}); !got.verdict.ok()) {
        fatal(std::format("a cycle that no activation selects was reported: {}", got.verdict.findings));
    }
    // a key that depends on itself
    const conformance::Model self = model("S", "", {def("s", "S", "", "S")});
    if (got = verify_model(self, {});
        got.verdict.findings.size() != 1 || got.verdict.findings[0].issue.cycle.size() != 1) {
        fatal(std::format("findings = {}", got.verdict.findings));
    }
    // One cycle met from different sides is one finding. Under r:a the walk goes K, Y, X and closes
    // the cycle of X and Y at Y; under r:b it goes K, X, Y and closes it at X.
    const conformance::Model sides = model("K", "",
                                           {def("ka", "K", "r:a", "Y"), def("kb", "K", "r:b", "X"),
                                            def("x", "X", "", "Y"), def("y", "Y", "", "X", "K")});
    got = verify_model(sides, {});
    std::vector<Indices> cycles;
    for (const solver::Finding& f : got.verdict.findings) {
        cycles.push_back(f.issue.cycle);
    }
    std::ranges::sort(cycles);
    // keys by first mention: K=0, Y=1, X=2; the cycles are {K,Y}, {K,X,Y} and {Y,X}
    if (cycles != std::vector<Indices>{{0, 1}, {0, 2, 1}, {1, 2}}) {
        fatal(std::format("cycles = {}", cycles));
    }
}

// outcome renders what a verification returned, for a message.
std::string outcome(const std::expected<solver::Verdict, std::string>& v) {
    if (!v) {
        return "error: " + v.error();
    }
    return std::format("incomplete={} examined={} findings={}", v->incomplete, v->examined, v->findings);
}

// Gore: TestVerifyOptions.
TEST(verify_options) {
    const conformance::Model m = model("K", "", {def("a", "K", "x:v0"), def("b", "K", "x:v1")});
    const std::expected<conformance::Translation, std::string> tr = conformance::translate(m);
    if (!tr) {
        fatal(tr.error());
    }
    const solver::Compiled& c = tr->compiled;
    // the options that a case leaves alone: the budget that the verifier takes by default, and no
    // record of every finding
    constexpr int usual_budget = 0;
    constexpr bool no_record = false;
    // The model needs three pairs: K without a choice, and under each of the two choices of x.
    constexpr int one_pair = 1;
    constexpr int three_pairs = 3;
    using Conjunction = std::vector<solver::Point>;
    struct Invalid {
        // name is a part of the error that the options must be refused with.
        std::string_view name;
        solver::VerifyOptions options;
    };
    const std::vector<Invalid> invalid{
        {"is empty", {.excluded = {Conjunction{}}, .budget = usual_budget, .keep_all_findings = no_record}},
        {"invalid point",
         {.excluded = {Conjunction{solver::Point{0, 7}}}, .budget = usual_budget, .keep_all_findings = no_record}},
        {"two points on axis",
         {.excluded = {Conjunction{solver::Point{0, 0}, solver::Point{0, 1}}},
          .budget = usual_budget,
          .keep_all_findings = no_record}},
        {"the budget is negative", {.excluded = {}, .budget = -1, .keep_all_findings = no_record}},
    };
    for (const Invalid& i : invalid) {
        const std::expected<solver::Verdict, std::string> v = solver::verify(c, i.options);
        if (v || !v.error().contains(i.name)) {
            error(std::format("{}: {}", i.name, outcome(v)));
        }
    }
    // a budget that does not suffice: the verdict says so and is not a success
    std::expected<solver::Verdict, std::string> v =
        solver::verify(c, solver::VerifyOptions{.excluded = {}, .budget = one_pair, .keep_all_findings = no_record});
    if (!v || !v->incomplete || v->ok() || v->examined != one_pair) {
        fatal(std::format("a budget of one pair: {}", outcome(v)));
    }
    v = solver::verify(c, solver::VerifyOptions{.excluded = {}, .budget = three_pairs, .keep_all_findings = no_record});
    if (!v || v->incomplete || !v->ok() || v->examined != three_pairs) {
        fatal(std::format("three pairs suffice: {}", outcome(v)));
    }
    // the same problem gives the same verdict
    const std::expected<solver::Verdict, std::string> first = solver::verify(c, solver::VerifyOptions{});
    const std::expected<solver::Verdict, std::string> second = solver::verify(c, solver::VerifyOptions{});
    if (!first || !second || *first != *second) {
        fatal("two runs differ");
    }
}

// ---- size ----

// The numbers that shape a layered problem.
namespace layers {

// The share of the keys that fork on one axis.
constexpr double fork_probability = 0.3;
// Every binding depends on two of the keys that follow its key closely.
constexpr int dependencies = 2;
constexpr int window = 40;

}  // namespace layers

// layered builds a problem in which every key has a binding under every activation, so that
// nothing lets verification stop early. A third of the keys fork on one axis.
solver::Problem layered(sampling::Source& r, int keys, int axes, int choices) {
    solver::Problem p;
    p.keys = static_cast<Index>(keys);
    p.is_set.assign(static_cast<std::size_t>(keys), false);
    p.provided.assign(static_cast<std::size_t>(keys), false);
    p.fallback.assign(static_cast<std::size_t>(keys), solver::none);
    p.roots = {0};
    p.axes.assign(static_cast<std::size_t>(axes), static_cast<Index>(choices));
    for (int k = 0; k < keys; ++k) {
        const Index key = static_cast<Index>(k);
        auto deps = [&] {
            Indices ds;
            for (int j = 0; j < layers::dependencies && k + 1 < keys; ++j) {
                ds.push_back(static_cast<Index>(k + 1 + r.intn(std::min(keys - k - 1, layers::window))));
            }
            return ds;
        };
        if (r.float64() < layers::fork_probability) {
            const Index axis = static_cast<Index>(r.intn(axes));
            for (int choice = 0; choice < choices; ++choice) {
                const solver::Point tag{axis, static_cast<Index>(choice)};
                p.bindings.push_back(solver::Binding{key, solver::Kind::define, {tag}, deps()});
            }
        } else {
            p.bindings.push_back(solver::Binding{key, solver::Kind::define, {}, deps()});
        }
    }
    return p;
}

// The cost of a layered problem depends on the seed far more than on its size. Under this seed the
// largest problem needs about as many pairs as Gore's does under Go's generator, 1.1 million; under
// others it needs several times as many, or more than the default budget allows.
constexpr std::uint64_t scale_seed = 2;
// The largest problem that is verified in the build with the sanitizers, which is not optimised.
constexpr int largest_sanitized_keys = 5000;

// Gore: TestVerifyScale. It verifies problems whose activation spaces are far too large to
// enumerate. The number of pairs examined is fixed by the seed; it grows if partial activations
// that a more general one covers are no longer dropped. Gore's numbers belong to Go's generator, so
// they are not expected here: the verdict, two runs that agree and the time are.
TEST(verify_scale) {
    struct Size {
        int keys;
        int axes;
        int choices;
        std::chrono::seconds limit;
    };
    const std::vector<Size> sizes{
        {2000, 8, 3, std::chrono::seconds(5)},      // 6,561 activations
        {5000, 16, 2, std::chrono::seconds(10)},    // 65,536
        {20000, 20, 3, std::chrono::seconds(300)},  // 3.5e9
    };
#ifdef DICXX_TEST_SANITIZED
    constexpr bool sanitized = true;
#else
    constexpr bool sanitized = false;
#endif
    for (const Size& s : sizes) {
        if (sanitized && s.keys > largest_sanitized_keys) {
            continue;
        }
        sampling::Source r(scale_seed);
        const std::expected<solver::Compiled, std::string> c = solver::compile(layered(r, s.keys, s.axes, s.choices));
        if (!c) {
            fatal(c.error());
        }
        const auto start = std::chrono::steady_clock::now();
        const std::expected<solver::Verdict, std::string> v = solver::verify(*c, solver::VerifyOptions{});
        const auto took =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
        if (!v || !v->ok()) {
            fatal(std::format("keys={}: {}", s.keys, outcome(v)));
        }
        note(std::format("keys={} bindings={} axes={} x {}: {} pairs examined in {}", s.keys,
                         c->problem().bindings.size(), s.axes, s.choices, v->examined, took));
        if (took > s.limit && !sanitized) {
            error(std::format("keys={} took {}, more than {}", s.keys, took, s.limit));
        }
        const std::expected<solver::Verdict, std::string> again = solver::verify(*c, solver::VerifyOptions{});
        if (!again || *again != *v) {
            error(std::format("keys={}: two runs differ", s.keys));
        }
    }
}

}  // namespace
