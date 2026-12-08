// Verification: does the module give a valid plan for the roots under every activation? The
// question is answered without constructing anything, at run time or during constant evaluation.
//
// A port of verify.go of Gore (github.com/7mind/gore, MIT licence) at revision 742f5dd.
#pragma once

#include "dicxx/version.hpp"

#if DICXX_REFLECTION
#include <meta>
#endif
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/axis.hpp"
#if !DICXX_DEFINE_STATIC
#include "dicxx/detail/fixed_text.hpp"
#endif
#include "dicxx/detail/text.hpp"
#include "dicxx/injector.hpp"
#include "dicxx/module.hpp"
#include "dicxx/plan.hpp"
#include "dicxx/planner.hpp"
#include "dicxx/solver/verify.hpp"

namespace dicxx {

// Verification says what to verify: the roots, and under which activations.
//
//     Verification().roots<Server>().exclude(Repo::dummy, World::real).provided<Clock>()
//
// It is a value: every member function returns a new one.
class Verification {
  public:
    constexpr Verification() = default;

    // roots names the components whose construction is verified. Verification needs at least one.
    template <component_type... Ts> constexpr Verification roots() const {
        Verification out = *this;
        (out.roots_.push_back(key_of<Ts>()), ...);
        return out;
    }
    constexpr Verification root(Key key) const {
        Verification out = *this;
        out.roots_.push_back(std::move(key));
        return out;
    }

    // exclude forbids a combination of choices: activations that have all of them are not
    // verified. Each call forbids one combination, so exclude(Repo::dummy, World::real) forbids
    // the dummy repository together with the real world and leaves both choices permitted
    // otherwise. To forbid a choice altogether, exclude it alone.
    template <std::convertible_to<Choice>... Cs> constexpr Verification exclude(const Cs&... choices) const {
        Verification out = *this;
        out.exclusions_.push_back(std::vector<Choice>{Choice(choices)...});
        return out;
    }
    // The same for a combination that is given as a list: one that was read from text, for
    // example.
    constexpr Verification exclude(std::vector<Choice> choices) const {
        Verification out = *this;
        out.exclusions_.push_back(std::move(choices));
        return out;
    }

    // provided names keys that the surroundings will supply when the module is used, in addition
    // to what the parent locator of the injector has. A provided key that nothing binds is not
    // missing.
    template <component_type... Ts> constexpr Verification provided() const {
        Verification out = *this;
        (out.provided_.push_back(key_of<Ts>()), ...);
        return out;
    }
    constexpr Verification provided(Key key) const {
        Verification out = *this;
        out.provided_.push_back(std::move(key));
        return out;
    }

    // budget bounds the work: the number of pairs of a key and a partial activation that are
    // examined. When it is exhausted the report is incomplete, which is not a success. The default
    // suffices for modules of thousands of keys over tens of axes.
    constexpr Verification budget(int pairs) const {
        Verification out = *this;
        out.budget_ = pairs;
        out.budget_set_ = true;
        return out;
    }

    // search_budget bounds another kind of work: the steps of the searches for an activation that
    // the exclusions permit. Only exclusions that must be weighed together cost any; when the
    // bound is exhausted the report is incomplete.
    constexpr Verification search_budget(int steps) const {
        Verification out = *this;
        out.search_budget_ = steps;
        out.search_budget_set_ = true;
        return out;
    }

    // allow_unused keeps bindings that no permitted activation ever selects from failing
    // verification. They are still listed in the report.
    constexpr Verification allow_unused() const {
        Verification out = *this;
        out.allow_unused_ = true;
        return out;
    }

    constexpr const std::vector<Key>& root_keys() const noexcept { return roots_; }
    constexpr const std::vector<std::vector<Choice>>& exclusions() const noexcept { return exclusions_; }
    constexpr const std::vector<Key>& provided_keys() const noexcept { return provided_; }
    constexpr int budget_pairs() const noexcept { return budget_; }
    constexpr bool budget_given() const noexcept { return budget_set_; }
    constexpr int search_budget_steps() const noexcept { return search_budget_; }
    constexpr bool search_budget_given() const noexcept { return search_budget_set_; }
    constexpr bool unused_allowed() const noexcept { return allow_unused_; }

  private:
    std::vector<Key> roots_;
    std::vector<std::vector<Choice>> exclusions_;
    std::vector<Key> provided_;
    int budget_ = 0;
    bool budget_set_ = false;
    int search_budget_ = 0;
    bool search_budget_set_ = false;
    bool allow_unused_ = false;
};

// VerificationFailure is a defect of the dependency graph together with the activations under
// which it shows.
struct VerificationFailure {
    // issue is the defect, as planning reports it under the counterexample.
    Issue issue;
    // under is the part of the activation that causes the failure: it has a choice only on the
    // axes that matter. Every permitted activation that agrees with it fails.
    Activation under;
    // counterexample is one complete activation, permitted by the exclusions, under which planning
    // the roots fails with this issue.
    Activation counterexample;
    // regions counts the partial activations under which the defect was found. `under` is the
    // first of them; when there are more, correcting the defect there can leave it elsewhere.
    int regions = 0;

    // to_string renders the failure over several lines.
    constexpr std::string to_string() const {
        std::string out = issue.to_string() + "\n    under: " + under.to_string();
        if (regions > 1) {
            out += " (and under " + detail::decimal(regions - 1) + " more)";
        }
        out += "\n    counterexample: " + counterexample.to_string();
        return out;
    }
};

// Report is the outcome of verification.
struct Report {
    // invalid_definitions and invalid_options tell why verification could not run: mistakes in
    // definitions, as Module::validate reports them, or unusable options. They are empty when
    // verification ran.
    std::vector<DefinitionError> invalid_definitions;
    std::vector<std::string> invalid_options;
    // failures lists the defects found, each once, with a counterexample.
    std::vector<VerificationFailure> failures;
    // unused lists the bindings that no permitted activation selects although they could apply: a
    // default that more specific bindings always override, or a binding whose condition never
    // holds where its key is needed. Bindings of keys the roots never need are not looked at;
    // bindings whose condition the exclusions forbid, and bindings named in a failure, are left
    // out. Unless allow_unused was given, an unused binding makes the report fail.
    std::vector<Binding> unused;
    // incomplete is set when a budget was exhausted. Nothing is proved then, whatever the other
    // fields say.
    bool incomplete = false;
    // search_exhausted tells which budget it was: that of the searches for an activation that the
    // exclusions permit, and not that of the pairs.
    bool search_exhausted = false;
    // vacuous is set when the exclusions forbid every activation. Nothing was verified then, and a
    // report that fails nothing is not a success.
    bool vacuous = false;
    // examined is the number of pairs of a key and a partial activation that were examined.
    int examined = 0;
    bool unused_allowed = false;

    constexpr bool ran() const noexcept { return invalid_definitions.empty() && invalid_options.empty(); }

    // ok reports whether every permitted activation gives a valid plan for the roots: verification
    // ran to the end, found no failure and, unless allow_unused was given, no unused binding.
    constexpr bool ok() const noexcept {
        return ran() && !incomplete && !vacuous && failures.empty() && (unused_allowed || unused.empty());
    }

    // to_string renders the report: a verdict line, then every failure and every unused binding.
    constexpr std::string to_string() const {
        using detail::decimal;
        auto plural = [](std::size_t n, std::string_view noun) {
            return decimal(n) + " " + detail::text(noun) + (n == 1 ? "" : "s");
        };
        std::string out;
        if (!ran()) {
            out = "verification did not run:";
            for (const DefinitionError& e : invalid_definitions) {
                out += "\n    " + e.to_string();
            }
            for (const std::string& e : invalid_options) {
                out += "\n    " + e;
            }
            return out;
        }
        if (search_exhausted) {
            out = "verification is incomplete: the search for an activation that the exclusions permit exhausted its "
                  "budget; nothing is proved";
        } else if (incomplete) {
            out = "verification is incomplete: the budget was exhausted after " + decimal(examined) +
                  " pairs of a key and a partial activation; nothing is proved";
        } else if (vacuous) {
            out = "verification is vacuous: the exclusions forbid every activation, so nothing was verified";
        } else if (ok()) {
            out = "verification passed: every permitted activation gives a plan (" + decimal(examined) +
                  " pairs of a key and a partial activation examined)";
        } else {
            out = "verification failed: " + plural(failures.size(), "failure") + ", " + plural(unused.size(), "unused binding");
        }
        for (const VerificationFailure& f : failures) {
            out += "\n\n" + f.to_string();
        }
        if (!unused.empty()) {
            out += "\n\nnever selected under any permitted activation:";
            for (const Binding& b : unused) {
                out += "\n    " + b.to_string();
            }
        }
        return out;
    }
};

namespace detail {

// counterexample_issue plans under the example of a finding and returns the issue as planning
// reports it there, with the path from a root and the bindings concerned.
constexpr Issue counterexample_issue(const CompiledModule& compiled, const solver::Finding& finding) {
    const auto solved = solver::solve(compiled.compiled(), finding.example);
    if (solved.has_value()) {
        const solver::Issue* cycle = nullptr;
        for (const solver::Issue& found : solved->issues) {
            if (found.kind != finding.issue.kind) {
                continue;
            }
            if (found.kind == solver::IssueKind::cycle) {
                // planning may close the same circle at another key, or meet another circle first
                if (cycle == nullptr) {
                    cycle = &found;
                }
            } else if (found.key == finding.issue.key && found.bindings == finding.issue.bindings) {
                return compiled.issue(*solved, found);
            }
        }
        if (cycle != nullptr) {
            return compiled.issue(*solved, *cycle);
        }
    }
    // not reached if the verifier is right; say what it found, without a path
    solver::Solution blank;
    const std::size_t n = compiled.key_count();
    blank.status.assign(n, solver::Status::unreached);
    blank.def.assign(n, solver::none);
    blank.mutators.resize(n);
    blank.members.resize(n);
    blank.parent.assign(n, solver::none);
    return compiled.issue(blank, finding.issue);
}

constexpr Report verify_module(const Module& module, const Verification& verification, const Outside& surroundings) {
    Report report;
    report.unused_allowed = verification.unused_allowed();

    AxisSpace space;
    report.invalid_definitions = module.definition_errors(space);
    for (const std::vector<Choice>& conjunction : verification.exclusions()) {
        space.add(conjunction);
    }
    report.invalid_definitions.insert(report.invalid_definitions.end(), space.errors().begin(), space.errors().end());
    for (std::size_t i = 0; i < verification.exclusions().size(); ++i) {
        const std::vector<Choice>& conjunction = verification.exclusions()[i];
        if (conjunction.empty()) {
            report.invalid_options.push_back("exclusion " + decimal(i) + " has no choices: it would forbid every activation");
        }
        for (const std::string& defect : check_choices(conjunction)) {
            report.invalid_options.push_back("exclusion " + decimal(i) + ": " + defect);
        }
    }
    if (verification.root_keys().empty()) {
        report.invalid_options.push_back("verification needs at least one root");
    }
    for (std::size_t i = 0; i < verification.root_keys().size(); ++i) {
        if (!verification.root_keys()[i].type) {
            report.invalid_options.push_back("root " + decimal(i) + " has no type");
        }
    }
    if (verification.budget_given() && verification.budget_pairs() <= 0) {
        report.invalid_options.push_back("the budget must be positive, got " + decimal(verification.budget_pairs()));
    }
    if (verification.search_budget_given() && verification.search_budget_steps() <= 0) {
        report.invalid_options.push_back("the search budget must be positive, got " +
                                         decimal(verification.search_budget_steps()));
    }
    if (!report.ran()) {
        return report;
    }

    Outside outside = surroundings;
    outside.listed = &verification.provided_keys();
    const CompiledModule compiled(module, unique_keys(verification.root_keys()), space, outside);
    solver::VerifyOptions options;
    options.budget = verification.budget_pairs();
    options.search_budget = verification.search_budget_steps();
    for (const std::vector<Choice>& conjunction : verification.exclusions()) {
        options.excluded.push_back(compiled.points(unique_choices(conjunction)));
    }
    // the options were checked above, so the solver accepts them
    const solver::Verdict verdict = solver::verify(compiled.compiled(), options).value();
    report.incomplete = verdict.incomplete;
    report.search_exhausted = verdict.search_exhausted;
    report.vacuous = verdict.vacuous;
    report.examined = verdict.examined;

    // bindings that a failure names
    std::vector<bool> named(compiled.bindings().size(), false);
    for (const solver::Finding& finding : verdict.findings) {
        for (solver::Index b : finding.issue.bindings) {
            named[static_cast<std::size_t>(b)] = true;
        }
        report.failures.push_back(VerificationFailure{counterexample_issue(compiled, finding), compiled.activation_of(finding.cube),
                                                      compiled.activation_of(finding.example), finding.regions});
    }
    // One module can serve several subcontexts, and then a binding is in the problem several
    // times: it is unused if it is selected in none of them.
    IndexMap<Binding, BindingIdentityHash> used;
    for (std::size_t b = 0; b < verdict.used.size(); ++b) {
        if (verdict.used[b]) {
            used.insert(compiled.binding(static_cast<solver::Index>(b)));
        }
    }
    IndexMap<Binding, BindingIdentityHash> listed;
    for (solver::Index b : verdict.unused) {
        const Binding& binding = compiled.binding(b);
        if (!named[static_cast<std::size_t>(b)] && !used.contains(binding) && listed.insert(binding).second) {
            report.unused.push_back(binding);
        }
    }
    return report;
}

}  // namespace detail

// verify decides, without constructing anything, whether the module gives a valid plan for the
// roots under every activation: under every combination of choices of the axes that the bindings
// mention, minus the combinations that the verification excludes. The choices of an axis are the
// enumerators of its enumeration, whether or not a binding mentions them.
//
// Verification does not try the activations one by one. It follows the roots through the bindings
// and keeps, for every key, the partial activations under which the key is needed, so its cost
// depends on how the conditions of the bindings interact and not on the number of activations. See
// docs/activation-semantics.md.
//
// A failure comes with a counterexample: a complete activation under which planning fails in the
// way the failure says. A key that the module does not bind is missing unless the verification
// names it as provided.
//
// verify concerns complete activations. Planning under an activation that leaves an axis open can
// fail where every completion succeeds, because a decision may depend on the open axis.
constexpr Report verify(const Module& module, const Verification& verification) {
    return detail::verify_module(module, verification, detail::Outside{});
}

// verify with an injector also takes what the parent locator of the injector has as provided.
constexpr Report verify(const Injector& injector, const Module& module, const Verification& verification) {
    return detail::verify_module(module, verification, injector.outside(nullptr));
}

// StaticReport is the outcome of a verification during constant evaluation, in a form that
// outlives it.
//
// With std::define_static_string (P3491) the rendered report is a text in static storage, and
// message is a std::string_view. Without it (the frontend without static reflection) the report
// keeps its text in itself: message is a text of at most DICXX_STATIC_REPORT_CAPACITY characters
// that has data() and size(), converts to a std::string_view and compares with one. A report that
// is longer is cut, and its last line says so and how long it was. Code for both writes
// std::string_view(report.message) where it needs more of a std::string_view than that.
#if DICXX_DEFINE_STATIC
struct StaticReport {
    bool ok;
    // message is the rendered report.
    std::string_view message;

    constexpr explicit operator bool() const noexcept { return ok; }
};
#else
struct StaticReport {
    bool ok;
    // message is the rendered report, or the start of one that is longer than the capacity.
    detail::StaticText message;

    constexpr explicit operator bool() const noexcept { return ok; }
};
#endif

// verify_static verifies a module during constant evaluation. It is given the module, or the
// constexpr function that builds it, and is meant for a static_assert:
//
//     constexpr auto wiring = dicxx::verify_static(app, dicxx::Verification().roots<Server>());
//     static_assert(wiring.ok, wiring.message);
//
// The program does not compile unless every activation gives a plan, and the compiler prints the
// report: the missing component, the path to it, the binding that needs it and a counterexample.
// The activation is still chosen when the program runs.
#if DICXX_DEFINE_STATIC
consteval StaticReport verify_static(const Module& module, const Verification& verification) {
    const Report report = verify(module, verification);
    const std::string message = report.to_string();
    return StaticReport{report.ok(), std::string_view(std::define_static_string(message), message.size())};
}
#else
consteval StaticReport verify_static(const Module& module, const Verification& verification) {
    const Report report = verify(module, verification);
    return StaticReport{report.ok(), detail::static_text(report.to_string())};
}
#endif

template <std::invocable MakeModule>
    requires std::convertible_to<std::invoke_result_t<MakeModule>, Module>
consteval StaticReport verify_static(MakeModule make_module, const Verification& verification) {
    return verify_static(Module(make_module()), verification);
}

}  // namespace dicxx
