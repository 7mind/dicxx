// Planning on the abstract problem: which binding every reached key gets under one activation.
//
// A port of internal/solver/solve.go of Gore (github.com/7mind/gore, MIT licence) at revision
// 742f5dd. The walk from the roots is iterative here, so that neither the depth of a dependency
// chain nor the evaluation depth of a compiler bounds the size of a problem.
#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/solver/problem.hpp"

namespace dicxx::solver {

// Status of a key in a Solution.
enum class Status : std::uint8_t {
    // unreached: no selected binding leads to the key from the roots.
    unreached,
    // bound: a definition was selected, or the key is a set.
    bound,
    // imported: nothing binds the key here and the outside provides it.
    imported,
    // delegated: nothing binds the key here and its fallback key stands in.
    delegated,
    // failed: an issue was recorded for the key; its dependencies were not followed.
    failed,
};

// IssueKind classifies a planning failure.
enum class IssueKind : std::uint8_t {
    // missing: a reached key has no selectable binding, is not provided and has no fallback.
    missing = 1,
    // conflict: several bindings remain and none is satisfied and strictly more specific than all others.
    conflict,
    // undetermined_element: a set element is tagged on an axis that has no choice.
    undetermined_element,
    // undetermined_mutator: a mutator is tagged on an axis that has no choice.
    undetermined_mutator,
    // mutator_without_definition: mutators apply to a key that has no selected definition.
    mutator_without_definition,
    // cycle: the selected bindings depend on each other in a circle.
    cycle,
};

constexpr std::string_view to_string(IssueKind kind) {
    switch (kind) {
    case IssueKind::missing:
        return "missing binding";
    case IssueKind::conflict:
        return "conflicting bindings";
    case IssueKind::undetermined_element:
        return "set element on an unset axis";
    case IssueKind::undetermined_mutator:
        return "mutator on an unset axis";
    case IssueKind::mutator_without_definition:
        return "mutator without a definition";
    case IssueKind::cycle:
        return "dependency cycle";
    }
    return "unknown issue";
}

// Issue is one planning failure.
struct Issue {
    IssueKind kind = IssueKind::missing;
    Index key = none;
    // bindings are the candidates in conflict, the undetermined element or mutator, or the
    // mutators that lack a definition.
    std::vector<Index> bindings;
    // axis is the unset axis of an undetermined element or mutator, otherwise none.
    Index axis = none;
    // cycle lists the keys of a cycle; each depends on the next and the last on the first.
    std::vector<Index> cycle;

    constexpr bool operator==(const Issue&) const = default;
};

// Solution is the outcome of planning under one activation. Per-key vectors have length `keys`.
struct Solution {
    std::vector<Status> status;
    // def is the selected define binding of a key, or none.
    std::vector<Index> def;
    // mutators are the applied mutators of a key in declaration order.
    std::vector<std::vector<Index>> mutators;
    // members are the active elements of a set key in declaration order.
    std::vector<std::vector<Index>> members;
    // order lists the reached keys that did not fail, every key after its dependencies.
    // It is meaningful only when there are no issues.
    std::vector<Index> order;
    // parent is the key through which a key was first reached, none for a root.
    std::vector<Index> parent;
    // undetermined lists definitions that were selected as sole candidates while one of their
    // axes was unset. Completing the activation can remove them, never replace them.
    std::vector<Index> undetermined;
    std::vector<Issue> issues;

    // ok reports whether planning succeeded.
    constexpr bool ok() const { return issues.empty(); }

    // path returns the keys from a root down to key, following first-reach parents.
    constexpr std::vector<Index> path(Index key) const {
        std::vector<Index> reversed;
        for (Index k = key; k != none; k = parent[static_cast<std::size_t>(k)]) {
            reversed.push_back(k);
            if (reversed.size() > parent.size()) {  // a corrupted parent chain must not loop forever
                break;
            }
        }
        return std::vector<Index>(reversed.rbegin(), reversed.rend());
    }

    constexpr bool operator==(const Solution&) const = default;
};

namespace detail {

// Resolution of a single key under an activation.
struct Resolution {
    Status status = Status::unreached;
    Index def = none;
    std::vector<Index> mutators;
    std::vector<Index> members;
    bool undetermined = false;
    std::vector<Issue> issues;
    // split is the axis on which the outcome is not yet decided; only in split mode.
    Index split = none;
};

constexpr Resolution split_on(Index axis) {
    Resolution r;
    r.split = axis;
    return r;
}

// resolve applies the selection rule to one key.
//
// In split mode an undetermined binding is not decided: the axis is returned in `split` and the
// caller examines every choice of it. That is how the verifier keeps its regions uniform.
constexpr Resolution resolve(const Compiled& c, Index key, const Activation& activation, bool split_mode) {
    Resolution r;
    const Problem& p = c.problem();
    const std::size_t k = static_cast<std::size_t>(key);

    if (p.is_set[k]) {
        r.status = Status::bound;
        for (Index e : c.elements(key)) {
            Evaluation ev = eval(c.binding(e).tags, activation);
            if (ev.state == State::satisfied) {
                r.members.push_back(e);
            } else if (ev.state == State::undetermined) {
                if (split_mode) {
                    return split_on(ev.axis);
                }
                r.issues.push_back(Issue{IssueKind::undetermined_element, key, {e}, ev.axis, {}});
            }
        }
        if (!r.issues.empty()) {
            r.status = Status::failed;
            r.members.clear();
        }
        return r;
    }

    // definitions: drop the contradicted ones
    std::vector<Index> valid;
    State sole = State::satisfied;
    for (Index d : c.definitions(key)) {
        Evaluation ev = eval(c.binding(d).tags, activation);
        if (ev.state == State::contradicted) {
            continue;
        }
        if (ev.state == State::undetermined && split_mode) {
            return split_on(ev.axis);
        }
        valid.push_back(d);
        sole = ev.state;
    }
    bool conflict = false;
    if (valid.size() == 1) {
        r.def = valid[0];
        r.undetermined = sole == State::undetermined;
    } else if (valid.size() > 1) {
        // one binding wins iff its tags strictly include the tags of every other candidate
        // and all its axes are chosen
        for (Index candidate : valid) {
            if (eval(c.binding(candidate).tags, activation).state != State::satisfied) {
                continue;
            }
            bool top = true;
            for (Index other : valid) {
                if (other != candidate && !strict_subset(c.binding(other).tags, c.binding(candidate).tags)) {
                    top = false;
                    break;
                }
            }
            if (top) {
                r.def = candidate;
                break;
            }
        }
        if (r.def == none) {
            conflict = true;
            r.issues.push_back(Issue{IssueKind::conflict, key, valid, none, {}});
        }
    }

    for (Index m : c.mutators(key)) {
        Evaluation ev = eval(c.binding(m).tags, activation);
        if (ev.state == State::satisfied) {
            r.mutators.push_back(m);
        } else if (ev.state == State::undetermined) {
            if (split_mode) {
                return split_on(ev.axis);
            }
            r.issues.push_back(Issue{IssueKind::undetermined_mutator, key, {m}, ev.axis, {}});
        }
    }

    if (r.def != none && r.issues.empty()) {
        r.status = Status::bound;
    } else if (r.def == none && !conflict && !r.mutators.empty() && r.issues.empty()) {
        r.issues.push_back(Issue{IssueKind::mutator_without_definition, key, r.mutators, none, {}});
    } else if (r.def == none && !conflict && r.issues.empty()) {
        if (p.fallback[k] != none) {
            r.status = Status::delegated;
        } else if (p.provided[k]) {
            r.status = Status::imported;
        } else {
            r.issues.push_back(Issue{IssueKind::missing, key, {}, none, {}});
        }
    }
    if (!r.issues.empty()) {
        r.status = Status::failed;
        r.def = none;
        r.mutators.clear();
        r.undetermined = false;
    }
    return r;
}

// dependencies visits the dependencies of a resolved key, in declaration order, possibly with
// repetitions.
template <class Visit> constexpr void dependencies(const Compiled& c, Index key, const Resolution& r, Visit&& visit) {
    const Problem& p = c.problem();
    switch (r.status) {
    case Status::delegated:
        visit(p.fallback[static_cast<std::size_t>(key)]);
        break;
    case Status::bound:
        if (r.def != none) {
            for (Index d : c.binding(r.def).deps) {
                visit(d);
            }
        }
        for (Index m : r.mutators) {
            for (Index d : c.binding(m).deps) {
                visit(d);
            }
        }
        for (Index e : r.members) {
            for (Index d : c.binding(e).deps) {
                visit(d);
            }
        }
        break;
    default:
        break;
    }
}

}  // namespace detail

// solve plans the roots under an activation, which may be partial. It does not stop at the first
// failure: a failed key is recorded and the keys reached through other bindings are still resolved.
//
// The error is that of an activation which does not fit the problem.
constexpr std::expected<Solution, std::string> solve(const Compiled& c, const Activation& activation) {
    if (auto checked = check_activation(c, activation); !checked) {
        return std::unexpected(std::move(checked.error()));
    }
    const Problem& p = c.problem();
    const std::size_t n = static_cast<std::size_t>(p.keys);
    Solution s;
    s.status.assign(n, Status::unreached);
    s.def.assign(n, none);
    s.mutators.resize(n);
    s.members.resize(n);
    s.parent.assign(n, none);

    enum class Colour : std::uint8_t { white, grey, black };
    std::vector<Colour> colour(n, Colour::white);
    // the keys on the current path, and what is left to visit below each of them
    std::vector<Index> stack;
    struct Frame {
        Index key;
        std::vector<Index> deps;
        std::size_t next;
        bool failed;
    };
    std::vector<Frame> frames;

    auto enter = [&](Index key, Index parent) {
        const std::size_t k = static_cast<std::size_t>(key);
        if (colour[k] == Colour::black) {
            return;
        }
        if (colour[k] == Colour::grey) {
            // the key is on the current path: everything from it to the top of the stack is a cycle
            for (std::size_t i = 0; i < stack.size(); ++i) {
                if (stack[i] == key) {
                    s.issues.push_back(Issue{IssueKind::cycle, key, {}, none,
                                             std::vector<Index>(stack.begin() + static_cast<std::ptrdiff_t>(i), stack.end())});
                    break;
                }
            }
            return;
        }
        colour[k] = Colour::grey;
        stack.push_back(key);
        s.parent[k] = parent;

        detail::Resolution r = detail::resolve(c, key, activation, false);
        s.status[k] = r.status;
        s.def[k] = r.def;
        s.mutators[k] = r.mutators;
        s.members[k] = r.members;
        for (Issue& issue : r.issues) {
            s.issues.push_back(std::move(issue));
        }
        if (r.undetermined) {
            s.undetermined.push_back(r.def);
        }
        Frame frame{key, {}, 0, r.status == Status::failed};
        detail::dependencies(c, key, r, [&](Index dep) { frame.deps.push_back(dep); });
        frames.push_back(std::move(frame));
    };

    for (Index root : p.roots) {
        enter(root, none);
        while (!frames.empty()) {
            Frame& top = frames.back();
            if (top.next < top.deps.size()) {
                Index dep = top.deps[top.next++];
                Index key = top.key;
                enter(dep, key);  // may grow `frames`: `top` is not used after this
                continue;
            }
            stack.pop_back();
            colour[static_cast<std::size_t>(top.key)] = Colour::black;
            if (!top.failed) {
                s.order.push_back(top.key);
            }
            frames.pop_back();
        }
    }
    return s;
}

}  // namespace dicxx::solver
