// The planner: a module is translated into a problem of dicxx::solver, the solver decides, and the
// answer is translated back into a Plan or into the issues that prevent one.
//
// A port of planner.go of Gore (github.com/7mind/gore, MIT licence) at revision 742f5dd. All of
// it is constexpr: a plan can be made, and a module verified, during constant evaluation.
#pragma once

#include <algorithm>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "dicxx/axis.hpp"
#include "dicxx/binding.hpp"
#include "dicxx/detail/index_map.hpp"
#include "dicxx/key.hpp"
#include "dicxx/module.hpp"
#include "dicxx/plan.hpp"
#include "dicxx/solver/solve.hpp"

namespace dicxx {

// roots lists the unnamed keys of the given types.
template <component_type... Ts> constexpr std::vector<Key> roots() { return {key_of<Ts>()...}; }

namespace detail {

// ScopedKey is a key in a scope: scope 0 is the module itself, every binding of a subcontext opens
// a scope for the module of that subcontext.
struct ScopedKey {
    std::int32_t scope = 0;
    Key key;
    constexpr bool operator==(const ScopedKey&) const = default;
};

struct ScopedKeyHash {
    constexpr std::uint64_t operator()(const ScopedKey& k) const noexcept {
        constexpr std::uint64_t mix = 0x9E3779B97F4A7C15ULL;
        return (k.key.hash() ^ static_cast<std::uint64_t>(k.scope)) * mix;
    }
};

struct Scope {
    // parent is the scope in which the subcontext is bound; none for the module itself
    solver::Index parent = solver::none;
    // own is the key of the subcontext, which is available inside it
    Key own;
    // locals are the keys that the caller of a run supplies
    std::vector<Key> locals;
    // roots are what a run of the subcontext needs in the end
    std::vector<Key> roots;
    // keys lists the keys of the scope
    std::vector<solver::Index> keys;

    constexpr bool is_local(const Key& key) const { return std::ranges::find(locals, key) != locals.end(); }
};

// Outside tells which keys the surroundings of a module provide: those listed, and those that a
// parent locator has. The locator is asked through a function, at run time only.
struct Outside {
    const std::vector<Key>* listed = nullptr;
    bool (*has)(const void* locator, const Key& key) = nullptr;
    const void* locator = nullptr;

    constexpr bool provides(const Key& key) const {
        if (listed != nullptr && std::ranges::find(*listed, key) != listed->end()) {
            return true;
        }
        return has != nullptr && has(locator, key);
    }
};

// unique_keys returns the keys without repetitions, in the order of their first occurrence.
constexpr std::vector<Key> unique_keys(const std::vector<Key>& keys) {
    IndexMap<Key, KeyHash> seen;
    for (const Key& k : keys) {
        seen.insert(k);
    }
    return seen.keys();
}

// CompiledModule is a module translated into a problem of the solver, with what is needed to
// translate the answer back.
class CompiledModule {
  public:
    // compile translates a module without definition errors.
    //
    // The module of a subcontext becomes a scope of its own inside the same problem. A key of such
    // a scope that nothing binds there falls back to the same key of the enclosing scope; the
    // local dependencies and the subcontext itself are available without a binding. That is all
    // it takes for planning and verification to cover subcontexts.
    constexpr CompiledModule(const Module& module, const std::vector<Key>& roots, const AxisSpace& space, const Outside& outside)
        : axes_(space.axes()) {
        solver::Problem p;
        for (const Choice& axis : axes_) {
            p.axes.push_back(static_cast<solver::Index>(axis.choice_names().size()));
        }
        scopes_.push_back(Scope{});
        add(p, 0, module);
        for (const Key& root : roots) {
            p.roots.push_back(key(0, root));
        }
        // a fallback may add a key to the enclosing scope, so the keys grow while they are visited
        for (std::size_t i = 0; i < keys_.size(); ++i) {
            const ScopedKey scoped = keys_[static_cast<std::int32_t>(i)];
            bool available = false;
            solver::Index fallback = solver::none;
            if (scoped.scope == 0) {
                available = outside.provides(scoped.key);
            } else {
                const Scope& scope = scopes_[static_cast<std::size_t>(scoped.scope)];
                if (scope.is_local(scoped.key) || scoped.key == scope.own) {
                    available = true;
                } else {
                    const solver::Index parent = scope.parent;
                    fallback = key(parent, scoped.key);
                }
            }
            p.is_set.push_back(i < is_set_.size() && is_set_[i]);
            p.provided.push_back(available);
            p.fallback.push_back(fallback);
            if (i >= first_.size()) {
                first_.push_back(unbound_position);
            }
        }
        p.keys = static_cast<solver::Index>(keys_.size());
        // the module passed validation, so a refusal here is a defect of the translation above
        compiled_ = solver::compile(std::move(p)).value();
    }

    constexpr const solver::Compiled& compiled() const noexcept { return compiled_; }
    constexpr std::size_t key_count() const noexcept { return keys_.size(); }
    constexpr const ScopedKey& scoped_key(solver::Index index) const { return keys_[index]; }
    constexpr const Key& key_at(solver::Index index) const { return keys_[index].key; }
    constexpr const std::vector<Scope>& scopes() const noexcept { return scopes_; }
    constexpr const Binding& binding(solver::Index index) const { return bindings_[static_cast<std::size_t>(index)]; }
    constexpr const std::vector<Binding>& bindings() const noexcept { return bindings_; }
    constexpr const std::vector<Choice>& axes() const noexcept { return axes_; }

    // activation translates an activation that passed check_choices and whose axes are in the
    // space the module was compiled with.
    constexpr solver::Activation activation(const Activation& a) const {
        solver::Activation out(axes_.size(), solver::unset);
        for (const solver::Point& point : points(a.choices())) {
            out[static_cast<std::size_t>(point.axis)] = point.choice;
        }
        return out;
    }

    // points translates a valid conjunction of choices whose axes are in the space.
    constexpr std::vector<solver::Point> points(const std::vector<Choice>& choices) const {
        std::vector<solver::Point> out;
        out.reserve(choices.size());
        for (const Choice& c : choices) {
            out.push_back(solver::Point{axis_index(c.axis()), c.index()});
        }
        return out;
    }

    // activation_of translates an activation of the solver back; axes without a choice are left
    // out.
    constexpr Activation activation_of(const solver::Activation& a) const {
        std::vector<Choice> choices;
        for (std::size_t axis = 0; axis < a.size(); ++axis) {
            if (a[axis] != solver::unset) {
                choices.push_back(axes_[axis].with_index(a[axis]));
            }
        }
        return Activation(std::move(choices));
    }

    constexpr std::vector<Key> keys_of(const std::vector<solver::Index>& indices) const {
        std::vector<Key> out;
        out.reserve(indices.size());
        for (solver::Index k : indices) {
            out.push_back(key_at(k));
        }
        return out;
    }

    // path_of translates a path through the scopes. Where a key of a subcontext falls back to the
    // same key of the enclosing module, the key is named once.
    constexpr std::vector<Key> path_of(const std::vector<solver::Index>& indices) const {
        std::vector<Key> out;
        for (solver::Index k : indices) {
            const Key& key = key_at(k);
            if (out.empty() || out.back() != key) {
                out.push_back(key);
            }
        }
        return out;
    }

    // issue translates one failure of a solution.
    constexpr Issue issue(const solver::Solution& solution, const solver::Issue& found) const {
        const solver::Problem& p = compiled_.problem();
        Issue out;
        out.key = key_at(found.key);
        out.path = path_of(solution.path(found.key));
        for (solver::Index b : found.bindings) {
            out.bindings.push_back(binding(b));
        }
        // the bindings of a key that ask for another key
        auto asking = [&](solver::Index key, solver::Index dep) {
            for (solver::Index b : selected(solution, key)) {
                const std::vector<solver::Index>& deps = p.bindings[static_cast<std::size_t>(b)].deps;
                if (std::ranges::find(deps, dep) != deps.end()) {
                    out.bindings.push_back(binding(b));
                }
            }
        };
        switch (found.kind) {
        case solver::IssueKind::missing: {
            out.kind = IssueKind::missing_binding;
            // who asks for it: past the keys of subcontexts that only pass the question on
            solver::Index child = found.key;
            solver::Index parent = solution.parent[static_cast<std::size_t>(found.key)];
            while (parent != solver::none && solution.status[static_cast<std::size_t>(parent)] == solver::Status::delegated) {
                child = parent;
                parent = solution.parent[static_cast<std::size_t>(parent)];
            }
            if (parent != solver::none) {
                asking(parent, child);
            }
            break;
        }
        case solver::IssueKind::conflict:
            out.kind = IssueKind::conflicting_bindings;
            break;
        case solver::IssueKind::undetermined_element:
        case solver::IssueKind::undetermined_mutator:
            out.kind = IssueKind::unset_axis;
            out.axis = text(axes_[static_cast<std::size_t>(found.axis)].axis_name());
            break;
        case solver::IssueKind::mutator_without_definition:
            out.kind = IssueKind::modification_without_binding;
            break;
        case solver::IssueKind::cycle:
            out.kind = IssueKind::dependency_cycle;
            out.cycle = path_of(found.cycle);
            for (std::size_t i = 0; i < found.cycle.size(); ++i) {
                asking(found.cycle[i], found.cycle[(i + 1) % found.cycle.size()]);
            }
            break;
        }
        return out;
    }

    constexpr std::vector<Issue> issues(const solver::Solution& solution) const {
        std::vector<Issue> out;
        out.reserve(solution.issues.size());
        for (const solver::Issue& found : solution.issues) {
            out.push_back(issue(solution, found));
        }
        return out;
    }

    // plan builds the plan of a successful solution.
    constexpr Plan plan(const Activation& activation, const std::vector<Key>& roots, const solver::Solution& solution) const {
        return scope_plan(0, activation, roots, solution);
    }

    // selected lists the bindings that a solution uses for a key: its definition, its
    // modifications and its elements.
    static constexpr std::vector<solver::Index> selected(const solver::Solution& solution, solver::Index key) {
        const std::size_t k = static_cast<std::size_t>(key);
        std::vector<solver::Index> out;
        if (solution.def[k] != solver::none) {
            out.push_back(solution.def[k]);
        }
        out.insert(out.end(), solution.mutators[k].begin(), solution.mutators[k].end());
        out.insert(out.end(), solution.members[k].begin(), solution.members[k].end());
        return out;
    }

  private:
    // unbound_position is the position of the first binding of a key that has none.
    static constexpr int unbound_position = std::numeric_limits<int>::max();

    constexpr solver::Index key(solver::Index scope, const Key& key) {
        const auto [index, is_new] = keys_.insert(ScopedKey{scope, key});
        if (is_new) {
            scopes_[static_cast<std::size_t>(scope)].keys.push_back(index);
        }
        return index;
    }

    constexpr solver::Index axis_index(TypeId axis) const {
        for (std::size_t i = 0; i < axes_.size(); ++i) {
            if (axes_[i].axis() == axis) {
                return static_cast<solver::Index>(i);
            }
        }
        return solver::none;
    }

    constexpr void mark_set(solver::Index key) {
        if (is_set_.size() <= static_cast<std::size_t>(key)) {
            is_set_.resize(static_cast<std::size_t>(key) + 1, false);
        }
        is_set_[static_cast<std::size_t>(key)] = true;
    }

    constexpr void add(solver::Problem& p, solver::Index scope, const Module& module) {
        const std::vector<Binding>& bindings = module.bindings();
        for (std::size_t position = 0; position < bindings.size(); ++position) {
            const Binding& b = bindings[position];
            const solver::Index k = key(scope, b.key());
            if (first_.size() <= static_cast<std::size_t>(k)) {
                first_.resize(static_cast<std::size_t>(k) + 1, unbound_position);
            }
            if (first_[static_cast<std::size_t>(k)] == unbound_position) {
                first_[static_cast<std::size_t>(k)] = static_cast<int>(position);
            }
            solver::Binding sb;
            sb.key = k;
            switch (b.kind()) {
            case BindingKind::set:
                mark_set(k);
                if (declarations_.size() <= static_cast<std::size_t>(k)) {
                    declarations_.resize(static_cast<std::size_t>(k) + 1);
                }
                if (!declarations_[static_cast<std::size_t>(k)].has_value()) {
                    declarations_[static_cast<std::size_t>(k)] = b;
                }
                continue;
            case BindingKind::element:
                mark_set(k);
                sb.kind = solver::Kind::element;
                break;
            case BindingKind::modify:
                sb.kind = solver::Kind::mutate;
                break;
            case BindingKind::make:
                sb.kind = solver::Kind::define;
                break;
            }
            sb.tags = points(b.tags());
            solver::Index opens = solver::none;
            const SubcontextData* sub = subcontext_of(b);
            if (sub != nullptr) {
                // the subcontext needs what its runs need
                opens = static_cast<solver::Index>(scopes_.size());
                Scope nested;
                nested.parent = scope;
                nested.own = b.key();
                nested.locals = sub->locals;
                nested.roots = sub->roots();
                scopes_.push_back(std::move(nested));
                for (const Key& root : sub->roots()) {
                    sb.deps.push_back(key(opens, root));
                }
            } else {
                for (const Key& dep : b.provider().dependencies()) {
                    // a modification receives the component it modifies; that is not a dependency
                    if (b.kind() == BindingKind::modify && dep == b.key()) {
                        continue;
                    }
                    sb.deps.push_back(key(scope, dep));
                }
            }
            p.bindings.push_back(std::move(sb));
            bindings_.push_back(b);
            position_.push_back(static_cast<int>(position));
            opens_.push_back(opens);
            if (sub != nullptr) {
                add(p, opens, sub->module);
            }
        }
    }

    // order lists the reached keys among the given ones of a successful solution so that every key
    // comes after its dependencies. Among the keys that could come next, the one that the module
    // defines first is taken; what comes from outside precedes everything.
    template <class Deps>
    constexpr std::vector<solver::Index> order(const std::vector<solver::Index>& keys, const solver::Solution& solution,
                                               Deps&& deps) const {
        const std::size_t n = keys_.size();
        std::vector<int> waiting(n, 0);                        // dependencies not yet listed
        std::vector<std::vector<solver::Index>> dependents(n);  // reverse edges
        std::vector<int> priority(n, 0);
        // the key of the lowest priority, then of the lowest index, is taken first
        auto later = [&](solver::Index a, solver::Index b) {
            const int pa = priority[static_cast<std::size_t>(a)];
            const int pb = priority[static_cast<std::size_t>(b)];
            return pa != pb ? pa > pb : a > b;
        };
        std::vector<solver::Index> ready;
        for (solver::Index k : keys) {
            const std::size_t ki = static_cast<std::size_t>(k);
            if (solution.status[ki] == solver::Status::unreached) {
                continue;
            }
            priority[ki] = -1;
            if (solution.status[ki] == solver::Status::bound) {
                priority[ki] = first_[ki];
                if (solution.def[ki] != solver::none) {
                    priority[ki] = position_[static_cast<std::size_t>(solution.def[ki])];
                }
            }
            const std::vector<solver::Index> needed = deps(k);
            waiting[ki] = static_cast<int>(needed.size());
            for (solver::Index d : needed) {
                dependents[static_cast<std::size_t>(d)].push_back(k);
            }
            if (needed.empty()) {
                ready.push_back(k);
            }
        }
        std::ranges::make_heap(ready, later);
        std::vector<solver::Index> out;
        while (!ready.empty()) {
            std::ranges::pop_heap(ready, later);
            const solver::Index k = ready.back();
            ready.pop_back();
            out.push_back(k);
            for (solver::Index d : dependents[static_cast<std::size_t>(k)]) {
                if (--waiting[static_cast<std::size_t>(d)] == 0) {
                    ready.push_back(d);
                    std::ranges::push_heap(ready, later);
                }
            }
        }
        return out;
    }

    // scope_plan builds the plan of one scope: of the module itself, or of the runs of a
    // subcontext.
    constexpr Plan scope_plan(solver::Index scope, const Activation& activation, const std::vector<Key>& roots,
                              const solver::Solution& solution) const {
        const solver::Problem& p = compiled_.problem();
        // the dependencies of a key of the scope, as far as they are keys of the scope
        auto deps = [&](solver::Index key) {
            std::vector<solver::Index> out;
            auto add_dep = [&](solver::Index d) {
                if (keys_[d].scope == scope && std::ranges::find(out, d) == out.end()) {
                    out.push_back(d);
                }
            };
            for (solver::Index b : selected(solution, key)) {
                const solver::Index nested = opens_[static_cast<std::size_t>(b)];
                if (nested != solver::none) {
                    // a subcontext needs, in this scope, what its runs take from it
                    for (solver::Index k : scopes_[static_cast<std::size_t>(nested)].keys) {
                        if (solution.status[static_cast<std::size_t>(k)] == solver::Status::delegated) {
                            add_dep(p.fallback[static_cast<std::size_t>(k)]);
                        }
                    }
                    continue;
                }
                for (solver::Index d : p.bindings[static_cast<std::size_t>(b)].deps) {
                    add_dep(d);
                }
            }
            return out;
        };
        const Scope& this_scope = scopes_[static_cast<std::size_t>(scope)];
        std::vector<Step> steps;
        for (solver::Index k : order(this_scope.keys, solution, deps)) {
            const std::size_t ki = static_cast<std::size_t>(k);
            Step step;
            step.key = key_at(k);
            step.dependencies = keys_of(deps(k));
            const solver::Status status = solution.status[ki];
            if (status == solver::Status::imported && this_scope.is_local(step.key)) {
                step.kind = StepKind::local;
            } else if (status == solver::Status::imported || status == solver::Status::delegated) {
                step.kind = StepKind::import;
            } else if (p.is_set[ki]) {
                step.kind = StepKind::set;
                if (ki < declarations_.size()) {
                    step.binding = declarations_[ki];
                }
                for (solver::Index e : solution.members[ki]) {
                    step.elements.push_back(binding(e));
                }
            } else {
                step.kind = StepKind::make;
                const solver::Index def = solution.def[ki];
                step.binding = binding(def);
                for (solver::Index m : solution.mutators[ki]) {
                    step.modifications.push_back(binding(m));
                }
                const solver::Index nested = opens_[static_cast<std::size_t>(def)];
                if (nested != solver::none) {
                    step.subplan = scope_plan(nested, activation, scopes_[static_cast<std::size_t>(nested)].roots, solution);
                }
            }
            steps.push_back(std::move(step));
        }
        return Plan(activation, roots, std::move(steps));
    }

    IndexMap<ScopedKey, ScopedKeyHash> keys_;
    std::vector<Scope> scopes_;
    // one choice of every axis, by the first occurrence of the axis
    std::vector<Choice> axes_;
    // bindings_ maps a binding of the problem to the binding of a module; position_ is its place
    // in that module; opens_ is the scope that the binding of a subcontext opens, or none
    std::vector<Binding> bindings_;
    std::vector<int> position_;
    std::vector<solver::Index> opens_;
    // first_ is the position of the first binding of a key in its module
    std::vector<int> first_;
    std::vector<bool> is_set_;
    // declarations_ holds the first declaration of every set key
    std::vector<std::optional<Binding>> declarations_;
    solver::Compiled compiled_;
};

// make_plan is planning without an injector: the definition errors of the module, the check of the
// activation, the translation, the solver, and the translation back.
constexpr std::expected<Plan, PlanningError> make_plan(const Module& module, const Activation& activation,
                                                       const std::vector<Key>& roots, const Outside& outside) {
    PlanningError error;
    error.activation = activation;
    error.roots = unique_keys(roots);
    AxisSpace space;
    error.definition_errors = module.definition_errors(space);
    space.add(activation.choices(), Key(), std::source_location());
    error.definition_errors.insert(error.definition_errors.end(), space.errors().begin(), space.errors().end());
    if (!error.definition_errors.empty()) {
        return std::unexpected(std::move(error));
    }
    error.activation_errors = check_choices(activation.choices());
    if (!error.activation_errors.empty()) {
        return std::unexpected(std::move(error));
    }
    const CompiledModule compiled(module, error.roots, space, outside);
    // the activation passed the checks above, so the solver accepts it
    const solver::Solution solution = solver::solve(compiled.compiled(), compiled.activation(activation)).value();
    if (!solution.ok()) {
        error.issues = compiled.issues(solution);
        return std::unexpected(std::move(error));
    }
    return compiled.plan(activation, error.roots, solution);
}

}  // namespace detail

// plan decides which bindings of the module construct the roots under the activation, and in which
// order. It runs no constructor: a plan is computed from the declared dependencies alone.
//
// Only what the roots need takes part. A binding that nothing reaches is not part of the plan and
// cannot make planning fail, with one exception: mistakes in definitions, which Module::validate
// reports, are returned for the whole module.
//
// The activation may leave axes open. Planning then succeeds as long as no decision depends on an
// open axis; see docs/activation-semantics.md. The roots are a set: a key that is given several
// times is one root.
//
// This form knows no surroundings: every key must be bound by the module. Injector::plan also
// takes what a parent locator has.
constexpr std::expected<Plan, PlanningError> plan(const Module& module, const Activation& activation,
                                                  const std::vector<Key>& roots) {
    return detail::make_plan(module, activation, roots, detail::Outside{});
}

}  // namespace dicxx
