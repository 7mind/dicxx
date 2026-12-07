// Verification on the abstract problem: does planning the roots succeed under every permitted
// complete activation? The answer is exact and is found without enumerating the activations.
//
// A port of internal/solver/verify.go of Gore (github.com/7mind/gore, MIT licence) at revision
// 742f5dd. The walks over keys are iterative here; the order in which keys and partial activations
// are examined is the order of the original, so that verdicts can be compared field by field.
#pragma once

#include <algorithm>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "dicxx/solver/problem.hpp"
#include "dicxx/solver/solve.hpp"

namespace dicxx::solver {

// default_budget is the number of pairs of a key and a partial activation that `verify` examines
// before it gives up, unless the options say otherwise.
inline constexpr int default_budget = 4'000'000;

// default_search_budget is the number of steps that the searches for a permitted complete
// activation may take together, unless the options say otherwise. Such a search branches only
// where an exclusion can still forbid part of a region, so that most verifications spend none.
inline constexpr int default_search_budget = 4'000'000;

// VerifyOptions configures `verify`.
struct VerifyOptions {
    // excluded lists forbidden conjunctions of axis points. A complete activation that has all the
    // points of one of them is not permitted and is not examined.
    std::vector<std::vector<Point>> excluded;
    // budget bounds the pairs of a key and a partial activation that are examined; 0 means
    // default_budget.
    int budget = 0;
    // search_budget bounds the branching steps of the searches for a permitted complete
    // activation; 0 means default_search_budget. Whether exclusions leave anything of a region is
    // a question that can take exponential work when many of them must be weighed together.
    int search_budget = 0;
    // keep_all_findings also records every finding as it is made, before duplicates are dropped,
    // in Verdict::all.
    bool keep_all_findings = false;
};

// Finding is a failure of planning together with the activations under which it occurs.
struct Finding {
    Issue issue;
    // cube is a partial activation: under every permitted complete activation that agrees with it,
    // planning the roots fails with this issue. It has a choice only on the axes that matter.
    Activation cube;
    // example is one such complete activation.
    Activation example;
    // regions counts the partial activations under which the issue was found; cube is the first.
    // They may overlap.
    int regions = 0;

    constexpr bool operator==(const Finding&) const = default;
};

// Verdict is the outcome of `verify`.
struct Verdict {
    // findings are the failures, one per distinct issue.
    std::vector<Finding> findings;
    // reached marks the keys that planning reaches under some permitted complete activation.
    std::vector<bool> reached;
    // used marks the bindings that planning selects under some permitted complete activation.
    std::vector<bool> used;
    // unused lists the bindings that are never selected although they could be: the key is
    // reached under some permitted complete activation, and some permitted complete activation
    // satisfies the tags of the binding. A binding whose tags the exclusions forbid altogether is
    // not listed. unused is empty when the verdict is incomplete.
    std::vector<Index> unused;
    // incomplete is set when a budget was exhausted. The absence of findings then proves nothing.
    bool incomplete = false;
    // search_exhausted tells which budget it was: that of the searches for a permitted activation.
    bool search_exhausted = false;
    // vacuous is set when the exclusions permit no complete activation at all: nothing was
    // verified, and the absence of findings says nothing about the module.
    bool vacuous = false;
    // examined counts the pairs of a key and a partial activation that were examined.
    int examined = 0;
    // all holds every finding in the order it was made; only with VerifyOptions::keep_all_findings.
    std::vector<Finding> all;

    // ok reports whether verification finished, had something to verify, and found no failure.
    constexpr bool ok() const { return !incomplete && !vacuous && findings.empty(); }

    constexpr bool operator==(const Verdict&) const = default;
};

// subsumes reports that every complete activation that agrees with `specific` also agrees with
// `general`.
constexpr bool subsumes(const Activation& general, const Activation& specific) {
    for (std::size_t axis = 0; axis < general.size(); ++axis) {
        if (general[axis] != unset && general[axis] != specific[axis]) {
            return false;
        }
    }
    return true;
}

namespace detail {

// cycle_issue describes a cycle with its smallest key first, so that one cycle found from
// different keys is one issue.
constexpr Issue cycle_issue(const std::vector<Index>& keys, std::size_t from) {
    std::size_t start = from;
    for (std::size_t i = from; i < keys.size(); ++i) {
        if (keys[i] < keys[start]) {
            start = i;
        }
    }
    std::vector<Index> rotated;
    rotated.reserve(keys.size() - from);
    rotated.insert(rotated.end(), keys.begin() + static_cast<std::ptrdiff_t>(start), keys.end());
    rotated.insert(rotated.end(), keys.begin() + static_cast<std::ptrdiff_t>(from),
                   keys.begin() + static_cast<std::ptrdiff_t>(start));
    Index first = rotated[0];
    return Issue{IssueKind::cycle, first, {}, none, std::move(rotated)};
}

class Verifier {
  public:
    constexpr Verifier(const Compiled& c, const VerifyOptions& o)
        : c_(c), o_(o), budget_(o.budget == 0 ? default_budget : o.budget),
          search_budget_(o.search_budget == 0 ? default_search_budget : o.search_budget),
          keys_(static_cast<std::size_t>(c.problem().keys)) {
        v_.reached.assign(keys_, false);
        v_.used.assign(c.problem().bindings.size(), false);
        reach_.resize(keys_);
        rank_.assign(keys_, 0);
        succ_.resize(keys_);
        queued_.assign(keys_, false);
    }

    // run computes, for every key, the partial activations under which planning reaches the key. A
    // partial activation is refined only on the axes that the bindings of the key itself test, and
    // one that a more general one covers is dropped. The selection of a key under a partial
    // activation that needs no further refinement holds for all its completions, so the
    // dependencies of the selected bindings are reached under it too. Cycles are searched for
    // afterwards, among the keys that can depend on each other at all.
    constexpr Verdict run() {
        const Problem& p = c_.problem();
        order();
        const Activation empty(p.axes.size(), unset);
        // Exclusions that leave no activation leave nothing to verify. The walk below then
        // concludes nothing, as it must; the verdict says why.
        v_.vacuous = !permitted(empty).has_value() && !search_exhausted_;
        for (Index root : p.roots) {
            add(root, empty);
        }
        while (!queue_.empty() && !stopped_) {
            Index key = pop();
            const std::size_t k = static_cast<std::size_t>(key);
            queued_[k] = false;
            std::vector<Activation> todo;
            for (Entry& e : reach_[k]) {
                if (!e.examined) {
                    e.examined = true;
                    todo.push_back(e.cube);
                }
            }
            for (const Activation& cube : todo) {
                examine(key, cube);
            }
        }
        if (!stopped_) {
            cycles();
        }
        if (!stopped_) {
            for (std::size_t i = 0; i < p.bindings.size(); ++i) {
                const Binding& b = p.bindings[i];
                if (!v_.reached[static_cast<std::size_t>(b.key)] || v_.used[i]) {
                    continue;
                }
                // could the binding apply at all, as far as the exclusions go?
                Activation cube = empty;
                for (const Point& t : b.tags) {
                    cube[static_cast<std::size_t>(t.axis)] = t.choice;
                }
                if (permitted(cube)) {
                    v_.unused.push_back(static_cast<Index>(i));
                }
            }
            // the search for a permitted activation can exhaust its budget here as well
            if (stopped_) {
                v_.unused.clear();
            }
        }
        return std::move(v_);
    }

  private:
    // Entry is one partial activation under which a key is reached.
    struct Entry {
        Activation cube;
        bool examined = false;
    };

    // order computes the union of all possible dependency edges and ranks the keys in the reverse
    // postorder of a depth-first walk from the roots: cycles apart, a key comes before what it may
    // depend on.
    constexpr void order() {
        const Problem& p = c_.problem();
        std::vector<Index> mark(keys_, none);
        for (std::size_t k = 0; k < keys_; ++k) {
            const Index key = static_cast<Index>(k);
            auto add_edge = [&](Index d) {
                if (mark[static_cast<std::size_t>(d)] != key) {
                    mark[static_cast<std::size_t>(d)] = key;
                    succ_[k].push_back(d);
                }
            };
            for (const std::vector<Index>* group : {&c_.definitions(key), &c_.mutators(key), &c_.elements(key)}) {
                for (Index b : *group) {
                    for (Index d : c_.binding(b).deps) {
                        add_edge(d);
                    }
                }
            }
            if (Index f = p.fallback[k]; f != none) {
                add_edge(f);
            }
        }
        std::vector<bool> visited(keys_, false);
        std::vector<Index> post;
        struct Frame {
            Index key;
            std::size_t next;
        };
        std::vector<Frame> frames;
        for (Index root : p.roots) {
            if (visited[static_cast<std::size_t>(root)]) {
                continue;
            }
            visited[static_cast<std::size_t>(root)] = true;
            frames.push_back(Frame{root, 0});
            while (!frames.empty()) {
                Frame& top = frames.back();
                const std::vector<Index>& edges = succ_[static_cast<std::size_t>(top.key)];
                if (top.next < edges.size()) {
                    Index d = edges[top.next++];
                    if (!visited[static_cast<std::size_t>(d)]) {
                        visited[static_cast<std::size_t>(d)] = true;
                        frames.push_back(Frame{d, 0});
                    }
                    continue;
                }
                post.push_back(top.key);
                frames.pop_back();
            }
        }
        for (std::size_t i = 0; i < post.size(); ++i) {
            rank_[static_cast<std::size_t>(post[i])] = static_cast<Index>(post.size() - 1 - i);
        }
    }

    // The queue gives the key of the lowest rank first. Every queued key was ranked by `order`,
    // and those ranks are distinct.
    constexpr bool later(Index a, Index b) const {
        return rank_[static_cast<std::size_t>(a)] > rank_[static_cast<std::size_t>(b)];
    }
    constexpr void push(Index key) {
        queue_.push_back(key);
        std::push_heap(queue_.begin(), queue_.end(), [this](Index a, Index b) { return later(a, b); });
    }
    constexpr Index pop() {
        std::pop_heap(queue_.begin(), queue_.end(), [this](Index a, Index b) { return later(a, b); });
        Index key = queue_.back();
        queue_.pop_back();
        return key;
    }

    // add records that a key is reached under a partial activation.
    constexpr void add(Index key, const Activation& cube) {
        std::vector<Entry>& entries = reach_[static_cast<std::size_t>(key)];
        bool covering = false;
        for (const Entry& e : entries) {
            if (subsumes(e.cube, cube)) {
                return;  // nothing new
            }
            covering = covering || subsumes(cube, e.cube);
        }
        if (covering) {
            // drop what the new one covers
            std::erase_if(entries, [&](const Entry& e) { return subsumes(cube, e.cube); });
        }
        entries.push_back(Entry{cube, false});
        if (!queued_[static_cast<std::size_t>(key)]) {
            queued_[static_cast<std::size_t>(key)] = true;
            push(key);
        }
    }

    // covers reports that an exclusion forbids every completion of the cube.
    constexpr bool covers(const Activation& cube) const {
        for (const std::vector<Point>& conjunction : o_.excluded) {
            if (eval(conjunction, cube).state == State::satisfied) {
                return true;
            }
        }
        return false;
    }

    // permitted finds a complete activation inside the cube that no exclusion forbids. When the
    // search budget runs out it finds none and the verdict becomes incomplete: whoever asked
    // concludes nothing from the absence, and nothing is concluded from the verdict.
    constexpr std::optional<Activation> permitted(const Activation& cube) {
        // Only its own budget ends a search. The budget of pairs does not: a pair that was paid
        // for is examined to the end, as in Gore.
        if (search_exhausted_) {
            return std::nullopt;
        }
        for (const std::vector<Point>& conjunction : o_.excluded) {
            Evaluation ev = eval(conjunction, cube);
            if (ev.state == State::satisfied) {
                return std::nullopt;
            }
            if (ev.state == State::undetermined) {
                // The conjunction can still forbid completions of the cube. That several
                // conjunctions forbid all of them together is found only by deciding their axes.
                for (Index choice = 0; choice < c_.choices(ev.axis); ++choice) {
                    if (searched_ >= search_budget_) {
                        search_exhausted_ = true;
                        stopped_ = true;
                        v_.incomplete = true;
                        v_.search_exhausted = true;
                        return std::nullopt;
                    }
                    ++searched_;
                    if (auto full = permitted(with(cube, ev.axis, choice))) {
                        return full;
                    }
                }
                return std::nullopt;
            }
        }
        // every conjunction is contradicted: all completions are permitted
        Activation full = cube;
        for (Index& choice : full) {
            if (choice == unset) {
                choice = 0;
            }
        }
        return full;
    }

    // spend takes one unit of the budget; it reports false when there is none left.
    constexpr bool spend() {
        if (stopped_) {
            return false;
        }
        if (v_.examined >= budget_) {
            stopped_ = true;
            v_.incomplete = true;
            return false;
        }
        ++v_.examined;
        return true;
    }

    constexpr void report(Finding finding) {
        if (o_.keep_all_findings) {
            v_.all.push_back(finding);
        }
        // the identity of an issue: its kind, its key, its bindings and its cycle
        const Issue& issue = finding.issue;
        std::vector<Index> id;
        id.reserve(3 + issue.bindings.size() + issue.cycle.size());
        id.push_back(static_cast<Index>(issue.kind));
        id.push_back(issue.key);
        id.push_back(static_cast<Index>(issue.bindings.size()));
        id.insert(id.end(), issue.bindings.begin(), issue.bindings.end());
        id.insert(id.end(), issue.cycle.begin(), issue.cycle.end());
        auto at = std::lower_bound(seen_.begin(), seen_.end(), id,
                                   [](const std::pair<std::vector<Index>, std::size_t>& entry, const std::vector<Index>& wanted) {
                                       return entry.first < wanted;
                                   });
        std::size_t position;
        if (at != seen_.end() && at->first == id) {
            position = at->second;
        } else {
            position = v_.findings.size();
            seen_.insert(at, std::pair<std::vector<Index>, std::size_t>(std::move(id), position));
            v_.findings.push_back(std::move(finding));
        }
        ++v_.findings[position].regions;
    }

    // examine resolves a key that is reached under the cube.
    constexpr void examine(Index key, const Activation& cube) {
        if (covers(cube) || !spend()) {
            return;
        }
        Resolution r = resolve(c_, key, cube, true);
        if (r.split != none) {
            for (Index choice = 0; choice < c_.choices(r.split); ++choice) {
                examine(key, with(cube, r.split, choice));
            }
            return;
        }
        // The cube may be forbidden as a whole although no single exclusion covers it. Then
        // nothing is known here: neither a failure nor that the dependencies are reached.
        std::optional<Activation> example = permitted(cube);
        if (!example) {
            return;
        }
        v_.reached[static_cast<std::size_t>(key)] = true;
        if (r.status == Status::failed) {
            for (Issue& issue : r.issues) {
                report(Finding{std::move(issue), cube, *example, 0});
            }
            return;
        }
        if (r.def != none) {
            v_.used[static_cast<std::size_t>(r.def)] = true;
        }
        for (Index m : r.mutators) {
            v_.used[static_cast<std::size_t>(m)] = true;
        }
        for (Index e : r.members) {
            v_.used[static_cast<std::size_t>(e)] = true;
        }
        // the dependencies are reached wherever this selection holds
        dependencies(c_, key, r, [&](Index dep) { add(dep, cube); });
    }

    // ---- cycles ----

    struct Components {
        // component number per key, none for a key that is not reached
        std::vector<Index> of;
        // whether a component can hold a cycle at all
        std::vector<bool> cyclic;
    };

    // components returns the strongly connected components of the union of all possible
    // dependency edges among the reached keys.
    constexpr Components components() const {
        Components out;
        out.of.assign(keys_, none);
        std::vector<Index> index(keys_, none);
        std::vector<Index> low(keys_, 0);
        std::vector<bool> on_stack(keys_, false);
        std::vector<bool> self_loop(keys_, false);
        std::vector<Index> stack;
        struct Frame {
            Index key;
            std::size_t next;
        };
        std::vector<Frame> frames;
        Index next = 0;
        auto open = [&](Index key) {
            const std::size_t k = static_cast<std::size_t>(key);
            index[k] = next;
            low[k] = next;
            ++next;
            stack.push_back(key);
            on_stack[k] = true;
            frames.push_back(Frame{key, 0});
        };
        for (std::size_t start = 0; start < keys_; ++start) {
            if (reach_[start].empty() || index[start] != none) {
                continue;
            }
            open(static_cast<Index>(start));
            while (!frames.empty()) {
                Frame& top = frames.back();
                const Index key = top.key;
                const std::size_t k = static_cast<std::size_t>(key);
                const std::vector<Index>& edges = succ_[k];
                if (top.next < edges.size()) {
                    const Index d = edges[top.next++];
                    const std::size_t di = static_cast<std::size_t>(d);
                    if (reach_[di].empty()) {
                        continue;
                    }
                    if (d == key) {
                        self_loop[k] = true;
                    } else if (index[di] == none) {
                        open(d);  // `top` is not used after this
                    } else if (on_stack[di]) {
                        low[k] = std::min(low[k], index[di]);
                    }
                    continue;
                }
                if (low[k] == index[k]) {
                    const Index id = static_cast<Index>(out.cyclic.size());
                    std::size_t size = 0;
                    while (true) {
                        Index member = stack.back();
                        stack.pop_back();
                        on_stack[static_cast<std::size_t>(member)] = false;
                        out.of[static_cast<std::size_t>(member)] = id;
                        ++size;
                        if (member == key) {
                            break;
                        }
                    }
                    out.cyclic.push_back(size > 1 || self_loop[k]);
                }
                frames.pop_back();
                if (!frames.empty()) {
                    const std::size_t parent = static_cast<std::size_t>(frames.back().key);
                    low[parent] = std::min(low[parent], low[k]);
                }
            }
        }
        return out;
    }

    // cycles searches the components that can hold a cycle for one that some permitted complete
    // activation realises.
    //
    // It walks depth-first from every key of such a component under every partial activation that
    // reaches the key, refining the activation as `examine` does. A key that is met again on the
    // current path closes a cycle under the activation at hand. A key whose walk under a partial
    // activation is finished is not walked again under anything that this one subsumes: as in a
    // depth-first search of a single graph, every cycle through it was met while it was on the
    // path.
    constexpr void cycles() {
        const Components comp = components();
        std::vector<std::vector<Activation>> done(keys_);
        std::vector<bool> on_path(keys_, false);
        std::vector<Index> path;

        // One frame per unfinished walk of a key under a partial activation: either the choices of
        // the axis it is refined on, or the dependencies of what was selected.
        struct Frame {
            Index key;
            Activation cube;
            Index split;
            Index next_choice;
            std::vector<Index> deps;
            std::size_t next_dep;
        };
        std::vector<Frame> frames;

        auto enter = [&](Index key, const Activation& cube) {
            const std::size_t k = static_cast<std::size_t>(key);
            for (const Activation& finished : done[k]) {
                if (subsumes(finished, cube)) {
                    return;
                }
            }
            if (on_path[k]) {
                if (std::optional<Activation> example = permitted(cube)) {
                    for (std::size_t i = 0; i < path.size(); ++i) {
                        if (path[i] == key) {
                            report(Finding{cycle_issue(path, i), cube, *example, 0});
                            break;
                        }
                    }
                }
                return;
            }
            if (covers(cube) || !spend()) {
                return;
            }
            Resolution r = resolve(c_, key, cube, true);
            if (r.split != none) {
                frames.push_back(Frame{key, cube, r.split, 0, {}, 0});
                return;
            }
            on_path[k] = true;
            path.push_back(key);
            Frame frame{key, cube, none, 0, {}, 0};
            dependencies(c_, key, r, [&](Index dep) {
                if (comp.of[static_cast<std::size_t>(dep)] == comp.of[k]) {
                    frame.deps.push_back(dep);
                }
            });
            frames.push_back(std::move(frame));
        };

        for (std::size_t start = 0; start < keys_ && !stopped_; ++start) {
            if (comp.of[start] == none || !comp.cyclic[static_cast<std::size_t>(comp.of[start])]) {
                continue;
            }
            for (const Entry& e : reach_[start]) {
                enter(static_cast<Index>(start), e.cube);
                while (!frames.empty()) {
                    Frame& top = frames.back();
                    if (top.split != none) {
                        if (top.next_choice < c_.choices(top.split)) {
                            const Index key = top.key;
                            const Activation cube = with(top.cube, top.split, top.next_choice++);
                            enter(key, cube);  // may grow `frames`: `top` is not used after this
                        } else {
                            frames.pop_back();
                        }
                        continue;
                    }
                    if (top.next_dep < top.deps.size()) {
                        const Index dep = top.deps[top.next_dep++];
                        const Activation cube = top.cube;
                        enter(dep, cube);  // may grow `frames`: `top` is not used after this
                        continue;
                    }
                    path.pop_back();
                    on_path[static_cast<std::size_t>(top.key)] = false;
                    if (!stopped_) {
                        done[static_cast<std::size_t>(top.key)].push_back(std::move(top.cube));
                    }
                    frames.pop_back();
                }
            }
        }
    }

    const Compiled& c_;
    const VerifyOptions& o_;
    int budget_;
    int search_budget_;
    // searched_ counts the branching steps of the searches for a permitted activation
    int searched_ = 0;
    bool search_exhausted_ = false;
    std::size_t keys_;
    Verdict v_;
    // reach_ holds, per key, the partial activations under which the key is reached, as an
    // antichain: none of them subsumes another
    std::vector<std::vector<Entry>> reach_;
    // rank_ orders the keys so that, cycles apart, a key comes before what it may depend on
    std::vector<Index> rank_;
    std::vector<std::vector<Index>> succ_;
    std::vector<Index> queue_;
    std::vector<bool> queued_;
    // seen_ maps the identity of an issue to its position in the findings; sorted by identity
    std::vector<std::pair<std::vector<Index>, std::size_t>> seen_;
    bool stopped_ = false;
};

}  // namespace detail

// verify decides whether planning the roots succeeds under every permitted complete activation,
// without enumerating the activations.
//
// The error is that of invalid options. A verdict with `incomplete` set means that the budget was
// exhausted.
constexpr std::expected<Verdict, std::string> verify(const Compiled& c, const VerifyOptions& options = {}) {
    using dicxx::detail::decimal;
    const Problem& p = c.problem();
    for (std::size_t i = 0; i < options.excluded.size(); ++i) {
        const std::vector<Point>& conjunction = options.excluded[i];
        if (conjunction.empty()) {
            return std::unexpected("exclusion " + decimal(i) + " is empty: it would forbid every activation");
        }
        std::vector<bool> seen(p.axes.size(), false);
        for (const Point& t : conjunction) {
            if (t.axis < 0 || static_cast<std::size_t>(t.axis) >= p.axes.size() || t.choice < 0 ||
                t.choice >= p.axes[static_cast<std::size_t>(t.axis)]) {
                return std::unexpected("exclusion " + decimal(i) + " has an invalid point " + decimal(t.axis) + ":" +
                                       decimal(t.choice));
            }
            if (seen[static_cast<std::size_t>(t.axis)]) {
                return std::unexpected("exclusion " + decimal(i) + " has two points on axis " + decimal(t.axis));
            }
            seen[static_cast<std::size_t>(t.axis)] = true;
        }
    }
    if (options.budget < 0) {
        return std::unexpected(std::string("the budget is negative"));
    }
    if (options.search_budget < 0) {
        return std::unexpected(std::string("the search budget is negative"));
    }
    return detail::Verifier(c, options).run();
}

}  // namespace dicxx::solver
