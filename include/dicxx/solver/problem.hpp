// The activation semantics of distage on an abstract problem: keys and axes are small integers, a
// binding is a kind, a set of axis points and a list of dependencies.
//
// Nothing in dicxx::solver knows about C++ types, constructors or modules. The public layer
// translates a module into a Problem; recorded answers of the reference implementations are
// replayed against this layer directly. Every function is constexpr: planning and verification run
// the same code at run time and during constant evaluation.
//
// This is a port of the package internal/solver of Gore (github.com/7mind/gore, MIT licence) at
// revision 742f5dd. The rules are documented in docs/activation-semantics.md.
#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <utility>
#include <vector>

#include "dicxx/detail/text.hpp"

namespace dicxx::solver {

using Index = std::int32_t;

// unset marks an axis without a choice in an Activation.
inline constexpr Index unset = -1;

// none marks the absence of a key or of a binding.
inline constexpr Index none = -1;

// Point is one choice on one axis.
struct Point {
    Index axis = 0;
    Index choice = 0;
    constexpr bool operator==(const Point&) const = default;
};

// Activation assigns a choice or `unset` to every axis of a problem.
using Activation = std::vector<Index>;

// complete reports whether every axis has a choice.
constexpr bool complete(const Activation& activation) {
    for (Index choice : activation) {
        if (choice == unset) {
            return false;
        }
    }
    return true;
}

// with returns the activation with one axis set.
constexpr Activation with(const Activation& activation, Index axis, Index choice) {
    Activation out = activation;
    out[static_cast<std::size_t>(axis)] = choice;
    return out;
}

// Kind tells what a binding does to its key.
enum class Kind : std::uint8_t {
    // define provides the value of the key.
    define,
    // mutate transforms the value that a define binding of the same key provided.
    mutate,
    // element adds one element to a set key.
    element,
};

// Binding is one alternative for a key.
struct Binding {
    Index key = 0;
    Kind kind = Kind::define;
    // tags is a conjunction of axis points, at most one per axis.
    std::vector<Point> tags;
    // deps lists the keys the binding needs. A mutator does not list its own key.
    std::vector<Index> deps;
};

// Problem is a module seen by the solver. Per-key vectors have length `keys`.
struct Problem {
    // axes holds the number of choices of every axis.
    std::vector<Index> axes;
    Index keys = 0;
    // bindings are in declaration order; mutators and set elements are applied in this order.
    std::vector<Binding> bindings;
    // is_set marks set keys: such a key is always bound, to the elements that are active.
    std::vector<bool> is_set;
    // provided marks keys that the outside supplies when no binding does.
    std::vector<bool> provided;
    // fallback names, for a key without a selectable binding, the key that stands in for it, or
    // none. It is how a nested scope uses its parent.
    std::vector<Index> fallback;
    std::vector<Index> roots;
};

// Compiled is a validated problem with its bindings indexed by key. It is immutable.
class Compiled {
  public:
    // problem returns the problem the receiver was compiled from.
    constexpr const Problem& problem() const { return problem_; }

    // The define, mutate and element bindings of a key, in declaration order.
    constexpr const std::vector<Index>& definitions(Index key) const { return defs_[static_cast<std::size_t>(key)]; }
    constexpr const std::vector<Index>& mutators(Index key) const { return muts_[static_cast<std::size_t>(key)]; }
    constexpr const std::vector<Index>& elements(Index key) const { return elems_[static_cast<std::size_t>(key)]; }

    constexpr const Binding& binding(Index index) const { return problem_.bindings[static_cast<std::size_t>(index)]; }
    constexpr Index choices(Index axis) const { return problem_.axes[static_cast<std::size_t>(axis)]; }

  private:
    friend constexpr std::expected<Compiled, std::string> compile(Problem problem);

    Problem problem_;
    std::vector<std::vector<Index>> defs_;
    std::vector<std::vector<Index>> muts_;
    std::vector<std::vector<Index>> elems_;
};

// compile validates a problem and indexes it. The error lists every defect, one per line.
constexpr std::expected<Compiled, std::string> compile(Problem problem) {
    using dicxx::detail::decimal;
    std::vector<std::string> errors;
    const Problem& p = problem;
    const std::size_t keys = p.keys < 0 ? 0 : static_cast<std::size_t>(p.keys);
    if (p.keys < 0 || p.is_set.size() != keys || p.provided.size() != keys || p.fallback.size() != keys) {
        return std::unexpected("per-key vectors must have length " + decimal(p.keys) + ": is_set " +
                               decimal(p.is_set.size()) + ", provided " + decimal(p.provided.size()) + ", fallback " +
                               decimal(p.fallback.size()));
    }
    auto is_key = [&](Index k) { return k >= 0 && k < p.keys; };
    for (std::size_t a = 0; a < p.axes.size(); ++a) {
        if (p.axes[a] < 1) {
            errors.push_back("axis " + decimal(a) + " has no choices");
        }
    }
    for (std::size_t k = 0; k < keys; ++k) {
        Index f = p.fallback[k];
        if (f != none && (!is_key(f) || static_cast<std::size_t>(f) == k)) {
            errors.push_back("key " + decimal(k) + " has an invalid fallback " + decimal(f));
        }
    }
    for (Index r : p.roots) {
        if (!is_key(r)) {
            errors.push_back("root " + decimal(r) + " is not a key");
        }
    }
    Compiled c;
    c.defs_.resize(keys);
    c.muts_.resize(keys);
    c.elems_.resize(keys);
    for (std::size_t i = 0; i < p.bindings.size(); ++i) {
        const Binding& b = p.bindings[i];
        if (!is_key(b.key)) {
            errors.push_back("binding " + decimal(i) + " has an invalid key " + decimal(b.key));
            continue;
        }
        std::vector<bool> seen(p.axes.size(), false);
        for (const Point& t : b.tags) {
            bool axis_ok = t.axis >= 0 && static_cast<std::size_t>(t.axis) < p.axes.size();
            if (!axis_ok || t.choice < 0 || t.choice >= p.axes[static_cast<std::size_t>(t.axis)]) {
                errors.push_back("binding " + decimal(i) + " has an invalid tag " + decimal(t.axis) + ":" + decimal(t.choice));
            } else if (seen[static_cast<std::size_t>(t.axis)]) {
                errors.push_back("binding " + decimal(i) + " has two tags on axis " + decimal(t.axis));
            }
            if (axis_ok) {
                seen[static_cast<std::size_t>(t.axis)] = true;
            }
        }
        for (Index d : b.deps) {
            if (!is_key(d)) {
                errors.push_back("binding " + decimal(i) + " depends on an invalid key " + decimal(d));
            }
        }
        const std::size_t key = static_cast<std::size_t>(b.key);
        switch (b.kind) {
        case Kind::define:
            if (p.is_set[key]) {
                errors.push_back("binding " + decimal(i) + " defines the set key " + decimal(b.key));
            }
            c.defs_[key].push_back(static_cast<Index>(i));
            break;
        case Kind::mutate:
            if (p.is_set[key]) {
                errors.push_back("binding " + decimal(i) + " mutates the set key " + decimal(b.key));
            }
            c.muts_[key].push_back(static_cast<Index>(i));
            break;
        case Kind::element:
            if (!p.is_set[key]) {
                errors.push_back("binding " + decimal(i) + " is an element of key " + decimal(b.key) + ", which is not a set");
            }
            c.elems_[key].push_back(static_cast<Index>(i));
            break;
        default:
            errors.push_back("binding " + decimal(i) + " has an unknown kind " + decimal(static_cast<int>(b.kind)));
        }
    }
    if (!errors.empty()) {
        return std::unexpected(dicxx::detail::join(errors, "\n"));
    }
    c.problem_ = std::move(problem);
    return c;
}

// State of a conjunction of points under an activation.
enum class State : std::uint8_t {
    // satisfied: every point is chosen.
    satisfied,
    // contradicted: the axis of some point has another choice.
    contradicted,
    // undetermined: nothing contradicts, but the axis of some point is unset.
    undetermined,
};

struct Evaluation {
    State state = State::satisfied;
    // axis is the first unset axis when the state is undetermined, otherwise none.
    Index axis = none;
};

// eval returns the state of tags under an activation.
constexpr Evaluation eval(const std::vector<Point>& tags, const Activation& activation) {
    Evaluation out;
    for (const Point& t : tags) {
        Index chosen = activation[static_cast<std::size_t>(t.axis)];
        if (chosen == t.choice) {
            continue;
        }
        if (chosen != unset) {
            return Evaluation{State::contradicted, none};
        }
        if (out.state == State::satisfied) {
            out = Evaluation{State::undetermined, t.axis};
        }
    }
    return out;
}

// strict_subset reports a ⊊ b for tag sets with at most one point per axis.
constexpr bool strict_subset(const std::vector<Point>& a, const std::vector<Point>& b) {
    if (a.size() >= b.size()) {
        return false;
    }
    for (const Point& x : a) {
        bool found = false;
        for (const Point& y : b) {
            if (x == y) {
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
    }
    return true;
}

// check_activation reports why an activation does not fit a problem, or nothing.
constexpr std::expected<void, std::string> check_activation(const Compiled& c, const Activation& activation) {
    using dicxx::detail::decimal;
    const Problem& p = c.problem();
    if (activation.size() != p.axes.size()) {
        return std::unexpected("activation has " + decimal(activation.size()) + " axes, the problem has " +
                               decimal(p.axes.size()));
    }
    for (std::size_t a = 0; a < activation.size(); ++a) {
        Index choice = activation[a];
        if (choice != unset && (choice < 0 || choice >= p.axes[a])) {
            return std::unexpected("activation sets axis " + decimal(a) + " to an invalid choice " + decimal(choice));
        }
    }
    return {};
}

}  // namespace dicxx::solver
