// The recorded answers of upstream distage, replayed through the public API of the library: every
// model of the conformance corpus becomes a dicxx::Module made with the DSL, the planner plans it
// under every recorded activation, and the plan must be what dicxx::solver answers for the same
// model and what Scala distage 1.2.25 answered.
//
// tests/solver/corpus_test.cpp holds the solver to the corpus. This program holds what that test
// does not reach: the translation of a module into a problem of the solver and of the answer into
// a Plan or into issues (dicxx/planner.hpp), and the translation that verification makes of the
// same module (dicxx/verify.hpp).
//
// After planner_test.go (TestCorpusThroughThePublicAPI with buildModel and upstreamView) and
// verify_test.go (TestVerifyAgainstPlanning) of Gore (github.com/7mind/gore, MIT licence,
// Copyright (c) 2026 Septimal Mind) at revision 742f5dd. Every test says what it holds that
// Gore's tests do not. The corpus is the one of tests/solver: the build unpacks it and gives the
// path of the text as DICXX_SOLVER_CORPUS.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/dicxx.hpp"
#include "solver/model.hpp"
#include "solver/reporting.hpp"

#ifndef DICXX_SOLVER_CORPUS
#error "DICXX_SOLVER_CORPUS must be the path of the unpacked corpus"
#endif

namespace {

namespace solver = dicxx::solver;
namespace words = conformance::protocol_words;

using conformance::position;
using conformance::text::contains;
using conformance::text::join;
using reporting::error;
using reporting::fatal;
using reporting::note;

// What Gore's docs/activation-semantics.md says about the corpus, and what tests/solver/
// corpus_test.cpp expects of the solver: 4,000 random modules, each planned under every partial
// activation of its axes.
constexpr std::size_t documented_models = 4000;
constexpr std::size_t documented_cases = 56459;
// The cases with the same verdict, the same definition per key, the same mutators, the same set
// members and the same unbound keys.
constexpr int documented_agreements = 52885;
// The cases that upstream refuses for the module-wide reason and this port plans.
constexpr int documented_module_wide_refusals = 3574;
// The differences of a kind that are printed in full; all of them are counted.
constexpr int shown_differences = 5;

// The axes of the corpus. An axis is an enumeration here and its choices are the enumerators, so
// the axes that the generator of the corpus draws from are declared once, for all models, each
// with every choice that the generator can give it.
// They have their names from annotations; without static reflection, where an annotation cannot be
// written, from an AxisDeclaration.
#if DICXX_REFLECTION
enum class [[=dicxx::named("x0")]] X0 { v0, v1, v2 };
enum class [[=dicxx::named("x1")]] X1 { v0, v1, v2 };
enum class [[=dicxx::named("x2")]] X2 { v0, v1, v2 };
enum class [[=dicxx::named("x3")]] X3 { v0, v1, v2 };
#else
enum class X0 { v0, v1, v2 };
enum class X1 { v0, v1, v2 };
enum class X2 { v0, v1, v2 };
enum class X3 { v0, v1, v2 };
constexpr auto dicxx_axis(X0) { return dicxx::AxisDeclaration<X0>().named("x0"); }
constexpr auto dicxx_axis(X1) { return dicxx::AxisDeclaration<X1>().named("x1"); }
constexpr auto dicxx_axis(X2) { return dicxx::AxisDeclaration<X2>().named("x2"); }
constexpr auto dicxx_axis(X3) { return dicxx::AxisDeclaration<X3>().named("x3"); }
#endif

// corpus_axes has one choice of every axis, which stands for the axis.
constexpr std::array corpus_axes{dicxx::Choice(X0{}), dicxx::Choice(X1{}), dicxx::Choice(X2{}), dicxx::Choice(X3{})};

std::string read(const char* path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        fatal(std::format("cannot open the corpus {}", path));
    }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) {
        fatal(std::format("cannot read the corpus {}", path));
    }
    return content;
}

// corpus returns the recorded run of the oracle. The text is read once for all tests.
const conformance::Corpus& corpus() {
    static const conformance::Corpus parsed = [] {
        std::expected<conformance::Corpus, std::string> c = conformance::parse_corpus(read(DICXX_SOLVER_CORPUS));
        if (!c) {
            fatal(c.error());
        }
        return std::move(*c);
    }();
    return parsed;
}

// shown renders a model as the corpus has it, for the report of a failure.
std::string shown(const conformance::Model& model) { return conformance::protocol(model, {}, {}); }

// ---- a model as a module ----

// axis_of returns the axis that a model names. An axis of the corpus for which no enumeration is
// declared here ends the test.
dicxx::Choice axis_of(const conformance::Model& model, std::string_view axis) {
    std::vector<std::string> declared;
    for (const dicxx::Choice& known : corpus_axes) {
        if (known.axis_name() == axis) {
            return known;
        }
        declared.emplace_back(known.axis_name());
    }
    fatal(std::format("model {} has the axis {}: this test declares enumerations for {} only", model.id, axis,
                      join(declared, ", ")));
}

// choice_of returns the choice that a point of a model names. A choice of the corpus that is not
// an enumerator of its axis here ends the test.
dicxx::Choice choice_of(const conformance::Model& model, const conformance::Point& point) {
    const dicxx::Choice axis = axis_of(model, point.axis);
    const std::span<const char* const> names = axis.choice_names();
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (point.value == names[i]) {
            return axis.with_index(static_cast<std::int32_t>(i));
        }
    }
    fatal(std::format("model {} has the choice {}: the enumeration of the axis in this test has {} only", model.id,
                      conformance::to_string(point), join(std::vector<std::string>(names.begin(), names.end()), ", ")));
}

// activation_of converts a named activation of a model.
dicxx::Activation activation_of(const conformance::Model& model, const conformance::Activation& named) {
    std::vector<dicxx::Choice> choices;
    for (const conformance::Point& point : named.points()) {
        choices.push_back(choice_of(model, point));
    }
    return dicxx::Activation(std::move(choices));
}

// key_named returns the key of a name of a model: a plain key is the component std::string of that
// name, a set key the component Set<std::string> of that name.
dicxx::Key key_named(const conformance::Model& model, std::string_view name) {
    return contains(model.sets, name) ? dicxx::key_of<dicxx::Set<std::string>>(name) : dicxx::key_of<std::string>(name);
}

// needing declares the dependencies of a bind on its functoid, which does not receive them.
template <class X>
dicxx::Functoid<X> needing(dicxx::Functoid<X> functoid, const conformance::Model& model,
                           const conformance::Bind& bind) {
    for (const std::string& dependency : bind.deps) {
        if (contains(model.sets, dependency)) {
            functoid = functoid.template add_dependency<dicxx::Set<std::string>>(dependency);
        } else {
            functoid = functoid.template add_dependency<std::string>(dependency);
        }
    }
    return functoid;
}

// tagged gives a definition the tags of a bind. They come from data, so they are added one by one.
template <class Definition>
Definition tagged(Definition definition, const conformance::Model& model, const conformance::Bind& bind) {
    for (const conformance::Point& tag : bind.tags) {
        definition = definition.tagged(choice_of(model, tag));
    }
    return definition;
}

// Built is the module of a model, with what leads from its plans back to the model.
struct Built {
    dicxx::Module module;
    // bindings has the binding of every bind of the model, at the position of the bind.
    std::vector<dicxx::Binding> bindings;
    std::vector<dicxx::Key> roots;
};

// build turns a model into a module of named string components: buildModel of Gore. The sets are
// declared first and every element comes with a declaration of its own. Every provider adds one to
// *calls when it runs. A definition and an element produce the identifier of their bind; a
// modification leaves the component as it is.
Built build(const conformance::Model& model, int* calls) {
    Built built;
    for (const std::string& set : model.sets) {
        built.module = dicxx::module(built.module, dicxx::many<std::string>().named(set));
    }
    for (const conformance::Bind& bind : model.binds) {
        auto maker = [&] {
            return needing(dicxx::functoid([calls, id = bind.id] {
                               ++*calls;
                               return id;
                           }),
                           model, bind);
        };
        switch (bind.kind) {
        case conformance::Kind::plain: {
            const auto definition = tagged(dicxx::make<std::string>().named(bind.key), model, bind).from(maker());
            built.bindings.push_back(definition.definitions().front());
            built.module = dicxx::module(built.module, definition);
            break;
        }
        case conformance::Kind::mutator: {
            const auto modifier = needing(dicxx::functoid([calls](std::string&) { ++*calls; }), model, bind);
            const auto definition = tagged(dicxx::modify<std::string>().named(bind.key), model, bind).by(modifier);
            built.bindings.push_back(definition.definitions().front());
            built.module = dicxx::module(built.module, definition);
            break;
        }
        case conformance::Kind::set_element: {
            const auto definition = tagged(dicxx::many<std::string>().named(bind.key).add(maker()), model, bind);
            // the element follows the declaration that it comes with
            built.bindings.push_back(definition.definitions().back());
            built.module = dicxx::module(built.module, definition);
            break;
        }
        default:
            fatal(std::format("model {}: the bind {} has an unknown kind", model.id, bind.id));
        }
    }
    for (const std::string& root : model.roots) {
        built.roots.push_back(key_named(model, root));
    }
    const std::vector<dicxx::DefinitionError> errors = built.module.validate();
    if (!errors.empty()) {
        fatal(std::format("model {}: the module has {} definition errors, the first: {}\n{}", model.id, errors.size(),
                          errors.front().to_string(), shown(model)));
    }
    return built;
}

// bind_position returns the position, among the binds of the model, of the bind that a binding of
// a plan or of a report was made from.
std::size_t bind_position(const conformance::Model& model, const Built& built, const dicxx::Binding& binding) {
    const auto at = std::ranges::find(built.bindings, binding);
    if (at == built.bindings.end()) {
        fatal(std::format("model {}: {} is not the binding of a bind of the model\n{}", model.id, binding.to_string(),
                          shown(model)));
    }
    return static_cast<std::size_t>(at - built.bindings.begin());
}

const conformance::Bind& bind_of(const conformance::Model& model, const Built& built, const dicxx::Binding& binding) {
    return model.binds[bind_position(model, built, binding)];
}

// provider_calls counts the runs of the providers of the modules that the tests share. Planning
// and verification run none of them.
int provider_calls = 0;

// Replayed is what the tests share of one model.
struct Replayed {
    Built built;
    conformance::Translation translation;
};

// replayed returns the module of a model of the corpus and the translation of the model for the
// solver. Each is made once.
const Replayed& replayed(std::size_t number) {
    static std::vector<std::optional<Replayed>> all(corpus().models.size());
    std::optional<Replayed>& of_model = all.at(number);
    if (!of_model) {
        const conformance::Model& model = corpus().models[number];
        std::expected<conformance::Translation, std::string> translated = conformance::translate(model);
        if (!translated) {
            fatal(std::format("model {}: {}", model.id, translated.error()));
        }
        of_model = Replayed{build(model, &provider_calls), std::move(*translated)};
    }
    return *of_model;
}

// ---- the answer of the solver ----

// solver_activation converts a named activation for the solver. Its names are those of the model,
// so a refusal is a defect of this test.
solver::Activation solver_activation(const conformance::Model& model, const conformance::Translation& tr,
                                     const conformance::Activation& named) {
    std::expected<solver::Activation, std::string> act = tr.activation(named);
    if (!act) {
        fatal(std::format("model {} under {{{}}}: {}", model.id, named.to_string(), act.error()));
    }
    return std::move(*act);
}

solver::Solution solved(const conformance::Model& model, const conformance::Translation& tr,
                        const solver::Activation& act) {
    std::expected<solver::Solution, std::string> sol = solver::solve(tr.compiled, act);
    if (!sol) {
        fatal(std::format("model {}: {}", model.id, sol.error()));
    }
    return std::move(*sol);
}

// ---- a plan as the oracle prints it ----

// only_issues reports whether a refusal of the planner concerns the dependency graph. Definition
// errors or a faulty activation would be mistakes of the module or of the activation that this
// test makes of the corpus.
bool only_issues(const dicxx::PlanningError& refusal) {
    return refusal.definition_errors.empty() && refusal.activation_errors.empty() && !refusal.issues.empty();
}

// upstream_view renders a plan the way the oracle prints an upstream plan: upstreamView of Gore.
std::string upstream_view(const conformance::Model& model, const Built& built, const dicxx::Plan& plan) {
    std::vector<std::string> calls;
    std::vector<std::string> sets;
    std::vector<std::string> imports;
    for (const dicxx::Step& step : plan.steps()) {
        std::vector<std::string> ids;
        switch (step.kind) {
        case dicxx::StepKind::import:
            imports.push_back(step.key.name.str());
            break;
        case dicxx::StepKind::set:
            for (const dicxx::Binding& element : step.elements) {
                ids.push_back(bind_of(model, built, element).id);
            }
            std::ranges::sort(ids);
            sets.push_back(step.key.name.str() + "=[" + join(ids, "+") + "]");
            break;
        case dicxx::StepKind::make:
            if (!step.binding.has_value()) {
                fatal(std::format("model {}: the step that makes {} has no binding", model.id, step.key.to_string()));
            }
            ids.push_back(bind_of(model, built, *step.binding).id);
            for (const dicxx::Binding& modification : step.modifications) {
                ids.push_back(bind_of(model, built, modification).id);
            }
            std::ranges::sort(ids);
            calls.push_back(step.key.name.str() + "=" + join(ids, "+"));
            break;
        case dicxx::StepKind::local:
            fatal(std::format("model {}: a module without subcontexts has the local step {}", model.id,
                              step.key.to_string()));
        }
    }
    std::ranges::sort(calls);
    std::ranges::sort(sets);
    std::ranges::sort(imports);
    return std::string(words::planned) + "calls=" + join(calls, ";") + " sets=" + join(sets, ";") +
           " imports=" + join(imports, ",");
}

// ---- what the oracle's line does not show ----

// order_defect holds a plan to what a line of the oracle, which is sorted, cannot show, and
// returns the first thing that does not hold:
//
//   - the plan names the activation and the roots it was made for;
//   - the binding of a set step is a declaration of its set;
//   - modifications and elements are in the order of their definition;
//   - a step depends on the keys that the model gives the binds of the step as dependencies;
//   - every step comes after the steps it depends on, and among the steps that could come next,
//     one that comes from outside is taken, of several the one whose key the module mentions
//     first, else the one whose binding the module defines first.
//
// The translation of the model numbers the keys in the order of their first mention.
std::optional<std::string> order_defect(const conformance::Model& model, const Built& built,
                                        const conformance::Translation& tr, const dicxx::Activation& activation,
                                        const dicxx::Plan& plan) {
    if (plan.activation() != activation || plan.roots() != built.roots) {
        return "the plan does not name the activation and the roots it was made for";
    }
    const std::vector<dicxx::Binding>& defined = built.module.bindings();
    auto place = [&](const dicxx::Binding& binding) { return std::ranges::find(defined, binding) - defined.begin(); };
    auto in_order = [&](const std::vector<dicxx::Binding>& bindings) {
        return std::ranges::is_sorted(bindings, std::ranges::less(), place) &&
               std::ranges::adjacent_find(bindings) == bindings.end();
    };
    const std::vector<dicxx::Step>& steps = plan.steps();
    // Rank decides between the steps that could come next. What the module makes has the place of
    // its binding in the module. What comes from outside precedes all of that and has the number
    // of its key.
    using Rank = std::pair<std::ptrdiff_t, solver::Index>;
    constexpr std::ptrdiff_t from_outside = -1;
    constexpr solver::Index made_here = 0;
    std::vector<Rank> rank;
    for (const dicxx::Step& step : steps) {
        const std::string name = step.key.to_string();
        std::vector<dicxx::Binding> used;
        switch (step.kind) {
        case dicxx::StepKind::import:
            if (tr.find_key(step.key.name) == solver::none) {
                return "the model does not mention the imported " + name;
            }
            rank.emplace_back(from_outside, tr.find_key(step.key.name));
            break;
        case dicxx::StepKind::set:
            if (!step.binding.has_value() || step.binding->kind() != dicxx::BindingKind::set ||
                step.binding->key() != step.key || !std::ranges::contains(defined, *step.binding)) {
                return "the binding of the set step " + name + " is not a declaration of the set";
            }
            // a set is defined where its key is first bound
            rank.emplace_back(std::ranges::find(defined, step.key, &dicxx::Binding::key) - defined.begin(), made_here);
            used = step.elements;
            break;
        case dicxx::StepKind::make:
            if (!step.binding.has_value()) {
                return "the make step " + name + " has no binding";
            }
            rank.emplace_back(place(*step.binding), made_here);
            used.push_back(*step.binding);
            used.insert(used.end(), step.modifications.begin(), step.modifications.end());
            break;
        case dicxx::StepKind::local:
            return "the local step " + name;
        }
        if (!in_order(step.modifications) || !in_order(step.elements)) {
            return "the modifications or the elements of " + name + " are not in the order of their definition";
        }
        std::vector<std::string> declared;
        for (const dicxx::Binding& binding : used) {
            for (const std::string& dependency : bind_of(model, built, binding).deps) {
                std::string key = key_named(model, dependency).to_string();
                if (!contains(declared, key)) {
                    declared.push_back(std::move(key));
                }
            }
        }
        std::vector<std::string> listed;
        for (const dicxx::Key& dependency : step.dependencies) {
            listed.push_back(dependency.to_string());
        }
        std::ranges::sort(declared);
        std::ranges::sort(listed);
        if (declared != listed) {
            return std::format("the step of {} depends on [{}], its binds on [{}]", name, join(listed, ", "),
                               join(declared, ", "));
        }
    }
    for (std::size_t at = 0; at < steps.size(); ++at) {
        // could_come: every dependency of the step is made by one of the steps before `at`
        auto could_come = [&](const dicxx::Step& step) {
            return std::ranges::all_of(step.dependencies, [&](const dicxx::Key& dependency) {
                const std::int32_t made = plan.position(dependency);
                return made >= 0 && static_cast<std::size_t>(made) < at;
            });
        };
        if (plan.position(steps[at].key) != static_cast<std::int32_t>(at)) {
            return "two steps make " + steps[at].key.to_string();
        }
        if (!could_come(steps[at])) {
            return "the step of " + steps[at].key.to_string() + " comes before a step it depends on";
        }
        for (std::size_t later = at + 1; later < steps.size(); ++later) {
            if (rank[later] < rank[at] && could_come(steps[later])) {
                std::string_view why = "is defined first";
                if (rank[later].first == from_outside) {
                    why = rank[at].first == from_outside ? "is mentioned first" : "comes from outside";
                }
                return std::format("the step of {} comes before the step of {}, which could come there and {}",
                                   steps[at].key.to_string(), steps[later].key.to_string(), why);
            }
        }
    }
    return std::nullopt;
}

// ---- the issues of a refusal ----

// PlainIssue is an issue of planning in the terms of a model. What the planner reports and what it
// owes for an answer of the solver are compared in this form.
struct PlainIssue {
    dicxx::IssueKind kind = dicxx::IssueKind::missing_binding;
    dicxx::Key key;
    std::vector<dicxx::Key> path;
    // binds are the positions of the binds concerned among the binds of the model.
    std::vector<std::size_t> binds;
    std::string axis;
    std::vector<dicxx::Key> cycle;

    bool operator==(const PlainIssue&) const = default;
};

// described renders issues one per line, for the report of a difference.
std::string described(const conformance::Model& model, const std::vector<PlainIssue>& issues) {
    auto keys = [](const std::vector<dicxx::Key>& listed) {
        std::vector<std::string> texts;
        for (const dicxx::Key& key : listed) {
            texts.push_back(key.to_string());
        }
        return join(texts, " > ");
    };
    std::string lines;
    for (const PlainIssue& issue : issues) {
        std::vector<std::string> ids;
        for (std::size_t bind : issue.binds) {
            ids.push_back(model.binds.at(bind).id);
        }
        lines += std::format("\n  {}: {}; path [{}]; binds [{}]; axis [{}]; cycle [{}]", dicxx::to_string(issue.kind),
                             issue.key.to_string(), keys(issue.path), join(ids, " "), issue.axis, keys(issue.cycle));
    }
    return lines.empty() ? "\n  nothing" : lines;
}

// plain puts an issue that the library reports in the terms of the model.
PlainIssue plain(const conformance::Model& model, const Built& built, const dicxx::Issue& issue) {
    std::vector<std::size_t> binds;
    for (const dicxx::Binding& binding : issue.bindings) {
        binds.push_back(bind_position(model, built, binding));
    }
    return PlainIssue{issue.kind, issue.key, issue.path, std::move(binds), issue.axis, issue.cycle};
}

// reported_issues returns the issues of a refusal of the planner, in their order.
std::vector<PlainIssue> reported_issues(const conformance::Model& model, const Built& built,
                                        const dicxx::PlanningError& refusal) {
    std::vector<PlainIssue> issues;
    for (const dicxx::Issue& issue : refusal.issues) {
        issues.push_back(plain(model, built, issue));
    }
    return issues;
}

// defect_name names what an issue is about, under whatever activation it shows and whatever leads
// to it: the kind, the key and the binds concerned. The binds of a missing binding are left out:
// they are those that need the key on the path taken, which differs between activations.
std::string defect_name(const conformance::Model& model, const PlainIssue& issue) {
    std::string name = std::format("{} of {}", dicxx::to_string(issue.kind), issue.key.to_string());
    if (issue.kind != dicxx::IssueKind::missing_binding) {
        for (std::size_t bind : issue.binds) {
            name += " " + model.binds.at(bind).id;
        }
    }
    return name;
}

// expected_issues returns the issues that planning owes for a solution of the solver, in their
// order: what the function `issue` of planner.go of Gore makes of an issue of the solver. A key
// without a binding that the surroundings provide is imported and not missing.
std::vector<PlainIssue> expected_issues(const conformance::Model& model, const conformance::Translation& tr,
                                        const solver::Solution& sol, const std::vector<std::string>& provided) {
    auto key = [&](solver::Index k) { return key_named(model, tr.keys.at(position(k))); };
    std::vector<PlainIssue> issues;
    for (const solver::Issue& found : sol.issues) {
        PlainIssue issue;
        issue.key = key(found.key);
        for (solver::Index b : found.bindings) {
            issue.binds.push_back(position(b));
        }
        switch (found.kind) {
        case solver::IssueKind::missing: {
            if (contains(provided, issue.key.name)) {
                continue;
            }
            issue.kind = dicxx::IssueKind::missing_binding;
            // the bindings that need the key: of those selected for the key through which it was
            // reached, the ones that depend on it
            const solver::Index parent = sol.parent.at(position(found.key));
            if (parent == solver::none) {
                break;
            }
            const std::size_t through = position(parent);
            std::vector<solver::Index> selected = sol.mutators.at(through);
            if (sol.def.at(through) != solver::none) {
                selected.insert(selected.begin(), sol.def[through]);
            }
            selected.insert(selected.end(), sol.members.at(through).begin(), sol.members[through].end());
            for (solver::Index b : selected) {
                if (std::ranges::contains(tr.problem().bindings.at(position(b)).deps, found.key)) {
                    issue.binds.push_back(position(b));
                }
            }
            break;
        }
        case solver::IssueKind::conflict:
            issue.kind = dicxx::IssueKind::conflicting_bindings;
            break;
        case solver::IssueKind::undetermined_element:
        case solver::IssueKind::undetermined_mutator:
            issue.kind = dicxx::IssueKind::unset_axis;
            issue.axis = tr.axes.at(position(found.axis));
            break;
        case solver::IssueKind::mutator_without_definition:
            issue.kind = dicxx::IssueKind::modification_without_binding;
            break;
        case solver::IssueKind::cycle:
            // tests/solver/corpus/README.md: the modules contain no cycles
            fatal(std::format("model {}: the solver finds a cycle in a model of the corpus\n{}", model.id,
                              shown(model)));
        }
        for (solver::Index k : sol.path(found.key)) {
            issue.path.push_back(key(k));
        }
        issues.push_back(std::move(issue));
    }
    return issues;
}

// ---- the surroundings ----

// everything says that the surroundings provide every key.
bool everything(const void*, const dicxx::Key&) { return true; }

// unbound_names lists the names that a model mentions and its module does not bind, in the order
// of their first mention: the keys that the oracle imports under every activation.
std::vector<std::string> unbound_names(const conformance::Model& model, const Built& built) {
    std::vector<std::string> names;
    auto mention = [&](const std::string& name) {
        if (!std::ranges::contains(built.module.bindings(), key_named(model, name), &dicxx::Binding::key) &&
            !contains(names, name)) {
            names.push_back(name);
        }
    };
    for (const conformance::Bind& bind : model.binds) {
        std::ranges::for_each(bind.deps, mention);
    }
    std::ranges::for_each(model.roots, mention);
    return names;
}

// with_every_choice returns a model with every enumerator declared as a choice of its axes: the
// model as verification sees it.
//
// The choices of an axis are the enumerators of its enumeration, for verification too: an axis
// for which the model has two choices has three here. The third, which no binding of the model
// mentions, is a configuration like the others. So there are more complete activations than the
// recorder of the corpus enumerated, and every one of the recorder's is among them.
conformance::Model with_every_choice(const conformance::Model& model) {
    conformance::Model full = model;
    for (const conformance::Axis& axis : model.axes) {
        for (const char* choice : axis_of(model, axis.name).choice_names()) {
            conformance::declare_choice(full, axis.name, choice);
        }
    }
    return full;
}

// in_the_corpus reports whether an activation has only choices that the model mentions.
bool in_the_corpus(const conformance::Model& model, const conformance::Activation& named) {
    return std::ranges::all_of(named.points(), [&](const conformance::Point& point) {
        return contains(conformance::choices(model, point.axis), point.value);
    });
}

// has_all reports whether an activation has every one of the given choices.
bool has_all(const dicxx::Activation& activation, const std::vector<dicxx::Choice>& choices) {
    auto chosen = [&](const dicxx::Choice& choice) { return std::ranges::contains(activation.choices(), choice); };
    return std::ranges::all_of(choices, chosen);
}

// Outcome is what planning under one complete activation shows: the names of the defects, none
// for a plan.
struct Outcome {
    dicxx::Activation activation;
    std::vector<std::string> defects;
};

bool same_issue(const dicxx::Issue& a, const dicxx::Issue& b) {
    return a.kind == b.kind && a.key == b.key && a.path == b.path && a.bindings == b.bindings && a.axis == b.axis &&
           a.cycle == b.cycle;
}

// provider_count is the number of providers that producing a plan runs.
std::size_t provider_count(const dicxx::Plan& plan) {
    std::size_t providers = 0;
    for (const dicxx::Step& step : plan.steps()) {
        providers += (step.kind == dicxx::StepKind::make ? 1 : 0) + step.modifications.size() + step.elements.size();
    }
    return providers;
}

}  // namespace

// From TestCorpusThroughThePublicAPI: the recorded answers of the Scala planner against the
// planner of this library. A key that nothing binds is an import upstream; here that needs
// surroundings that provide every key.
//
// Every case must give what dicxx::solver gives, which the corpus test of the solver compares with
// upstream: equal, or different only by upstream's module-wide check of set elements and
// modifications. No provider may run.
//
// Not in Gore's test: every plan is also held to what the sorted line of the oracle does not show,
// see order_defect.
TEST(corpus_through_the_public_api) {
    const conformance::Corpus& c = corpus();
    // dicxx::plan takes nothing from the surroundings and an Injector only what a parent locator
    // holds, which would have to be produced first. So the internal entry of planning is called,
    // with surroundings that provide every key: the injector `everything` of Gore's test.
    const dicxx::detail::Outside outside{nullptr, &everything, nullptr};
    int agree = 0;
    int module_wide = 0;
    int otherwise = 0;
    int against_the_solver = 0;
    int out_of_order = 0;
    for (const conformance::Case& cs : c.cases) {
        const conformance::Model& model = c.models.at(cs.model);
        const Built& built = replayed(cs.model).built;
        const conformance::Translation& tr = replayed(cs.model).translation;
        // differs records a difference of a kind and shows the first of them, with the model
        auto differs = [&](int& count, const std::string& what,
                           std::source_location where = std::source_location::current()) {
            if (++count <= shown_differences) {
                error(std::format("model {} under {{{}}}: {}\n{}", model.id, cs.activation.to_string(), what,
                                  shown(model)),
                      where);
            }
        };

        const dicxx::Activation activation = activation_of(model, cs.activation);
        const std::expected<dicxx::Plan, dicxx::PlanningError> planned =
            dicxx::detail::make_plan(built.module, activation, built.roots, outside);
        std::string got(words::refused);
        if (planned) {
            got = upstream_view(model, built, *planned);
            if (const std::optional<std::string> defect = order_defect(model, built, tr, activation, *planned)) {
                differs(out_of_order, *defect + "\n" + planned->to_string());
            }
        } else if (!only_issues(planned.error())) {
            fatal(std::format("model {} under {{{}}}: {}\n{}", model.id, cs.activation.to_string(),
                              planned.error().to_string(), shown(model)));
        }

        const solver::Activation act = solver_activation(model, tr, cs.activation);
        const std::string want = conformance::upstream_view(model, tr, solved(model, tr, act));
        if (got != want) {
            // a defect of the translation that the planner makes: the solver is the same
            differs(against_the_solver,
                    std::format("the planner and the solver disagree\n  planner: {}\n  solver:  {}", got, want));
        }
        if (got == cs.upstream) {
            ++agree;
        } else if (cs.upstream == words::refused && conformance::upstream_module_wide_failure(model, tr, act)) {
            ++module_wide;
        } else {
            differs(otherwise, std::format("upstream and the planner disagree\n  upstream: {}\n  here:     {}",
                                           cs.upstream, got));
        }
    }
    note(std::format("{} cases of {} models through the planner: {} agree with upstream, {} differ only by upstream's "
                     "module-wide check, {} otherwise; {} differ from the solver, {} plans out of order",
                     c.cases.size(), c.models.size(), agree, module_wide, otherwise, against_the_solver, out_of_order));
    CHECK_EQ(against_the_solver, 0);
    CHECK_EQ(out_of_order, 0);
    CHECK_EQ(otherwise, 0);
    CHECK_EQ(c.models.size(), documented_models);
    CHECK_EQ(c.cases.size(), documented_cases);
    CHECK_EQ(agree, documented_agreements);
    CHECK_EQ(module_wide, documented_module_wide_refusals);
    // planning ran no provider
    CHECK_EQ(provider_calls, 0);
}

// What the corpus cannot show about the order of steps: its modules define the bindings of a key
// one after the other, so the first binding of a key and the definition that is selected for it
// never rank two keys differently. Here they do: `a` is defined before `b` and after it, and
// either step could come first. The step of `a` takes the place of the definition that the
// activation selects.
//
// The orders are those of Gore at revision 742f5dd for the same module. No test of Gore holds
// them: Gore was run on the module for this test.
TEST(a_step_takes_the_place_of_the_selected_definition) {
    auto text = [] { return std::string(); };
    const dicxx::Module module = dicxx::module(dicxx::make<std::string>().named("a").tagged(X0::v0).from(text),
                                               dicxx::make<std::string>().named("b").from(text),
                                               dicxx::make<std::string>().named("a").tagged(X0::v1).from(text));
    auto steps = [&](X0 choice) {
        const std::expected<dicxx::Plan, dicxx::PlanningError> planned = dicxx::plan(
            module, dicxx::Activation{choice}, {dicxx::key_of<std::string>("a"), dicxx::key_of<std::string>("b")});
        if (!planned) {
            fatal(planned.error().to_string());
        }
        std::vector<std::string> names;
        for (const dicxx::Step& step : planned->steps()) {
            names.push_back(step.key.name.str());
        }
        return join(names, " ");
    };
    CHECK_EQ(steps(X0::v0), "a b");
    CHECK_EQ(steps(X0::v1), "b a");
}

// Not in Gore: the same cases through dicxx::plan, which takes nothing from the surroundings, as
// the problem that tests/solver/model.hpp makes of a model takes nothing. So the answer of the
// planner can be compared whole with the answer of the solver. Where the solver plans, the plan is
// the solver's selection. Where it does not, the refusal names the solver's issues one for one, as
// planner.go of Gore translates them: the kind, the key, the path from a root, the bindings
// concerned (for a missing binding, those that need the key) and the axis without a choice.
TEST(planning_without_surroundings_gives_the_answer_of_the_solver) {
    const conformance::Corpus& c = corpus();
    int plans = 0;
    int refusals = 0;
    int missing = 0;
    int conflicting = 0;
    int on_an_unset_axis = 0;
    int differences = 0;
    for (const conformance::Case& cs : c.cases) {
        const conformance::Model& model = c.models.at(cs.model);
        const Built& built = replayed(cs.model).built;
        const conformance::Translation& tr = replayed(cs.model).translation;
        const solver::Solution sol = solved(model, tr, solver_activation(model, tr, cs.activation));
        const std::vector<PlainIssue> expected = expected_issues(model, tr, sol, {});
        const std::expected<dicxx::Plan, dicxx::PlanningError> planned =
            dicxx::plan(built.module, activation_of(model, cs.activation), built.roots);
        std::string difference;
        if (planned) {
            ++plans;
            const std::string got = upstream_view(model, built, *planned);
            const std::string want = conformance::upstream_view(model, tr, sol);
            if (!expected.empty()) {
                difference = "the planner plans and the solver finds" + described(model, expected);
            } else if (got != want) {
                difference =
                    std::format("the planner and the solver disagree\n  planner: {}\n  solver:  {}", got, want);
            }
        } else if (!only_issues(planned.error())) {
            fatal(std::format("model {} under {{{}}}: {}\n{}", model.id, cs.activation.to_string(),
                              planned.error().to_string(), shown(model)));
        } else {
            ++refusals;
            for (const dicxx::Issue& issue : planned.error().issues) {
                missing += issue.kind == dicxx::IssueKind::missing_binding ? 1 : 0;
                conflicting += issue.kind == dicxx::IssueKind::conflicting_bindings ? 1 : 0;
                on_an_unset_axis += issue.kind == dicxx::IssueKind::unset_axis ? 1 : 0;
            }
            const std::vector<PlainIssue> reported = reported_issues(model, built, planned.error());
            if (reported != expected) {
                difference = "the planner reports" + described(model, reported) + "\nand the solver finds" +
                             described(model, expected);
            }
        }
        if (!difference.empty()) {
            ++differences;
            if (differences <= shown_differences) {
                error(std::format("model {} under {{{}}}: {}\n{}", model.id, cs.activation.to_string(), difference,
                                  shown(model)));
            }
        }
    }
    note(std::format("{} cases through dicxx::plan: {} plans, {} refusals with {} missing bindings, {} conflicts and "
                     "{} conditions on an unset axis; {} differ from the solver",
                     c.cases.size(), plans, refusals, missing, conflicting, on_an_unset_axis, differences));
    CHECK_EQ(differences, 0);
    // the test must not lose its subject: the corpus has every kind of issue that it can have
    CHECK(plans > 0);
    CHECK(missing > 0);
    CHECK(conflicting > 0);
    CHECK(on_an_unset_axis > 0);
    CHECK_EQ(provider_calls, 0);
}

// The idea of TestVerifyAgainstPlanning on the modules of the corpus: every model is verified for
// its roots and the report is compared with planning under every complete activation.
//
//   - the report has failures exactly if some plan fails, and it is ok only if none fails;
//   - every counterexample is a complete activation, and planning under it reports the issue of
//     the failure;
//   - no binding reported as unused is in any plan;
//   - neither verification nor planning runs a provider.
//
// A key that the module does not bind is declared as provided, as it is an import for the oracle.
// A key that the module binds under some activations only is not: where no binding of it applies
// it is missing, which upstream, for which everything can be imported, does not report.
//
// Not in Gore's test. Planning itself is compared with the solver under every complete activation,
// with the provided keys imported. And, as tests/core/verify_test.cpp has it for random modules:
// the failures of a report are the defects that planning shows somewhere, each once; planning
// fails in the way of a failure under every complete activation that agrees with the partial
// activation of the failure; no binding reported as unused is named in a failure.
TEST(verification_of_the_corpus_agrees_with_planning) {
    const conformance::Corpus& c = corpus();
    int ok = 0;
    int failing = 0;
    int counterexamples = 0;
    int unused = 0;
    int activations = 0;
    int beyond_the_corpus = 0;
    for (std::size_t number = 0; number < c.models.size(); ++number) {
        const conformance::Model& model = c.models[number];
        const Built& built = replayed(number).built;
        const std::vector<std::string> provided_names = unbound_names(model, built);
        std::vector<dicxx::Key> provided;
        dicxx::Verification verification;
        for (const dicxx::Key& root : built.roots) {
            verification = verification.root(root);
        }
        for (const std::string& name : provided_names) {
            provided.push_back(key_named(model, name));
            verification = verification.provided(provided.back());
        }
        const dicxx::Report report = dicxx::verify(built.module, verification);

        // fail ends the test with what does not hold, the report and the model
        auto fail = [&] [[noreturn]] (const std::string& what,
                                      std::source_location where = std::source_location::current()) {
            fatal(std::format("model {}: {}\n{}\n{}", model.id, what, report.to_string(), shown(model)), where);
        };
        if (!report.ran() || report.incomplete) {
            fail("the verification did not finish");
        }

        const conformance::Model full = with_every_choice(model);
        const std::expected<conformance::Translation, std::string> tr = conformance::translate(full);
        if (!tr) {
            fail(tr.error());
        }
        // Planning with the surroundings of the verification: the internal entry again, because no
        // public one takes a list of provided keys.
        const dicxx::detail::Outside outside{&provided, nullptr, nullptr};
        std::vector<Outcome> outcomes;
        std::vector<std::string> shown_defects;
        std::vector<dicxx::Binding> in_plans;
        for (const conformance::Activation& named : conformance::activations(full, false)) {
            ++activations;
            beyond_the_corpus += in_the_corpus(model, named) ? 0 : 1;
            Outcome& outcome = outcomes.emplace_back(activation_of(full, named), std::vector<std::string>());
            const solver::Solution sol = solved(full, *tr, solver_activation(full, *tr, named));
            const std::vector<PlainIssue> expected = expected_issues(full, *tr, sol, provided_names);
            const std::expected<dicxx::Plan, dicxx::PlanningError> planned =
                dicxx::detail::make_plan(built.module, outcome.activation, built.roots, outside);
            if (!planned) {
                if (!only_issues(planned.error())) {
                    fail("planning under " + named.to_string() + " was refused: " + planned.error().to_string());
                }
                const std::vector<PlainIssue> reported = reported_issues(model, built, planned.error());
                if (reported != expected) {
                    fail("under " + named.to_string() + " the planner reports" + described(model, reported) +
                         "\nand the solver finds" + described(model, expected));
                }
                for (const PlainIssue& issue : reported) {
                    outcome.defects.push_back(defect_name(model, issue));
                    if (!contains(shown_defects, outcome.defects.back())) {
                        shown_defects.push_back(outcome.defects.back());
                    }
                }
                continue;
            }
            if (!expected.empty()) {
                fail("under " + named.to_string() + " the planner plans and the solver finds" +
                     described(model, expected));
            }
            const std::string got = upstream_view(model, built, *planned);
            const std::string want = conformance::upstream_view(full, *tr, sol);
            if (got != want) {
                fail(std::format("under {} the planner and the solver disagree\n  planner: {}\n  solver:  {}",
                                 named.to_string(), got, want));
            }
            for (const dicxx::Step& step : planned->steps()) {
                if (step.kind == dicxx::StepKind::make) {
                    in_plans.push_back(step.binding.value());
                }
                in_plans.insert(in_plans.end(), step.modifications.begin(), step.modifications.end());
                in_plans.insert(in_plans.end(), step.elements.begin(), step.elements.end());
            }
        }
        const bool fails = !shown_defects.empty();
        if (report.failures.empty() == fails) {
            fail(std::format("{} failures reported, planning {}", report.failures.size(),
                             fails ? "fails somewhere" : "never fails"));
        }
        if (report.ok() && fails) {
            fail("the report is ok and planning fails somewhere");
        }
        ok += report.ok() ? 1 : 0;
        failing += fails ? 1 : 0;

        std::vector<std::string> reported_defects;
        for (const dicxx::VerificationFailure& failure : report.failures) {
            ++counterexamples;
            const std::string defect = defect_name(model, plain(model, built, failure.issue));
            if (contains(reported_defects, defect)) {
                fail("the report has two failures for: " + defect);
            }
            reported_defects.push_back(defect);
            if (failure.regions < 1) {
                fail("a failure without a region: " + defect);
            }
            const dicxx::Activation& example = failure.counterexample;
            auto is_the_example = [&](const Outcome& outcome) {
                return outcome.activation.choices().size() == example.choices().size() &&
                       has_all(outcome.activation, example.choices());
            };
            if (std::ranges::none_of(outcomes, is_the_example)) {
                fail("the counterexample " + example.to_string() + " is not a complete activation");
            }
            const std::expected<dicxx::Plan, dicxx::PlanningError> planned =
                dicxx::detail::make_plan(built.module, example, built.roots, outside);
            if (planned) {
                fail("planning succeeds under the counterexample of\n" + failure.to_string());
            }
            auto is_the_issue = [&](const dicxx::Issue& issue) { return same_issue(issue, failure.issue); };
            if (std::ranges::none_of(planned.error().issues, is_the_issue)) {
                fail("under " + example.to_string() + " planning reports\n" + planned.error().to_string() +
                     "\nand not\n" + failure.to_string());
            }
            if (!has_all(example, failure.under.choices())) {
                fail("the counterexample " + example.to_string() + " does not agree with " + failure.under.to_string());
            }
            for (const Outcome& outcome : outcomes) {
                if (has_all(outcome.activation, failure.under.choices()) && !contains(outcome.defects, defect)) {
                    fail("planning under " + outcome.activation.to_string() + ", which agrees with " +
                         failure.under.to_string() + ", does not show: " + defect);
                }
            }
        }
        std::ranges::sort(reported_defects);
        std::ranges::sort(shown_defects);
        if (reported_defects != shown_defects) {
            fail("the report has failures for\n  " + join(reported_defects, "\n  ") + "\nand planning shows\n  " +
                 join(shown_defects, "\n  "));
        }
        for (const dicxx::Binding& binding : report.unused) {
            ++unused;
            if (!std::ranges::contains(built.bindings, binding)) {
                fail(binding.to_string() + " is reported as unused and is no bind of the model");
            }
            if (std::ranges::contains(in_plans, binding)) {
                fail(binding.to_string() + " is reported as unused and is part of a plan");
            }
            auto names_it = [&](const dicxx::VerificationFailure& failure) {
                return std::ranges::contains(failure.issue.bindings, binding);
            };
            if (std::ranges::any_of(report.failures, names_it)) {
                fail(binding.to_string() + " is reported as unused and is named in a failure");
            }
        }
    }
    const int models = static_cast<int>(c.models.size());
    note(std::format("{} models verified: {} ok, {} fail somewhere, {} counterexamples replayed, {} unused bindings; "
                     "{} complete activations planned, {} of them with a choice that the model does not mention",
                     models, ok, failing, counterexamples, unused, activations, beyond_the_corpus));
    // the test must not lose its subject
    CHECK(ok >= models / 4);
    CHECK(failing >= models / 4);
    CHECK(counterexamples >= models / 4);
    CHECK(unused >= models / 10);
    CHECK(beyond_the_corpus >= activations / 4);
    // neither verification nor planning ran a provider
    CHECK_EQ(provider_calls, 0);
}

// The control of the counts above: they are not zero for want of counting. Producing a plan runs
// the provider of every binding of the plan once, and the components are what the binds of the
// model make: a definition and an element produce the identifier of their bind.
TEST(producing_a_plan_of_the_corpus_runs_its_providers) {
    // the plans that are produced: the first of the corpus that need nothing from outside and have
    // a modification and an element
    constexpr int controls = 3;
    const conformance::Corpus& c = corpus();
    int calls = 0;
    int produced = 0;
    std::size_t visited = 0;
    // the cases of a model follow each other
    std::size_t built_model = c.models.size();
    Built built;
    for (const conformance::Case& cs : c.cases) {
        ++visited;
        const conformance::Model& model = c.models.at(cs.model);
        if (cs.model != built_model) {
            built = build(model, &calls);
            built_model = cs.model;
        }
        const auto planned = dicxx::plan(built.module, activation_of(model, cs.activation), built.roots);
        if (!planned) {
            continue;
        }
        auto modified = [](const dicxx::Step& step) { return !step.modifications.empty(); };
        auto collected = [](const dicxx::Step& step) { return !step.elements.empty(); };
        if (std::ranges::none_of(planned->steps(), modified) || std::ranges::none_of(planned->steps(), collected)) {
            continue;
        }
        const int before = calls;
        const std::expected<dicxx::Locator, dicxx::ProvisioningError> locator = dicxx::Injector().produce(*planned);
        if (!locator) {
            fatal(std::format("model {} under {{{}}}: {}\n{}", model.id, cs.activation.to_string(),
                              locator.error().to_string(), planned->to_string()));
        }
        CHECK_EQ(static_cast<std::size_t>(calls - before), provider_count(*planned));
        for (const dicxx::Step& step : planned->steps()) {
            if (step.kind == dicxx::StepKind::make) {
                CHECK_EQ(locator->get<std::string>(step.key.name), bind_of(model, built, step.binding.value()).id);
            } else if (step.kind == dicxx::StepKind::set) {
                std::vector<std::string> made;
                for (const std::string& element : locator->get<dicxx::Set<std::string>>(step.key.name)) {
                    made.push_back(element);
                }
                std::vector<std::string> expected;
                for (const dicxx::Binding& element : step.elements) {
                    expected.push_back(bind_of(model, built, element).id);
                }
                CHECK(made == expected);
            }
        }
        if (++produced == controls) {
            break;
        }
    }
    note(std::format("{} plans produced, from the first {} cases; their providers ran {} times", produced, visited,
                     calls));
    CHECK_EQ(produced, controls);
    CHECK(calls > 0);
}
