// Plan: the decision how to construct the roots of a module under an activation, and the defects
// that prevent such a decision.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "dicxx/axis.hpp"
#include "dicxx/binding.hpp"
#include "dicxx/detail/index_map.hpp"
#include "dicxx/detail/rc.hpp"
#include "dicxx/key.hpp"
#include "dicxx/module.hpp"

namespace dicxx {

// IssueKind classifies what is wrong with a dependency graph.
enum class IssueKind : std::uint8_t {
    // missing_binding: a component is needed and no binding of its key applies.
    missing_binding = 1,
    // conflicting_bindings: several bindings of a key apply and none of them is more specific than
    // all the others, or the activation leaves open the axis that would decide between them.
    conflicting_bindings,
    // unset_axis: a set element or a modification is conditional on an axis for which the
    // activation has no choice, so it is not known whether it takes part.
    unset_axis,
    // modification_without_binding: modifications apply to a key that no binding makes.
    modification_without_binding,
    // dependency_cycle: components depend on each other in a circle.
    dependency_cycle,
};

constexpr std::string_view to_string(IssueKind kind) {
    switch (kind) {
    case IssueKind::missing_binding:
        return "missing binding";
    case IssueKind::conflicting_bindings:
        return "conflicting bindings";
    case IssueKind::unset_axis:
        return "condition on an unset axis";
    case IssueKind::modification_without_binding:
        return "modification without a binding";
    case IssueKind::dependency_cycle:
        return "dependency cycle";
    }
    return "issue";
}

namespace detail {

constexpr std::string describe_keys(const std::vector<Key>& keys, std::string_view separator) {
    std::vector<std::string> parts;
    parts.reserve(keys.size());
    for (const Key& k : keys) {
        parts.push_back(k.to_string());
    }
    return join(parts, separator);
}

}  // namespace detail

// Issue is one defect of a dependency graph, found by planning or by verification.
struct Issue {
    IssueKind kind = IssueKind::missing_binding;
    // key is the key at fault.
    Key key;
    // path leads from a root to key: every key depends on the next.
    std::vector<Key> path;
    // bindings are the bindings concerned: the candidates in conflict, the element or the
    // modification on an unset axis, the modifications without a binding, the bindings that form a
    // cycle, or, for a missing binding, the bindings that need the key.
    std::vector<Binding> bindings;
    // axis names the unset axis of an unset_axis issue.
    std::string axis;
    // cycle lists the keys of a dependency_cycle: every key depends on the next and the last on
    // the first.
    std::vector<Key> cycle;

    // to_string renders the issue over several lines.
    constexpr std::string to_string() const {
        std::string out = detail::text(dicxx::to_string(kind)) + ": " + key.to_string();
        if (path.size() > 1) {
            out += "\n    path: " + detail::describe_keys(path, " -> ");
        }
        std::string label;
        switch (kind) {
        case IssueKind::missing_binding:
            label = "needed by";
            break;
        case IssueKind::conflicting_bindings:
            label = "candidates";
            break;
        case IssueKind::unset_axis:
            out += "\n    axis without a choice: " + axis;
            label = "conditional";
            break;
        case IssueKind::modification_without_binding:
            label = "modifications";
            break;
        case IssueKind::dependency_cycle:
            out += "\n    cycle: " + detail::describe_keys(cycle, " -> ") + " -> " + (cycle.empty() ? std::string() : cycle[0].to_string());
            label = "bindings";
            break;
        }
        if (!bindings.empty()) {
            out += "\n    " + label + ":";
            for (const Binding& b : bindings) {
                out += "\n        " + b.to_string();
            }
        }
        return out;
    }
};

// PlanningError reports why no plan could be made for a module under an activation. Exactly one of
// its three lists is filled: mistakes in the definitions of the module, which are reported for the
// whole module; what is wrong with the activation; or the defects of the dependency graph, every
// one that was found, each with the path from a root to the key at fault.
struct PlanningError {
    Activation activation;
    std::vector<Key> roots;
    std::vector<DefinitionError> definition_errors;
    std::vector<std::string> activation_errors;
    std::vector<Issue> issues;

    constexpr std::string to_string() const {
        std::string out;
        if (!definition_errors.empty()) {
            out = "the module has definition errors:";
            for (const DefinitionError& e : definition_errors) {
                out += "\n    " + e.to_string();
            }
            return out;
        }
        if (!activation_errors.empty()) {
            return "invalid activation " + activation.to_string() + ": " + detail::join(activation_errors, "; ");
        }
        out = "planning failed under the activation " + activation.to_string() + ": " + detail::decimal(issues.size()) +
              (issues.size() == 1 ? " issue" : " issues");
        for (const Issue& issue : issues) {
            out += "\n\n" + issue.to_string();
        }
        return out;
    }
};

// StepKind tells what a step of a plan does.
enum class StepKind : std::uint8_t {
    // make runs the provider of the selected binding and then the modifications.
    make,
    // set runs the providers of the elements and collects their results.
    set,
    // import takes the component from outside the plan: from the parent locator, or, in the plan
    // of a subcontext, from the locator that holds the subcontext.
    import,
    // local stands for a local dependency of a subcontext: the caller of a run supplies it.
    local,
};

constexpr std::string_view to_string(StepKind kind) {
    switch (kind) {
    case StepKind::make:
        return "make";
    case StepKind::set:
        return "set";
    case StepKind::import:
        return "import";
    case StepKind::local:
        return "local";
    }
    return "step";
}

struct Step;

namespace detail {
struct PlanData;
}

// Plan is the decision how to construct the roots of a module under an activation: which binding
// makes every component that is needed, and in which order.
//
// A plan is immutable and independent of the injector that made it. It can be inspected, rendered
// and executed any number of times; every execution creates its own components. Copies of a Plan
// share one decision.
class Plan {
  public:
    // The default Plan has no steps.
    constexpr Plan();
    constexpr Plan(Activation activation, std::vector<Key> roots, std::vector<Step> steps);

    // activation returns the activation the plan was made under.
    constexpr const Activation& activation() const noexcept;
    // roots returns the keys the plan was made for.
    constexpr const std::vector<Key>& roots() const noexcept;
    // steps returns the operations of the plan in the order of their execution: every step comes
    // after the steps it depends on, and among the steps that could come next, the one whose
    // binding the module defines first is taken.
    constexpr const std::vector<Step>& steps() const noexcept;
    // step returns the operation that makes the component of a key, or nullptr.
    constexpr const Step* step(const Key& key) const;
    // position returns the place of the step of a key among the steps, or -1.
    constexpr std::int32_t position(const Key& key) const;
    // imports returns the keys the plan takes from outside.
    constexpr std::vector<Key> imports() const;

    // to_string renders the plan, one step per line, with modifications, elements and the plans of
    // subcontexts indented.
    constexpr std::string to_string() const;
    // dot renders the dependency graph of the plan in the Graphviz language: a node per step and
    // an edge from every step to each step it depends on.
    constexpr std::string dot() const;

  private:
    constexpr void render(std::string& out, const std::string& line_start) const;

    detail::Rc<detail::PlanData> data_;
};

// Step is one operation of a Plan: it makes the component of one key.
struct Step {
    Key key;
    StepKind kind = StepKind::make;
    // binding is the binding that makes the component, for a make step, or the declaration of the
    // set, for a set step.
    std::optional<Binding> binding;
    // modifications are applied to the component in this order; make steps only.
    std::vector<Binding> modifications;
    // elements make the elements of the set, in the order of the set; set steps only.
    std::vector<Binding> elements;
    // dependencies are the keys the step needs. Their steps come earlier in the plan. For the step
    // of a subcontext they are what its runs take from this plan.
    std::vector<Key> dependencies;
    // subplan is the plan of one run of the subcontext that the step makes. Its roots are what a
    // run needs in the end; its import steps are taken from this plan and its local steps from the
    // caller of the run.
    std::optional<Plan> subplan;
};

namespace detail {

struct PlanData final : Counted {
    Activation activation;
    std::vector<Key> roots;
    std::vector<Step> steps;
    IndexMap<Key, KeyHash> index;

    constexpr PlanData(Activation a, std::vector<Key> r, std::vector<Step> s)
        : activation(std::move(a)), roots(std::move(r)), steps(std::move(s)) {
        for (const Step& step : steps) {
            index.insert(step.key);
        }
    }
};

}  // namespace detail

constexpr Plan::Plan() : data_(detail::Rc<detail::PlanData>::make(Activation(), std::vector<Key>(), std::vector<Step>())) {}

constexpr Plan::Plan(Activation activation, std::vector<Key> roots, std::vector<Step> steps)
    : data_(detail::Rc<detail::PlanData>::make(std::move(activation), std::move(roots), std::move(steps))) {}

constexpr const Activation& Plan::activation() const noexcept { return data_->activation; }
constexpr const std::vector<Key>& Plan::roots() const noexcept { return data_->roots; }
constexpr const std::vector<Step>& Plan::steps() const noexcept { return data_->steps; }

constexpr std::int32_t Plan::position(const Key& key) const { return data_->index.find(key); }

constexpr const Step* Plan::step(const Key& key) const {
    const std::int32_t at = position(key);
    return at < 0 ? nullptr : &data_->steps[static_cast<std::size_t>(at)];
}

constexpr std::vector<Key> Plan::imports() const {
    std::vector<Key> out;
    for (const Step& s : data_->steps) {
        if (s.kind == StepKind::import) {
            out.push_back(s.key);
        }
    }
    return out;
}

constexpr void Plan::render(std::string& out, const std::string& line_start) const {
    for (const Step& s : data_->steps) {
        switch (s.kind) {
        case StepKind::import:
        case StepKind::local:
            out += line_start + detail::text(dicxx::to_string(s.kind)) + " " + s.key.to_string();
            break;
        case StepKind::set:
            out += line_start + "set " + s.key.to_string();
            for (const Binding& e : s.elements) {
                out += line_start + "  + " + e.describe_body();
            }
            break;
        case StepKind::make:
            out += line_start + "make " + s.key.to_string() + " := " + s.binding->describe_body();
            if (s.subplan.has_value()) {
                out += line_start + "  each run, for " + detail::describe_keys(s.subplan->roots(), ", ") + ":";
                s.subplan->render(out, line_start + "    ");
            }
            for (const Binding& m : s.modifications) {
                out += line_start + "  modify by " + m.describe_body();
            }
            break;
        }
    }
}

constexpr std::string Plan::to_string() const {
    std::string out = "plan for " + detail::describe_keys(data_->roots, ", ") + " under the activation " +
                      data_->activation.to_string();
    render(out, "\n  ");
    return out;
}

constexpr std::string Plan::dot() const {
    auto escaped = [](const std::string& label) {
        std::string out;
        for (char c : label) {
            if (c == '"') {
                out += '\\';
            }
            out += c;
        }
        return out;
    };
    std::string out = "digraph plan {\n  rankdir=LR;\n  node [shape=box, fontname=\"monospace\"];\n";
    for (std::size_t i = 0; i < data_->steps.size(); ++i) {
        const Step& s = data_->steps[i];
        std::string label = s.key.to_string();
        switch (s.kind) {
        case StepKind::import:
            label += "\\n(imported)";
            break;
        case StepKind::local:
            label += "\\n(local)";
            break;
        case StepKind::set:
            label += "\\n(" + detail::decimal(s.elements.size()) + " elements)";
            break;
        case StepKind::make:
            label += "\\n" + detail::text(s.binding->provider().name());
            if (!s.binding->tags().empty()) {
                label += "\\n{" + detail::describe_choices(s.binding->tags()) + "}";
            }
            break;
        }
        bool is_root = false;
        for (const Key& root : data_->roots) {
            is_root = is_root || root == s.key;
        }
        std::string attributes;
        if (is_root) {
            attributes = ", style=bold";
        } else if (s.kind == StepKind::import) {
            attributes = ", style=dashed";
        }
        out += "  n" + detail::decimal(i) + " [label=\"" + escaped(label) + "\"" + attributes + "];\n";
    }
    for (std::size_t i = 0; i < data_->steps.size(); ++i) {
        for (const Key& d : data_->steps[i].dependencies) {
            out += "  n" + detail::decimal(i) + " -> n" + detail::decimal(position(d)) + ";\n";
        }
    }
    out += "}\n";
    return out;
}

}  // namespace dicxx
