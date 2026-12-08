"""The fixed list of deliberate defects that the tests of dicxx are tried against; see run.py.

An entry belongs here when it is a mistake that someone could plausibly make in the code and that
changes behaviour which a specification states: the activation rule, the translation of a module,
who owns a component and when it ends, what a definition may say. Every entry replaces one
fragment, which must occur exactly once in its file, and says what is expected of the tests:

    noticed     one of the tests that the entry names fails, or does not build because a static
                assertion of a test fails;
    equivalent  no test can notice the change, for the reason given;
    gap         a test could notice the change and none does: the entry says with which scenario.
                When such a test is written, the entry becomes `noticed`.

After internal/tools/mutate/mutants.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c)
2026 Septimal Mind) at revision 742f5dd: the entries of the group `solver` that are marked "Gore"
are its mutants of internal/solver, transliterated, and many of the other groups follow its
mutants of the planner, of provisioning, of modules and of subcontexts.
"""
import collections

NOTICED = 'noticed'
EQUIVALENT = 'equivalent'
GAP = 'gap'

# Mutant is one entry. `reason` is empty for an entry that is expected to be noticed.
Mutant = collections.namedtuple('Mutant', 'group preset name file tests old new expect reason')

MUTANTS = []


class Group:
    """Group adds entries of one area of the library, which are built with one preset."""

    def __init__(self, name, preset):
        self.name = name
        self.preset = preset

    def noticed(self, name, file, tests, old, new):
        self._add(name, file, tests, old, new, NOTICED, '')

    def equivalent(self, name, file, tests, old, new, reason):
        self._add(name, file, tests, old, new, EQUIVALENT, 'equivalent: ' + reason)

    def gap(self, name, file, tests, old, new, scenario):
        self._add(name, file, tests, old, new, GAP, 'would be noticed by: ' + scenario)

    def _add(self, name, file, tests, old, new, expect, reason):
        MUTANTS.append(Mutant(self.name, self.preset, name, file, tuple(tests), old, new, expect, reason))


# The presets of CMakePresets.json that entries are built with. Almost all take `default`; the
# others are for what only a sanitizer sees: AddressSanitizer with UndefinedBehaviorSanitizer, and
# ThreadSanitizer.
DEFAULT = 'default'
SANITIZE = 'sanitize'
TSAN = 'tsan'

# ---------------------------------------------------------------------------------------------
# The activation rules: include/dicxx/solver. docs/activation-semantics.md states them.
# ---------------------------------------------------------------------------------------------

PROBLEM = 'include/dicxx/solver/problem.hpp'
SOLVE = 'include/dicxx/solver/solve.hpp'
VERIFY = 'include/dicxx/solver/verify.hpp'

# The replay of Gore's recorded answers compares every field of every solution and verdict, and it
# is the quickest to build; the ported tests of Gore's solver and the corpus of distage follow.
REPLAY = 'test_gore_replay'
SOLVER_SOLVE = 'test_solver_solve'
SOLVER_VERIFY = 'test_solver_verify'
SOLVER = (REPLAY, SOLVER_SOLVE, SOLVER_VERIFY, 'test_solver_corpus', 'test_solver_constexpr')
# what the budgets of a verification and exclusions that leave nothing do, through the library
BOUNDS_TEST = 'test_core_verify_bounds_test'

solver = Group('solver', DEFAULT)

# ---- the selection rule (Gore) ----
solver.noticed('rule: a sole candidate is taken only when satisfied', SOLVE, SOLVER,
               '''        r.def = valid[0];
        r.undetermined = sole == State::undetermined;
''', '''        if (sole == State::satisfied) {
            r.def = valid[0];
        }
''')
solver.noticed('rule: the most specific candidate need not be satisfied', SOLVE, SOLVER,
               '''            if (eval(c.binding(candidate).tags, activation).state != State::satisfied) {
                continue;
            }
''', '')
solver.noticed('rule: equal tag sets count as included', PROBLEM, SOLVER,
               '''    if (a.size() >= b.size()) {
        return false;
    }
    for (const Point& x : a) {''', '''    if (a.size() > b.size()) {
        return false;
    }
    for (const Point& x : a) {''')
solver.noticed('rule: more tags win, inclusion is not required', SOLVE, SOLVER,
               '''if (other != candidate && !strict_subset(c.binding(other).tags, c.binding(candidate).tags)) {''',
               '''if (other != candidate && c.binding(other).tags.size() >= c.binding(candidate).tags.size()) {''')
solver.noticed('rule: a contradicted binding stays a candidate', SOLVE, SOLVER,
               '''        if (ev.state == State::contradicted) {
            continue;
        }
        if (ev.state == State::undetermined && split_mode) {''',
               '''        if (ev.state == State::undetermined && split_mode) {''')
solver.noticed('rule: another choice of the axis does not contradict', PROBLEM, SOLVER,
               '''        if (chosen != unset) {
            return Evaluation{State::contradicted, none};
        }
''', '''        if (chosen != unset) {
            continue;
        }
''')

# ---- sets and mutators (Gore) ----
solver.noticed('sets: an element on an unset axis becomes a member', SOLVE, SOLVER,
               '''                r.issues.push_back(Issue{IssueKind::undetermined_element, key, {e}, ev.axis, {}});
''', '''                r.members.push_back(e);
''')
solver.noticed('sets: a contradicted element stays a member', SOLVE, SOLVER,
               '''            if (ev.state == State::satisfied) {
                r.members.push_back(e);''', '''            if (ev.state == State::satisfied || ev.state == State::contradicted) {
                r.members.push_back(e);''')
solver.noticed('mutators: a mutator on an unset axis is dropped silently', SOLVE, SOLVER,
               '''            r.issues.push_back(Issue{IssueKind::undetermined_mutator, key, {m}, ev.axis, {}});
''', '')
solver.noticed('mutators: a contradicted mutator is applied', SOLVE, SOLVER,
               '''        if (ev.state == State::satisfied) {
            r.mutators.push_back(m);''', '''        if (ev.state == State::satisfied || ev.state == State::contradicted) {
            r.mutators.push_back(m);''')
solver.noticed('mutators: a mutator without a definition is accepted', SOLVE, SOLVER,
               '''    } else if (r.def == none && !conflict && !r.mutators.empty() && r.issues.empty()) {''',
               '''    } else if (false) {''')

# ---- reachability (Gore) ----
solver.noticed('reach: dependencies of mutators are not followed', SOLVE, SOLVER,
               '''        for (Index m : r.mutators) {
            for (Index d : c.binding(m).deps) {
                visit(d);
            }
        }
''', '')
solver.noticed('reach: dependencies of set members are not followed', SOLVE, SOLVER,
               '''        for (Index e : r.members) {
            for (Index d : c.binding(e).deps) {
                visit(d);
            }
        }
''', '')
solver.noticed('reach: a fallback key is ignored', SOLVE, SOLVER,
               '''        if (p.fallback[k] != none) {
            r.status = Status::delegated;''', '''        if (false) {
            r.status = Status::delegated;''')
solver.noticed('reach: a provided key counts as missing', SOLVE, SOLVER,
               '''        } else if (p.provided[k]) {''', '''        } else if (false) {''')
solver.noticed('reach: an unbound key is accepted', SOLVE, SOLVER,
               '''            r.issues.push_back(Issue{IssueKind::missing, key, {}, none, {}});''',
               '''            r.status = Status::imported;''')
solver.noticed('reach: a cycle is not reported', SOLVE, SOLVER,
               '''                    s.issues.push_back(Issue{IssueKind::cycle, key, {}, none,
                                             std::vector<Index>(stack.begin() + static_cast<std::ptrdiff_t>(i), stack.end())});
''', '')
solver.noticed('order: a key is listed before its dependencies', SOLVE, SOLVER,
               '''        Frame frame{key, {}, 0, r.status == Status::failed};
''', '''        Frame frame{key, {}, 0, true};
        if (r.status != Status::failed) {
            s.order.push_back(key);
        }
''')
solver.noticed('report: a definition selected on an unset axis is not reported', SOLVE, SOLVER,
               '''        r.undetermined = sole == State::undetermined;''',
               '''        r.undetermined = sole == State::undetermined && false;''')
solver.noticed('compile: two tags on one axis are accepted', PROBLEM, (SOLVER_SOLVE,) + SOLVER,
               '''            } else if (seen[static_cast<std::size_t>(t.axis)]) {
                errors.push_back("binding " + decimal(i) + " has two tags on axis " + decimal(t.axis));
            }''', '''            }''')

# ---- the verifier (Gore) ----
solver.noticed('verify: a more general partial activation is dropped in favour of a specific one', VERIFY, SOLVER,
               '''            if (subsumes(e.cube, cube)) {
                return;  // nothing new''', '''            if (subsumes(cube, e.cube)) {
                return;  // nothing new''')
solver.noticed('verify: a partial activation that a new one covers is examined all the same', VERIFY, SOLVER,
               '''            covering = covering || subsumes(cube, e.cube);
''', '')
solver.noticed('verify: a region that exclusions forbid only together is examined', VERIFY, SOLVER,
               '''        std::optional<Activation> example = permitted(cube);
        if (!example) {
            return;
        }
        v_.reached''', '''        std::optional<Activation> example = permitted(cube);
        if (!example) {
            example = cube;
        }
        v_.reached''')
solver.noticed('verify: a forbidden completion is given as the example', VERIFY, SOLVER,
               '''            if (ev.state == State::satisfied) {
                return std::nullopt;
            }
            if (ev.state == State::undetermined) {''', '''            if (ev.state == State::satisfied) {
                continue;
            }
            if (ev.state == State::undetermined) {''')
solver.noticed('verify: only the first choice of an axis an exclusion leaves open is tried', VERIFY, SOLVER,
               '''                for (Index choice = 0; choice < c_.choices(ev.axis); ++choice) {''',
               '''                for (Index choice = 0; choice < 1; ++choice) {''')
solver.noticed('verify: only the first choice of an axis that a key tests is examined', VERIFY, SOLVER,
               '''            for (Index choice = 0; choice < c_.choices(r.split); ++choice) {
                examine(key, with(cube, r.split, choice));''', '''            for (Index choice = 0; choice < 1; ++choice) {
                examine(key, with(cube, r.split, choice));''')
solver.noticed('verify: a key is resolved as under a partial activation of a plan', VERIFY, SOLVER,
               '''        Resolution r = resolve(c_, key, cube, true);
        if (r.split != none) {
            for (Index choice = 0;''', '''        Resolution r = resolve(c_, key, cube, false);
        if (r.split != none) {
            for (Index choice = 0;''')
solver.noticed('verify: the selected definition is not marked as used', VERIFY, SOLVER,
               '''        if (r.def != none) {
            v_.used[static_cast<std::size_t>(r.def)] = true;
        }
''', '')
solver.noticed('verify: the members of a set are not marked as used', VERIFY, SOLVER,
               '''        for (Index e : r.members) {
            v_.used[static_cast<std::size_t>(e)] = true;
        }
''', '')
solver.noticed('verify: the budget is not enforced', VERIFY, SOLVER,
               '''        if (v_.examined >= budget_) {''', '''        if (false) {''')
solver.noticed('verify: an exhausted budget is not reported', VERIFY, SOLVER,
               '''            stopped_ = true;
            v_.incomplete = true;
''', '''            stopped_ = true;
''')
solver.noticed('verify: cycles are not searched for', VERIFY, SOLVER,
               '''        if (!stopped_) {
            cycles();
        }
''', '')
solver.noticed('verify: a key whose walk is finished under one partial activation is skipped under all', VERIFY,
               SOLVER,
               '''            for (const Activation& finished : done[k]) {
                if (subsumes(finished, cube)) {''', '''            for (const Activation& finished : done[k]) {
                if (!finished.empty()) {''')
solver.noticed('verify: a cycle in a forbidden region is reported', VERIFY, SOLVER,
               '''                if (std::optional<Activation> example = permitted(cube)) {''',
               '''                if (std::optional<Activation> example =
                        permitted(cube).or_else([&] { return std::optional<Activation>(cube); })) {''')
solver.noticed('verify: one cycle found from two of its keys is two findings', VERIFY, SOLVER,
               '''        if (keys[i] < keys[start]) {''', '''        if (false && keys[i] < keys[start]) {''')
solver.noticed('verify: the cycle search splits on the first choice only', VERIFY, SOLVER,
               '''                        if (top.next_choice < c_.choices(top.split)) {''',
               '''                        if (top.next_choice < 1) {''')
solver.noticed('verify: an empty exclusion is accepted', VERIFY, (SOLVER_VERIFY,) + SOLVER,
               '''        if (conjunction.empty()) {''', '''        if (false) {''')
solver.noticed('verify: an exclusion with two points on one axis is accepted', VERIFY, (SOLVER_VERIFY,) + SOLVER,
               '''            if (seen[static_cast<std::size_t>(t.axis)]) {
                return std::unexpected("exclusion "''', '''            if (false) {
                return std::unexpected("exclusion "''')
solver.noticed('verify: bindings of keys out of reach are listed as unused', VERIFY, SOLVER,
               '''                if (!v_.reached[static_cast<std::size_t>(b.key)] || v_.used[i]) {''',
               '''                if (v_.used[i]) {''')
solver.noticed('verify: a binding whose condition the exclusions forbid is listed as unused', VERIFY, SOLVER,
               '''                if (permitted(cube)) {
                    v_.unused.push_back''', '''                if (true) {
                    v_.unused.push_back''')
solver.noticed('verify: the regions of a finding are not counted', VERIFY, SOLVER,
               '''        ++v_.findings[position].regions;''', '''        v_.findings[position].regions = 1;''')

# ---- what the transcription of Gore's solver must keep: an order, a count, a field ----
solver.noticed('order: a key that failed is listed in the order of construction', SOLVE, SOLVER,
               '''            if (!top.failed) {
                s.order.push_back(top.key);
            }
''', '''            s.order.push_back(top.key);
''')
solver.noticed('order: the fallback of a key is ranked before the dependencies of its bindings', VERIFY, SOLVER,
               '''            for (const std::vector<Index>* group : {&c_.definitions(key), &c_.mutators(key), &c_.elements(key)}) {
                for (Index b : *group) {
                    for (Index d : c_.binding(b).deps) {
                        add_edge(d);
                    }
                }
            }
            if (Index f = p.fallback[k]; f != none) {
                add_edge(f);
            }
''', '''            if (Index f = p.fallback[k]; f != none) {
                add_edge(f);
            }
            for (const std::vector<Index>* group : {&c_.definitions(key), &c_.mutators(key), &c_.elements(key)}) {
                for (Index b : *group) {
                    for (Index d : c_.binding(b).deps) {
                        add_edge(d);
                    }
                }
            }
''')
solver.noticed('cycles: a walk that is finished is repeated under an activation that it covers', VERIFY, SOLVER,
               '''            const std::size_t k = static_cast<std::size_t>(key);
            for (const Activation& finished : done[k]) {
                if (subsumes(finished, cube)) {
                    return;
                }
            }
            if (on_path[k]) {
''', '''            const std::size_t k = static_cast<std::size_t>(key);
            if (on_path[k]) {
''')
solver.noticed('order: the possible edges of the mutators come before those of the definitions', VERIFY, SOLVER,
               '''{&c_.definitions(key), &c_.mutators(key), &c_.elements(key)}''',
               '''{&c_.mutators(key), &c_.definitions(key), &c_.elements(key)}''')
solver.noticed('order: the queue gives the key of the highest rank first', VERIFY, SOLVER,
               '''        return rank_[static_cast<std::size_t>(a)] > rank_[static_cast<std::size_t>(b)];''',
               '''        return rank_[static_cast<std::size_t>(a)] < rank_[static_cast<std::size_t>(b)];''')
solver.noticed('order: the dependencies of the mutators come before those of the definition', SOLVE, SOLVER,
               '''        if (r.def != none) {
            for (Index d : c.binding(r.def).deps) {
                visit(d);
            }
        }
        for (Index m : r.mutators) {
            for (Index d : c.binding(m).deps) {
                visit(d);
            }
        }
''', '''        for (Index m : r.mutators) {
            for (Index d : c.binding(m).deps) {
                visit(d);
            }
        }
        if (r.def != none) {
            for (Index d : c.binding(r.def).deps) {
                visit(d);
            }
        }
''')
solver.noticed('order: the choices of a split are examined from the last', VERIFY, SOLVER,
               '''            for (Index choice = 0; choice < c_.choices(r.split); ++choice) {
                examine(key, with(cube, r.split, choice));''', '''            for (Index choice = c_.choices(r.split); choice-- > 0;) {
                examine(key, with(cube, r.split, choice));''')
solver.noticed('order: the partial activations of a key are examined from the last', VERIFY, SOLVER,
               '''            for (const Activation& cube : todo) {
                examine(key, cube);
            }''', '''            for (std::size_t i = todo.size(); i-- > 0;) {
                examine(key, todo[i]);
            }''')
solver.noticed('order: the roots are planned from the last', SOLVE, SOLVER,
               '''    for (Index root : p.roots) {
        enter(root, none);''', '''    for (std::size_t i = p.roots.size(); i-- > 0;) {
        Index root = p.roots[i];
        enter(root, none);''')
solver.noticed('example: an open axis is completed with its last choice', VERIFY, SOLVER,
               '''        for (Index& choice : full) {
            if (choice == unset) {
                choice = 0;
            }
        }''', '''        for (std::size_t axis = 0; axis < full.size(); ++axis) {
            if (full[axis] == unset) {
                full[axis] = c_.choices(static_cast<Index>(axis)) - 1;
            }
        }''')
solver.noticed('parent: a key has the parent through which it was reached last', SOLVE, SOLVER,
               '''        const std::size_t k = static_cast<std::size_t>(key);
        if (colour[k] == Colour::black) {
            return;
        }''', '''        const std::size_t k = static_cast<std::size_t>(key);
        if (parent != none) {
            s.parent[k] = parent;
        }
        if (colour[k] == Colour::black) {
            return;
        }''')
solver.noticed('cycles: every dependency is walked, not only those inside the component', VERIFY, SOLVER,
               '''                if (comp.of[static_cast<std::size_t>(dep)] == comp.of[k]) {
                    frame.deps.push_back(dep);
                }''', '''                frame.deps.push_back(dep);''')
solver.noticed('cycles: a key that depends only on itself is not searched', VERIFY, SOLVER,
               '''                    out.cyclic.push_back(size > 1 || self_loop[k]);''',
               '''                    out.cyclic.push_back(size > 1);''')
solver.equivalent('cycles: a finished walk is recorded after the budget is exhausted', VERIFY, SOLVER,
                  '''                    if (!stopped_) {
                        done[static_cast<std::size_t>(top.key)].push_back(std::move(top.cube));
                    }''', '''                    done[static_cast<std::size_t>(top.key)].push_back(std::move(top.cube));''',
                  'once the budget is exhausted no walk starts any more, so the keys that are then added to `done` '
                  'are off the path, and entering one of them again ends at `spend()` whether or not `done` lists it.')
solver.noticed('budget: one pair more than the budget is examined', VERIFY, SOLVER,
               '''        if (v_.examined >= budget_) {''', '''        if (v_.examined > budget_) {''')
solver.noticed('unused: bindings are listed although the verdict is incomplete', VERIFY, (BOUNDS_TEST,) + SOLVER,
               '''        if (!stopped_) {
            for (std::size_t i = 0; i < p.bindings.size(); ++i) {''', '''        if (true) {
            for (std::size_t i = 0; i < p.bindings.size(); ++i) {''')
solver.noticed('sets: the members of a failed set are kept', SOLVE, SOLVER,
               '''            r.status = Status::failed;
            r.members.clear();''', '''            r.status = Status::failed;''')
solver.noticed('resolve: the definition of a failed key is kept', SOLVE, SOLVER,
               '''        r.status = Status::failed;
        r.def = none;
        r.mutators.clear();''', '''        r.status = Status::failed;
        r.mutators.clear();''')
solver.noticed('resolve: the mutators of a failed key are kept', SOLVE, SOLVER,
               '''        r.status = Status::failed;
        r.def = none;
        r.mutators.clear();''', '''        r.status = Status::failed;
        r.def = none;''')
solver.noticed('issues: a conflict lists the candidates without the first', SOLVE, SOLVER,
               '''            r.issues.push_back(Issue{IssueKind::conflict, key, valid, none, {}});''',
               '''            r.issues.push_back(
                Issue{IssueKind::conflict, key, std::vector<Index>(valid.begin() + 1, valid.end()), none, {}});''')
solver.noticed('issues: an undetermined element does not name its axis', SOLVE, SOLVER,
               '''                r.issues.push_back(Issue{IssueKind::undetermined_element, key, {e}, ev.axis, {}});''',
               '''                r.issues.push_back(Issue{IssueKind::undetermined_element, key, {e}, none, {}});''')
solver.noticed('eval: the last unset axis is named, not the first', PROBLEM, SOLVER,
               '''        if (out.state == State::satisfied) {
            out = Evaluation{State::undetermined, t.axis};
        }''', '''        out = Evaluation{State::undetermined, t.axis};''')
solver.noticed('findings: the first region of a finding is replaced by the last', VERIFY, SOLVER,
               '''            position = at->second;''', '''            position = at->second;
            int regions = v_.findings[position].regions;
            v_.findings[position] = finding;
            v_.findings[position].regions = regions;''')
solver.noticed('findings: no finding is recorded as it is made', VERIFY, SOLVER,
               '''        if (o_.keep_all_findings) {
            v_.all.push_back(finding);
        }
        // the identity''', '''        // the identity''')

# ---- further rules of the solver ----
solver.noticed('reach: what the outside provides is taken before the fallback', SOLVE, (SOLVER_SOLVE,) + SOLVER,
               '''        if (p.fallback[k] != none) {
            r.status = Status::delegated;
        } else if (p.provided[k]) {
            r.status = Status::imported;
        } else {''', '''        if (p.provided[k]) {
            r.status = Status::imported;
        } else if (p.fallback[k] != none) {
            r.status = Status::delegated;
        } else {''')
solver.noticed('rule: a candidate on an unset axis is dropped', SOLVE, SOLVER,
               '''        if (ev.state == State::contradicted) {
            continue;
        }
        if (ev.state == State::undetermined && split_mode) {
            return split_on(ev.axis);
        }''', '''        if (ev.state == State::undetermined && split_mode) {
            return split_on(ev.axis);
        }
        if (ev.state != State::satisfied) {
            continue;
        }''')
solver.noticed('eval: a point on an unset axis counts as chosen', PROBLEM, SOLVER,
               '''        if (out.state == State::satisfied) {
            out = Evaluation{State::undetermined, t.axis};
        }''', '''        continue;''')
solver.noticed('verify: the mutators are not marked as used', VERIFY, SOLVER,
               '''        for (Index m : r.mutators) {
            v_.used[static_cast<std::size_t>(m)] = true;
        }
''', '')
solver.noticed('verify: a key that fails does not count as reached', VERIFY, SOLVER,
               '''        v_.reached[static_cast<std::size_t>(key)] = true;
        if (r.status == Status::failed) {
            for (Issue& issue : r.issues) {
                report(Finding{std::move(issue), cube, *example, 0});
            }
            return;
        }
''', '''        if (r.status == Status::failed) {
            for (Issue& issue : r.issues) {
                report(Finding{std::move(issue), cube, *example, 0});
            }
            return;
        }
        v_.reached[static_cast<std::size_t>(key)] = true;
''')
solver.noticed('verify: a dependency is reached under every activation, not only where it is needed', VERIFY, SOLVER,
               '''        dependencies(c_, key, r, [&](Index dep) { add(dep, cube); });''',
               '''        dependencies(c_, key, r, [&](Index dep) { add(dep, Activation(cube.size(), unset)); });''')
solver.noticed('verify: an exclusion that may still apply forbids the whole partial activation', VERIFY, SOLVER,
               '''            if (eval(conjunction, cube).state == State::satisfied) {
                return true;
            }''', '''            if (eval(conjunction, cube).state != State::contradicted) {
                return true;
            }''')
solver.noticed('verify: an open axis of the more general activation covers nothing', VERIFY, SOLVER,
               '''        if (general[axis] != unset && general[axis] != specific[axis]) {''',
               '''        if (general[axis] != specific[axis]) {''')
solver.noticed('findings: two conflicts of one key with different candidates are one finding', VERIFY, SOLVER,
               '''        id.insert(id.end(), issue.bindings.begin(), issue.bindings.end());
''', '')
solver.noticed('verify: a negative budget is accepted', VERIFY, (SOLVER_VERIFY,) + SOLVER,
               '''    if (options.budget < 0) {''', '''    if (false) {''')
solver.noticed('verify: an exclusion with a point outside its axis is accepted', VERIFY, (SOLVER_VERIFY,) + SOLVER,
               '''            if (t.axis < 0 || static_cast<std::size_t>(t.axis) >= p.axes.size() || t.choice < 0 ||
                t.choice >= p.axes[static_cast<std::size_t>(t.axis)]) {''',
               '''            if (t.axis < 0 || static_cast<std::size_t>(t.axis) >= p.axes.size()) {''')
solver.noticed('compile: a definition of a set key is accepted', PROBLEM, (SOLVER_SOLVE,) + SOLVER,
               '''            if (p.is_set[key]) {
                errors.push_back("binding " + decimal(i) + " defines the set key " + decimal(b.key));
            }
''', '')
solver.noticed('compile: an element of a key that is not a set is accepted', PROBLEM, (SOLVER_SOLVE,) + SOLVER,
               '''            if (!p.is_set[key]) {
                errors.push_back("binding " + decimal(i) + " is an element of key " + decimal(b.key) + ", which is not a set");
            }
''', '')
solver.noticed('compile: a key that falls back to itself is accepted', PROBLEM, (SOLVER_SOLVE,) + SOLVER,
               '''        if (f != none && (!is_key(f) || static_cast<std::size_t>(f) == k)) {''',
               '''        if (f != none && !is_key(f)) {''')
solver.noticed('activation: a choice that its axis does not have is accepted', PROBLEM, (SOLVER_SOLVE,) + SOLVER,
               '''        if (choice != unset && (choice < 0 || choice >= p.axes[a])) {''',
               '''        if (choice != unset && choice < 0) {''')

# ---- a verification of nothing, and the budget of the searches for a permitted activation ----
solver.noticed('vacuous: a verdict of nothing verified is fine', VERIFY, (BOUNDS_TEST,) + SOLVER,
               '''    constexpr bool ok() const { return !incomplete && !vacuous && findings.empty(); }''',
               '''    constexpr bool ok() const { return !incomplete && findings.empty(); }''')
solver.noticed('vacuous: a verdict does not say that the exclusions forbid every activation', VERIFY,
               (BOUNDS_TEST,) + SOLVER,
               '''        v_.vacuous = !permitted(empty).has_value() && !search_exhausted_;''',
               '''        v_.vacuous = false;''')
solver.noticed('vacuous: a search that was cut short counts as one that found nothing', VERIFY,
               (BOUNDS_TEST,) + SOLVER,
               '''        v_.vacuous = !permitted(empty).has_value() && !search_exhausted_;''',
               '''        v_.vacuous = !permitted(empty).has_value();''')
solver.noticed('search: the budget of the searches is not enforced', VERIFY, (BOUNDS_TEST,) + SOLVER,
               '''                    if (searched_ >= search_budget_) {''', '''                    if (false) {''')
solver.noticed('search: one step more than the budget of the searches is taken', VERIFY,
               (BOUNDS_TEST,) + SOLVER,
               '''                    if (searched_ >= search_budget_) {''',
               '''                    if (searched_ > search_budget_) {''')
solver.noticed('search: a search that was cut short leaves the verdict complete', VERIFY,
               (BOUNDS_TEST,) + SOLVER,
               '''                        stopped_ = true;
                        v_.incomplete = true;
                        v_.search_exhausted = true;''', '''                        stopped_ = true;
                        v_.search_exhausted = true;''')
solver.noticed('search: a verdict does not say that it was the budget of the searches that ran out', VERIFY,
               (BOUNDS_TEST,) + SOLVER,
               '''                        v_.search_exhausted = true;
''', '')
solver.noticed('search: the budget of pairs ends the searches too', VERIFY, SOLVER,
               '''        if (search_exhausted_) {
            return std::nullopt;
        }''', '''        if (stopped_) {
            return std::nullopt;
        }''')
solver.noticed('unused: bindings are listed although a search was cut short while they were listed', VERIFY,
               (BOUNDS_TEST,) + SOLVER,
               '''            // the search for a permitted activation can exhaust its budget here as well
            if (stopped_) {
                v_.unused.clear();
            }
''', '')
solver.noticed('verify: a negative budget of the searches is accepted', VERIFY, (BOUNDS_TEST,) + SOLVER,
               '''    if (options.search_budget < 0) {''', '''    if (false) {''')

# ---------------------------------------------------------------------------------------------
# The translation of a module into a problem of the solver and of its answer into a plan:
# include/dicxx/planner.hpp.
# ---------------------------------------------------------------------------------------------

PLANNER = 'include/dicxx/planner.hpp'
MODULE = 'include/dicxx/module.hpp'

PLANNER_TEST = 'test_core_planner_test'
SUBCONTEXT_TEST = 'test_core_subcontext_test'
VERIFY_TEST = 'test_core_verify_test'
PRODUCE_TEST = 'test_core_produce_test'
OWNERSHIP_TEST = 'test_core_ownership_test'
MODULE_TEST = 'test_core_module_test'
STATIC_PLAN_TEST = 'test_core_static_plan_test'
STATIC_VERIFY_TEST = 'test_core_static_verify_test'
RUN_REFUSALS_TEST = 'test_core_run_refusals_test'
SANITIZER_TEST = 'test_core_sanitizer_test'
SMOKE_TEST = 'test_core_smoke_test'

AXIS_FORMS_TEST = 'test_core_axis_forms_test'
FACTORY_TEST = 'test_core_factory_test'
LIFETIME_TEST = 'test_core_subcontext_lifetime_test'
SHAPE_TEST = 'test_core_static_plan_shape_test'
CORPUS_API_TEST = 'test_core_corpus_api_test'
TRANSLATION_UNITS_TEST = 'test_core_translation_units'
SPELLING_TEST = 'test_core_spelling'
TYPE_ID_TEST = 'test_type_id'

planner = Group('planner', DEFAULT)

# ---- what the surroundings provide ----
planner.noticed('outside: the keys that a verification names as provided are ignored', PLANNER,
                (VERIFY_TEST, STATIC_VERIFY_TEST),
                '''        if (listed != nullptr && std::ranges::find(*listed, key) != listed->end()) {
            return true;
        }
''', '')
planner.noticed('outside: the parent locator is not asked', PLANNER, (PLANNER_TEST, PRODUCE_TEST, VERIFY_TEST),
                '''        return has != nullptr && has(locator, key);''', '''        return false;''')
planner.noticed('roots: a root that is given twice is two roots', PLANNER, (PLANNER_TEST,),
                '''    return seen.keys();''', '''    return keys;''')

# ---- scopes: the module of a subcontext inside the problem ----
planner.noticed('subcontext: a local dependency is taken from around the subcontext', PLANNER,
                (SUBCONTEXT_TEST, PLANNER_TEST),
                '''                if (scope.is_local(scoped.key) || scoped.key == scope.own) {''',
                '''                if (scoped.key == scope.own) {''')
planner.noticed('subcontext: the subcontext is not available inside itself', PLANNER, (SUBCONTEXT_TEST,),
                '''                if (scope.is_local(scoped.key) || scoped.key == scope.own) {''',
                '''                if (scope.is_local(scoped.key)) {''')
planner.noticed('subcontext: a key that the subcontext does not bind is not taken from around it', PLANNER,
                (SUBCONTEXT_TEST, PLANNER_TEST),
                '''                    const solver::Index parent = scope.parent;
                    fallback = key(parent, scoped.key);
''', '')
planner.noticed('subcontext: a key of a nested subcontext falls back to the module, not to the subcontext around it',
                PLANNER, (SUBCONTEXT_TEST,),
                '''                    const solver::Index parent = scope.parent;
                    fallback = key(parent, scoped.key);''', '''                    fallback = key(0, scoped.key);''')
planner.noticed('subcontext: what a run needs in the end is not what the binding of the subcontext needs', PLANNER,
                (SUBCONTEXT_TEST, PLANNER_TEST),
                '''                for (const Key& root : sub->roots()) {
                    sb.deps.push_back(key(opens, root));
                }
''', '')
planner.noticed('subcontext: the module of a subcontext is not translated', PLANNER, (SUBCONTEXT_TEST,),
                '''            if (sub != nullptr) {
                add(p, opens, sub->module);
            }
''', '')
planner.noticed('subcontext: a run with an extractor still needs the key of its result', MODULE, (SUBCONTEXT_TEST,),
                '''        if (extract.has_value()) {
            return extract->provider().dependencies();
        }
        return {result};''', '''        return {result};''')

# ---- sets, modifications, conditions ----
planner.noticed('sets: a declared set without elements is not a set', PLANNER, (PLANNER_TEST, PRODUCE_TEST),
                '''            case BindingKind::set:
                mark_set(k);
''', '''            case BindingKind::set:
''')
planner.noticed('sets: the step of a set carries its last declaration, not its first', PLANNER,
                (PLANNER_TEST, MODULE_TEST),
                '''                if (!declarations_[static_cast<std::size_t>(k)].has_value()) {
                    declarations_[static_cast<std::size_t>(k)] = b;
                }''', '''                declarations_[static_cast<std::size_t>(k)] = b;''')
planner.noticed('sets: the step of a set does not carry its declaration', PLANNER, (PLANNER_TEST, PRODUCE_TEST),
                '''                if (ki < declarations_.size()) {
                    step.binding = declarations_[ki];
                }
''', '')
planner.noticed('sets: the elements of a step are in the reverse order of their definition', PLANNER,
                (PLANNER_TEST, PRODUCE_TEST),
                '''                    step.elements.push_back(binding(e));''',
                '''                    step.elements.insert(step.elements.begin(), binding(e));''')
planner.noticed('modifications: the component that a modification receives counts as its dependency', PLANNER,
                (PLANNER_TEST, PRODUCE_TEST),
                '''                    if (b.kind() == BindingKind::modify && dep == b.key()) {
                        continue;
                    }
''', '')
planner.noticed('modifications: the step of a key does not carry its modifications', PLANNER,
                (PLANNER_TEST, PRODUCE_TEST),
                '''                for (solver::Index m : solution.mutators[ki]) {
                    step.modifications.push_back(binding(m));
                }
''', '')
planner.noticed('modifications: the modifications of a step are in the reverse order of their definition', PLANNER,
                (PLANNER_TEST, PRODUCE_TEST),
                '''                    step.modifications.push_back(binding(m));''',
                '''                    step.modifications.insert(step.modifications.begin(), binding(m));''')
planner.noticed('conditions: the conditions of the bindings are dropped', PLANNER, (PLANNER_TEST,),
                '''            sb.tags = points(b.tags());
''', '')

# ---- the order of the steps ----
planner.noticed('order: among the steps that are ready the one defined last comes first', PLANNER,
                (PLANNER_TEST, PRODUCE_TEST),
                '''            return pa != pb ? pa > pb : a > b;''', '''            return pa != pb ? pa < pb : a > b;''')
planner.noticed('order: what comes from outside is ordered after the bindings', PLANNER,
                (PLANNER_TEST, SUBCONTEXT_TEST),
                '''            priority[ki] = -1;
''', '''            priority[ki] = unbound_position;
''')
planner.noticed('order: a step is ready while one of its dependencies is still missing', PLANNER,
                (PLANNER_TEST, PRODUCE_TEST),
                '''                if (--waiting[static_cast<std::size_t>(d)] == 0) {''',
                '''                if (--waiting[static_cast<std::size_t>(d)] <= 1) {''')
planner.noticed('order: a key takes the place of its first binding, not of the binding that was selected', PLANNER,
                (CORPUS_API_TEST, PLANNER_TEST, PRODUCE_TEST),
                '''                if (solution.def[ki] != solver::none) {
                    priority[ki] = position_[static_cast<std::size_t>(solution.def[ki])];
                }
''', '')
planner.noticed('order: a key without a selected definition takes the place of its last binding', PLANNER,
                (CORPUS_API_TEST, PLANNER_TEST, PRODUCE_TEST),
                '''            if (first_[static_cast<std::size_t>(k)] == unbound_position) {
                first_[static_cast<std::size_t>(k)] = static_cast<int>(position);
            }''', '''            first_[static_cast<std::size_t>(k)] = static_cast<int>(position);''')
planner.noticed('order: of two keys from outside the one that the translation met last comes first', PLANNER,
                (PLANNER_TEST, SUBCONTEXT_TEST),
                '''            return pa != pb ? pa > pb : a > b;''', '''            return pa != pb ? pa > pb : a < b;''')

# ---- the steps of a plan ----
planner.noticed('subcontext: what the runs take from the module is not a dependency of the subcontext', PLANNER,
                (SUBCONTEXT_TEST, PLANNER_TEST),
                '''                        if (solution.status[static_cast<std::size_t>(k)] == solver::Status::delegated) {
                            add_dep(p.fallback[static_cast<std::size_t>(k)]);
                        }
''', '''                        static_cast<void>(k);
''')
planner.noticed('plan: a dependency that two bindings of a step need is listed twice', PLANNER,
                (CORPUS_API_TEST, PLANNER_TEST, SUBCONTEXT_TEST),
                '''                if (keys_[d].scope == scope && std::ranges::find(out, d) == out.end()) {''',
                '''                if (keys_[d].scope == scope) {''')
planner.noticed('subcontext: a local dependency is planned as an import', PLANNER, (SUBCONTEXT_TEST,),
                '''            if (status == solver::Status::imported && this_scope.is_local(step.key)) {''',
                '''            if (false && this_scope.is_local(step.key)) {''')
planner.noticed('subcontext: the step of a subcontext has no plan of its runs', PLANNER, (SUBCONTEXT_TEST,),
                '''                if (nested != solver::none) {
                    step.subplan = scope_plan(nested, activation, scopes_[static_cast<std::size_t>(nested)].roots, solution);
                }
''', '''                static_cast<void>(nested);
''')
planner.noticed('subcontext: the plan of the runs is made for the roots of the plan around it', PLANNER,
                (SUBCONTEXT_TEST,),
                '''scope_plan(nested, activation, scopes_[static_cast<std::size_t>(nested)].roots, solution);''',
                '''scope_plan(nested, activation, roots, solution);''')

# ---- the issues of a failed solution ----
planner.noticed('issue: the path to the key at fault is dropped', PLANNER, (PLANNER_TEST, VERIFY_TEST),
                '''        out.path = path_of(solution.path(found.key));
''', '')
planner.noticed('issue: the candidates of a conflict are not listed', PLANNER, (PLANNER_TEST, VERIFY_TEST),
                '''        for (solver::Index b : found.bindings) {
            out.bindings.push_back(binding(b));
        }
''', '')
planner.noticed('issue: the bindings that need a missing key are not listed', PLANNER, (PLANNER_TEST, VERIFY_TEST),
                '''            if (parent != solver::none) {
                asking(parent, child);''', '''            if (false && parent != solver::none) {
                asking(parent, child);''')
planner.noticed('issue: every binding of the key that needs a missing key is listed, also one that does not need it',
                PLANNER, (PLANNER_TEST, VERIFY_TEST),
                '''                if (std::ranges::find(deps, dep) != deps.end()) {''',
                '''                if (std::ranges::find(deps, dep) != deps.end() || true) {''')
planner.noticed('issue: the bindings of a cycle are not listed', PLANNER, (PLANNER_TEST, VERIFY_TEST),
                '''            for (std::size_t i = 0; i < found.cycle.size(); ++i) {
                asking(found.cycle[i], found.cycle[(i + 1) % found.cycle.size()]);
            }
''', '')
planner.noticed('issue: a cycle through a subcontext names a key twice where it falls back', PLANNER,
                (SUBCONTEXT_TEST, PLANNER_TEST, VERIFY_TEST),
                '''            out.cycle = path_of(found.cycle);''', '''            out.cycle = keys_of(found.cycle);''')
planner.noticed('issue: an open axis is not named', PLANNER, (PLANNER_TEST, VERIFY_TEST),
                '''            out.axis = text(axes_[static_cast<std::size_t>(found.axis)].axis_name());
''', '')
planner.noticed('issue: a modification without a binding is reported as a missing binding', PLANNER,
                (PLANNER_TEST, VERIFY_TEST),
                '''            out.kind = IssueKind::modification_without_binding;''',
                '''            out.kind = IssueKind::missing_binding;''')
planner.noticed('subcontext: a path names a key twice where it falls back', PLANNER, (SUBCONTEXT_TEST,),
                '''            if (out.empty() || out.back() != key) {''', '''            if (true) {''')
planner.noticed('subcontext: who needs a missing key is not looked for past a subcontext', PLANNER,
                (SUBCONTEXT_TEST,),
                '''            while (parent != solver::none && solution.status[static_cast<std::size_t>(parent)] == solver::Status::delegated) {''',
                '''            while (false && parent != solver::none) {''')
planner.noticed('report: an axis that a partial activation leaves open is given as a choice', PLANNER,
                (VERIFY_TEST, STATIC_VERIFY_TEST),
                '''            if (a[axis] != solver::unset) {
                choices.push_back(axes_[axis].with_index(a[axis]));
            }''', '''            choices.push_back(axes_[axis].with_index(a[axis]));''')

# ---- what planning refuses before it solves ----
planner.noticed('refusal: the activation is not checked', PLANNER, (PLANNER_TEST,),
                '''    if (!error.activation_errors.empty()) {''', '''    if (false) {''')
planner.noticed('refusal: the axes of the activation are not registered', PLANNER, (PLANNER_TEST, MODULE_TEST),
                '''    space.add(activation.choices());
''', '')
planner.noticed('refusal: a module with definition errors is planned', PLANNER, (PLANNER_TEST, MODULE_TEST),
                '''    if (!error.definition_errors.empty()) {''', '''    if (false) {''')
planner.noticed('refusal: axes that cannot be told apart do not stop planning', PLANNER, (MODULE_TEST, PLANNER_TEST),
                '''    error.definition_errors.insert(error.definition_errors.end(), space.errors().begin(), space.errors().end());
''', '')

# ---------------------------------------------------------------------------------------------
# Ownership: who keeps a component, at which address it is handed out, and when and in which
# order lives end. include/dicxx/locator.hpp, binding.hpp, provider.hpp, injector.hpp,
# subcontext.hpp.
# ---------------------------------------------------------------------------------------------

LOCATOR = 'include/dicxx/locator.hpp'
BINDING = 'include/dicxx/binding.hpp'
PROVIDER = 'include/dicxx/provider.hpp'
INJECTOR = 'include/dicxx/injector.hpp'
SUBCONTEXT = 'include/dicxx/subcontext.hpp'
FUNCTOID = 'include/dicxx/functoid.hpp'

ownership = Group('ownership', DEFAULT)

# ---- the end of a locator ----
ownership.noticed('close: releases run in the order of acquisition', LOCATOR, (PRODUCE_TEST, OWNERSHIP_TEST),
                  '''            Owned last = std::move(owned_.back());
            owned_.pop_back();''', '''            Owned last = std::move(owned_.front());
            owned_.erase(owned_.begin());''')
ownership.noticed('close: a release that throws stops the others', LOCATOR, (PRODUCE_TEST,),
                  '''                errors.push_back(ReleaseError{std::move(last.key), exception, describe_exception(exception)});
''', '''                errors.push_back(ReleaseError{std::move(last.key), exception, describe_exception(exception)});
                break;
''')
ownership.noticed('close: what a release throws is swallowed', LOCATOR, (PRODUCE_TEST, RUN_REFUSALS_TEST),
                  '''                std::exception_ptr exception = std::current_exception();
                errors.push_back(ReleaseError{std::move(last.key), exception, describe_exception(exception)});
''', '')
ownership.equivalent('close: a locator that is closed again goes through what it owns again', LOCATOR,
                     (PRODUCE_TEST,),
                     '''        if (closed_) {
            return errors;
        }
        closed_ = true;''', '''        closed_ = true;''',
                     'the first close empties the list of what the locator owns before it returns, so a second pass '
                     'over that list releases nothing and reports nothing.')
ownership.noticed('close: a closed locator does not count as closed', LOCATOR, (PRODUCE_TEST, SUBCONTEXT_TEST),
                  '''        closed_ = true;
''', '')
ownership.noticed('close: components are handed out after the locator was closed', LOCATOR, (PRODUCE_TEST,),
                  '''return state_ == nullptr || state_->closed() ? nullptr : state_->find(key); }''',
                  '''return state_ == nullptr ? nullptr : state_->find(key); }''')
ownership.noticed('release error: it does not name the key whose component was being made', LOCATOR,
                  (PRODUCE_TEST,),
                  '''    void making(const Key& key) { making_ = key; }''',
                  '''    void making(const Key& key) { static_cast<void>(key); }''')

# ---- a locator and its parent ----
ownership.noticed('parent: a child does not see the components of its parent', LOCATOR,
                  (PRODUCE_TEST, SUBCONTEXT_TEST),
                  '''        for (const LocatorState* at = this; at != nullptr; at = at->parent_) {''',
                  '''        for (const LocatorState* at = this; at != nullptr; at = nullptr) {''')
ownership.noticed('parent: a component of the parent hides the one that the locator made itself', LOCATOR,
                  (PRODUCE_TEST, SUBCONTEXT_TEST),
                  '''        for (const LocatorState* at = this; at != nullptr; at = at->parent_) {
            if (const std::int32_t index = at->index_.find(key); index >= 0) {
                return at->instances_[static_cast<std::size_t>(index)];
            }
        }
        return nullptr;''', '''        void* found = nullptr;
        for (const LocatorState* at = this; at != nullptr; at = at->parent_) {
            if (const std::int32_t index = at->index_.find(key); index >= 0) {
                found = at->instances_[static_cast<std::size_t>(index)];
            }
        }
        return found;''')
ownership.noticed('parent: the keys of a locator list what it imports', LOCATOR, (PRODUCE_TEST, SUBCONTEXT_TEST),
                  '''        case StepKind::local:
            return true;''', '''        case StepKind::local:
            break;''')
ownership.noticed('parent: a closed parent locator is accepted', INJECTOR, (PRODUCE_TEST,),
                  '''        if (parent_ != nullptr && parent_->closed()) {''', '''        if (false) {''')
ownership.noticed('parent: a missing import is found only when a step needs it', LOCATOR, (PRODUCE_TEST,),
                  '''            if (step.kind == StepKind::import && state->find(step.key) == nullptr) {''',
                  '''            if (false) {''')
ownership.noticed('parent: produce does not make the locator a child of the parent of the injector', INJECTOR,
                  (PRODUCE_TEST,),
                  '''        return detail::Executor::execute(plan, parent_, {});''',
                  '''        return detail::Executor::execute(plan, nullptr, {});''')

# ---- a step that fails ----
ownership.noticed('failure: what the release after a failed step throws is not reported', LOCATOR,
                  (PRODUCE_TEST,),
                  '''                std::vector<ReleaseError> cleanup = state->close();''',
                  '''                std::vector<ReleaseError> cleanup;''')
ownership.noticed('failure: the exception of a provider is not kept', LOCATOR, (PRODUCE_TEST, OWNERSHIP_TEST),
                  '''            try {
                ok = run(*state, step, at, failure);
            } catch (...) {
                failure.exception = std::current_exception();
                failure.message = describe_exception(failure.exception);''', '''            try {
                ok = run(*state, step, at, failure);
            } catch (...) {
                failure.message = describe_exception(std::current_exception());''')
ownership.noticed('failure: an element that cannot be made is left out of its set', LOCATOR, (PRODUCE_TEST,),
                  '''                void* made = call(state, element, nullptr, failure);
                if (made == nullptr) {
                    return false;
                }''', '''                void* made = call(state, element, nullptr, failure);
                if (made == nullptr) {
                    continue;
                }''')
ownership.noticed('failure: a provider that fails with an empty text has no description', LOCATOR,
                  (PRODUCE_TEST, OWNERSHIP_TEST),
                  '''        if (made == nullptr && failure.message.empty()) {
            failure.message = "the provider reported a failure without a description";
        }
''', '')
ownership.noticed('failure: the error value of a std::expected result is not kept', PROVIDER,
                  (PRODUCE_TEST, OWNERSHIP_TEST),
                  '''    if constexpr (std::copy_constructible<E>) {
        invocation.failure->error = error;
    }
''', '')
ownership.noticed('failure: a modification in place that fails is ignored', BINDING, (PRODUCE_TEST,),
                  '''            return provider.invoke(invocation, nullptr) ? invocation.arguments[0] : nullptr;''',
                  '''            provider.invoke(invocation, nullptr);
            return invocation.arguments[0];''')

# ---- modifications ----
ownership.noticed('modification: it does not receive the component as it is so far', LOCATOR,
                  (PRODUCE_TEST, PLANNER_TEST),
                  '''                component = call(state, modification, component, failure);''',
                  '''                component = call(state, modification, nullptr, failure);''')
ownership.noticed('modification: what a modification returns is dropped', LOCATOR, (PRODUCE_TEST,),
                  '''                component = call(state, modification, component, failure);
                if (component == nullptr) {
                    return false;
                }''', '''                if (call(state, modification, component, failure) == nullptr) {
                    return false;
                }''')
ownership.noticed('modification: only its first parameter receives the component as it is so far', LOCATOR,
                  (PRODUCE_TEST,),
                  '''            if (self != nullptr && params[i].key == binding.key()) {''',
                  '''            if (self != nullptr && i == 0) {''')

# ---- the address under which a component is handed out ----
ownership.noticed('address: an object made in place is handed out under the key of a base without adjustment',
                  BINDING, (OWNERSHIP_TEST,),
                  '''            keep(storage, object);
            K* component = object;
            return component;''', '''            keep(storage, object);
            return object;''')
ownership.noticed('address: an object that lives elsewhere is handed out under the key of a base without adjustment',
                  BINDING, (OWNERSHIP_TEST,),
                  '''            K* component = pointer;
            return component;''', '''            return pointer;''')
ownership.noticed('address: the pointee of a smart pointer is handed out under the key of a base without adjustment',
                  BINDING, (OWNERSHIP_TEST,),
                  '''            K* component = HandleTraits<S>::get(*handle);''',
                  '''            void* component = HandleTraits<S>::get(*handle);''')
ownership.noticed('address: the value of a resource is handed out under the key of a base without adjustment',
                  BINDING, (OWNERSHIP_TEST,),
                  '''            K* component = std::addressof(resource->value);
            return component;''', '''            return std::addressof(resource->value);''')

# ---- what a locator keeps and what it does not ----
ownership.noticed('kept: an object made in place is not destroyed with the locator', BINDING,
                  (OWNERSHIP_TEST, PRODUCE_TEST),
                  '''            keep(storage, object);
''', '')
ownership.noticed('kept: a smart pointer is not destroyed with the locator', BINDING, (OWNERSHIP_TEST,),
                  '''            keep(storage, handle);
''', '')
ownership.noticed('kept: a component that was converted from the result is not destroyed with the locator', BINDING,
                  (OWNERSHIP_TEST, PRODUCE_TEST),
                  '''            keep(storage, component);
''', '')
ownership.noticed('kept: an object that lives elsewhere is destroyed with the locator', BINDING,
                  (OWNERSHIP_TEST, PRODUCE_TEST),
                  '''            K* component = pointer;
            return component;''', '''            keep(storage, pointer);
            K* component = pointer;
            return component;''')
ownership.noticed('kept: what a composed provider held between two steps is not destroyed', PROVIDER,
                  (OWNERSHIP_TEST, PRODUCE_TEST),
                  '''        if (constructed_) {
            std::destroy_at(get());
        }
''', '')
ownership.noticed('null: a provider that returns a null pointer fails without saying so', BINDING,
                  (OWNERSHIP_TEST,),
                  '''            if (pointer == nullptr) {
                fail(invocation, "the provider returned a null pointer");
                return nullptr;
            }
''', '')
ownership.noticed('null: a provider that returns a null smart pointer fails without saying so', BINDING,
                  (OWNERSHIP_TEST,),
                  '''            if (component == nullptr) {
                fail(invocation, "the provider returned a null pointer");
            }
''', '')

# ---- resources ----
ownership.noticed('resource: the release function does not run', BINDING, (PRODUCE_TEST, OWNERSHIP_TEST),
                  '''            storage.own(resource, [](void* kept) {
                S* r = static_cast<S*>(kept);
                if (r->release) {
                    r->release(r->value);
                }
            });
''', '')
ownership.noticed('resource: the value is destroyed before its release function runs', BINDING,
                  (PRODUCE_TEST, OWNERSHIP_TEST),
                  '''            storage.own(resource, [](void* kept) { destroy(static_cast<S*>(kept)); });
            storage.own(resource, [](void* kept) {
                S* r = static_cast<S*>(kept);
                if (r->release) {
                    r->release(r->value);
                }
            });
''', '''            storage.own(resource, [](void* kept) {
                S* r = static_cast<S*>(kept);
                if (r->release) {
                    r->release(r->value);
                }
            });
            storage.own(resource, [](void* kept) { destroy(static_cast<S*>(kept)); });
''')
ownership.noticed('resource: a release function that throws keeps its value from being destroyed', BINDING,
                  (PRODUCE_TEST, OWNERSHIP_TEST),
                  '''            storage.own(resource, [](void* kept) { destroy(static_cast<S*>(kept)); });
            storage.own(resource, [](void* kept) {
                S* r = static_cast<S*>(kept);
                if (r->release) {
                    r->release(r->value);
                }
            });
''', '''            storage.own(resource, [](void* kept) {
                S* r = static_cast<S*>(kept);
                if (r->release) {
                    r->release(r->value);
                }
                destroy(r);
            });
''')
ownership.noticed('resource: a resource without a release function is released all the same', BINDING,
                  (PRODUCE_TEST, OWNERSHIP_TEST),
                  '''                if (r->release) {
                    r->release(r->value);
                }''', '''                r->release(r->value);''')

# ---- the memory of a locator ----
ownership.noticed('arena: every component is aligned like a byte', LOCATOR, (OWNERSHIP_TEST,),
                  '''        alignment = std::max(alignment, sanitizer_alignment);''',
                  '''        alignment = sanitizer_alignment;''')
ownership.noticed('arena: an alignment beyond that of std::max_align_t is not honoured', LOCATOR, (OWNERSHIP_TEST,),
                  '''        alignment = std::max(alignment, sanitizer_alignment);''',
                  '''        alignment = std::min(std::max(alignment, sanitizer_alignment), alignof(std::max_align_t));''')
ownership.noticed('arena: an address is rounded down to the alignment, into the component before', LOCATOR,
                  (OWNERSHIP_TEST, PRODUCE_TEST),
                  '''        const std::uintptr_t address = (base + offset + alignment - 1) / alignment * alignment;''',
                  '''        const std::uintptr_t address = (base + offset) / alignment * alignment;''')
ownership.noticed('arena: a component that does not fit the rest of a chunk is put there all the same', LOCATOR,
                  (OWNERSHIP_TEST, PRODUCE_TEST),
                  '''        if (chunks_.empty() || offset + size > chunks_.back().size) {''',
                  '''        if (chunks_.empty() || offset >= chunks_.back().size) {''')
ownership.noticed('arena: a component larger than a chunk gets a chunk of the usual size', LOCATOR,
                  (OWNERSHIP_TEST,),
                  '''            const std::size_t capacity = std::max(chunk_size, size + alignment + sanitizer_gap);''',
                  '''            const std::size_t capacity = chunk_size;''')
ownership.noticed('arena: the chunk of a large component has no room for its alignment', LOCATOR, (OWNERSHIP_TEST,),
                  '''            const std::size_t capacity = std::max(chunk_size, size + alignment + sanitizer_gap);''',
                  '''            const std::size_t capacity = std::max(chunk_size, size + sanitizer_gap);''')

# ---- a run: Injector::run and Subcontext::run ----
ownership.noticed('null: a run calls a function that is null', INJECTOR, (RUN_REFUSALS_TEST, PRODUCE_TEST),
                  '''        if (auto refusal = detail::faulty_function(call.provider(), "the function of the run")) {
            return Result(std::unexpected(std::move(*refusal)));
        }
''', '')
ownership.noticed('null: a run of a subcontext calls a function that is null', SUBCONTEXT, (SUBCONTEXT_TEST,),
                  '''        if (!call.provider().defects().empty()) {
            return Result(std::unexpected(refused(detail::join(call.provider().defects(), "; "))));
        }
''', '')
ownership.noticed('null: a functoid made from a null pointer to a function has no defect', FUNCTOID,
                  (RUN_REFUSALS_TEST, SUBCONTEXT_TEST),
                  '''            if (callable == nullptr) {''', '''            if (callable == nullptr && false) {''')
ownership.noticed('run: what the release of the components throws is dropped', INJECTOR,
                  (RUN_REFUSALS_TEST, PRODUCE_TEST, SUBCONTEXT_TEST),
                  '''    std::vector<ReleaseError> release_errors = locator.close();''',
                  '''    std::vector<ReleaseError> release_errors;
    static_cast<void>(locator);''')
ownership.noticed('run: when the function fails, what the release threw is dropped', INJECTOR,
                  (RUN_REFUSALS_TEST, PRODUCE_TEST, SUBCONTEXT_TEST),
                  '''        return std::unexpected(RunError{std::move(failure), std::move(release_errors)});''',
                  '''        return std::unexpected(RunError{std::move(failure), {}});''')
ownership.noticed('run: a release that throws hides the error of the function', INJECTOR,
                  (RUN_REFUSALS_TEST, PRODUCE_TEST, SUBCONTEXT_TEST),
                  '''    if (!ok) {
        return std::unexpected(RunError{std::move(failure), std::move(release_errors)});
    }
    if (!release_errors.empty()) {
        return std::unexpected(RunError{std::move(release_errors), {}});
    }''', '''    if (!release_errors.empty()) {
        return std::unexpected(RunError{std::move(release_errors), {}});
    }
    if (!ok) {
        return std::unexpected(RunError{std::move(failure), {}});
    }''')
ownership.noticed('run: a release that throws after the function succeeded is not an error', INJECTOR,
                  (RUN_REFUSALS_TEST, PRODUCE_TEST, SUBCONTEXT_TEST),
                  '''    if (!release_errors.empty()) {
        return std::unexpected(RunError{std::move(release_errors), {}});
    }
''', '')
ownership.noticed('run: the value of the function is not destroyed after it was moved out', INJECTOR,
                  (PRODUCE_TEST, SUBCONTEXT_TEST),
                  '''    if (ok) {
        value.mark_constructed();
    }
''', '')
ownership.noticed('run: a function that returns a reference is not refused in the words of the library', INJECTOR,
                  ('run.misuse.control', 'run.misuse.returns_a_reference'),
                  '''    static_assert(returnable<X>,
                  "dicxx: a function that is run with components''', '''    static_assert(returnable<X> || true,
                  "dicxx: a function that is run with components''')

# ---- the runs of a subcontext ----
ownership.noticed('subcontext: a local dependency that is not declared is accepted', SUBCONTEXT, (SUBCONTEXT_TEST,),
                  '''            if (!declared) {''', '''            if (false && !declared) {''')
ownership.noticed('subcontext: a local dependency that is given twice is accepted', SUBCONTEXT, (SUBCONTEXT_TEST,),
                  '''                if (earlier.key == given.key) {''', '''                if (false && earlier.key == given.key) {''')
ownership.noticed('subcontext: a local dependency that is not given is found missing by a provider', SUBCONTEXT,
                  (SUBCONTEXT_TEST,),
                  '''            if (!given) {''', '''            if (false && !given) {''')
ownership.noticed('subcontext: the function of a run may take other components than the one the run makes',
                  SUBCONTEXT, (SUBCONTEXT_TEST,),
                  '''        if (params.size() != 1 || params[0].key != key_of<T>()) {''',
                  '''        if (params.empty()) {''')
ownership.equivalent('subcontext: runs are children of the parent of the locator that holds the subcontext', SUBCONTEXT,
                     (SUBCONTEXT_TEST, LIFETIME_TEST),
                     '''detail::Executor::execute(*core_->plan, core_->parent, presets);''',
                     '''detail::Executor::execute(*core_->plan, core_->parent->parent(), presets);''',
                     'what a run takes from around it was looked up when the subcontext was made and is put into the '
                     'table of the run before its first step, like what the caller gives: every key that a run looks up '
                     'is in its own table, so no lookup goes on to the parent, and nothing else asks whose child a run is.')
ownership.noticed('subcontext: what the release after a failed extractor throws is dropped', SUBCONTEXT,
                  (LIFETIME_TEST, SUBCONTEXT_TEST),
                  '''                extracted.error().cleanup = produced->close();
''', '')
ownership.noticed('subcontext: what an extractor throws leaves the run as an exception', LOCATOR,
                  (LIFETIME_TEST, SUBCONTEXT_TEST),
                  '''        try {
            made = call(state, extractor, nullptr, failure);
        } catch (...) {
            failure.exception = std::current_exception();
            failure.message = describe_exception(failure.exception);
        }
        if (made == nullptr) {''', '''        made = call(state, extractor, nullptr, failure);
        if (made == nullptr) {''')
ownership.noticed('subcontext: the exception of an extractor is not kept', LOCATOR, (LIFETIME_TEST, SUBCONTEXT_TEST),
                  '''        } catch (...) {
            failure.exception = std::current_exception();
            failure.message = describe_exception(failure.exception);
        }
        if (made == nullptr) {''', '''        } catch (...) {
            failure.message = describe_exception(std::current_exception());
        }
        if (made == nullptr) {''')
ownership.noticed('subcontext: a run produces the component of the key although an extractor is given', SUBCONTEXT,
                  (SUBCONTEXT_TEST,),
                  '''        if (definition.extract.has_value()) {
            // the extractor makes''', '''        if (definition.extract.has_value() && false) {
            // the extractor makes''')
ownership.noticed('run: what the caller gives for a key stays in the place of the component that the run makes for it',
                  LOCATOR, (SUBCONTEXT_TEST,),
                  '''        if (is_new) {
            instances_.push_back(component);
        } else {
            instances_[static_cast<std::size_t>(index)] = component;
        }''', '''        if (is_new) {
            instances_.push_back(component);
        }
        static_cast<void>(index);''')
ownership.noticed('subcontext: what the extractor acquires is released under the key of the last step', LOCATOR,
                  (LIFETIME_TEST, SUBCONTEXT_TEST),
                  '''        state.making(extractor.key());
''', '')

# ---- the life of a subcontext ----
ownership.noticed('subcontext: a run is accepted after the life of the subcontext has ended', SUBCONTEXT,
                  (LIFETIME_TEST, SANITIZER_TEST),
                  '''        if (!core_->alive) {''', '''        if (false && !core_->alive) {''')
ownership.noticed('subcontext: its life does not end when its turn comes among the components of its locator',
                  LOCATOR, (LIFETIME_TEST, SANITIZER_TEST),
                  '''                state.own(core, [](void* ended) { static_cast<SubcontextCore*>(ended)->alive = false; });
''', '')
ownership.noticed('subcontext: a subcontext that is used inside its own module is looked up before it is there',
                  LOCATOR, (SUBCONTEXT_TEST, LIFETIME_TEST),
                  '''            void* component = step.key == self_key ? self : state.find(step.key);''',
                  '''            void* component = step.key == self_key && false ? self : state.find(step.key);''')
ownership.noticed('subcontext: the function of a run receives the component of the key, not what the extractor made',
                  SUBCONTEXT, (LIFETIME_TEST, SUBCONTEXT_TEST),
                  '''        return detail::call_with_components(call, std::move(*produced), state, &made);''',
                  '''        return detail::call_with_components(call, std::move(*produced), state, nullptr);''')
ownership.noticed('failure: a failure before anything was made names a component that has no type', LOCATOR,
                  (PRODUCE_TEST, LIFETIME_TEST),
                  '''        if (key.type) {
            out = "cannot make " + key.to_string();''', '''        if (key.type || true) {
            out = "cannot make " + key.to_string();''')
ownership.noticed('kept: the pointee of a unique_ptr ends in the destructor of the pointer, which must not throw',
                  BINDING, (OWNERSHIP_TEST,),
                  '''    if (auto pointee = handle->release()) {
        if constexpr (!deleted_by_the_library<U, D>()) {
            handle->get_deleter()(pointee);
        } else if constexpr (std::is_array_v<U>) {
            delete[] pointee;
        } else {
            delete pointee;
        }
    }
''', '')
ownership.noticed('resource: what was acquired is not released when its release function cannot be kept', MODULE,
                  (OWNERSHIP_TEST,),
                  '''                    } catch (...) {
                        release(value);
                        throw;
                    }
                };''', '''                    } catch (...) {
                        throw;
                    }
                };''')
ownership.noticed('resource: the value is moved to its place before the release function is copied', MODULE,
                  (OWNERSHIP_TEST,),
                  '''                detail::MoveOnlyFunction<void(V&)> on_close = copy_of_release();
                return Resource<V>{std::move(value), std::move(on_close)};''',
                  '''                return Resource<V>{std::move(value), copy_of_release()};''')

# ---- what only the sanitizers see: built and run with the preset `sanitize` ----
sanitized = Group('ownership', SANITIZE)

sanitized.noticed('sanitizer: no marked bytes separate two components', LOCATOR,
                  (SANITIZER_TEST, 'sanitizer.use_after_close'),
                  '''        std::size_t offset = aligned(used_ + sanitizer_gap, alignment);''',
                  '''        std::size_t offset = aligned(used_, alignment);''')
sanitized.noticed('sanitizer: the bytes of a fresh chunk are not marked', LOCATOR,
                  (SANITIZER_TEST, 'sanitizer.use_after_close'),
                  '''            mark_unusable(chunks_.back().memory.get(), capacity);
''', '')
sanitized.noticed('sanitizer: the bytes of a destroyed component stay usable', BINDING,
                  (SANITIZER_TEST, 'sanitizer.use_after_close'),
                  '''        ~Mark() { mark_unusable(memory, sizeof(T)); }''',
                  '''        ~Mark() { static_cast<void>(memory); }''')
sanitized.noticed('sanitizer: a component may start inside a unit of eight bytes', LOCATOR,
                  (SANITIZER_TEST, OWNERSHIP_TEST),
                  '''        alignment = std::max(alignment, sanitizer_alignment);
''', '')
sanitized.noticed('kept: the set itself is not destroyed with the locator', BINDING,
                  (PRODUCE_TEST, OWNERSHIP_TEST),
                  '''    storage.own(set, [](void* object) { destroy(static_cast<Set<T>*>(object)); });
''', '')
sanitized.noticed('sanitizer: a component without a destructor stays readable after its locator ended', BINDING,
                  (SANITIZER_TEST,),
                  '''    } else if constexpr (sanitizer_gap != 0) {
        // Nothing is run for it. Under AddressSanitizer its life ends in its turn all the same:
        // its bytes are marked, so that a read after the locator was closed is reported.
        storage.own(object, [](void* kept) { mark_unusable(kept, sizeof(T)); });
    }''', '''    }''')

# ---- what only ThreadSanitizer sees: built and run with the preset `tsan` ----
# A run that looks up what it imports in the locator around it finds the same components. But it
# reads a table that the thread which produces the application may still be writing, and only the
# sanitizer says so.
raced = Group('ownership', TSAN)

raced.noticed('subcontext: a run looks up what it imports in the locator around it, every time', SUBCONTEXT,
              (LIFETIME_TEST,),
              '''        // what the plan imports was looked up when the subcontext was made
        std::size_t import = 0;
        for (const Step& step : core_->plan->steps()) {
            if (step.kind == StepKind::import) {
                presets.push_back(detail::Executor::Preset{step.key, core_->imports[import++]});
            }
        }
''', '')

# ---------------------------------------------------------------------------------------------
# Definitions: what an axis, a condition, a binding and a module may say.
# include/dicxx/axis.hpp and module.hpp, and the defects that provider.hpp and subcontext.hpp add.
# ---------------------------------------------------------------------------------------------

AXIS = 'include/dicxx/axis.hpp'

# A compile-failure test passes when the compiler prints the words of the library. Its control,
# which must build and pass first, tells a change that the test notices from one that does not
# compile at all.
MODULE_MISUSE_CONTROL = 'core.module.misuse.control'
FUNCTOID_EXTRACTION_TEST = 'test_functoid_extraction'
FUNCTOID_COMBINATORS_TEST = 'test_functoid_combinators'

definitions = Group('definitions', DEFAULT)

# ---- an enumeration as an axis ----
definitions.noticed('axis: an enumeration without enumerators is accepted', AXIS,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.axis_without_choices'),
                    '''    if (values.empty()) {
        return false;
    }
''', '')
definitions.noticed('axis: two enumerators with one value are accepted', AXIS,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.axis_with_one_value_twice'),
                    '''if (values[i] == values[j] || std::string_view(descriptor.choices[i]) == std::string_view(descriptor.choices[j])) {''',
                    '''if (std::string_view(descriptor.choices[i]) == std::string_view(descriptor.choices[j])) {''')
definitions.noticed('axis: two choices with one name are accepted', AXIS,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.axis_with_one_name_twice'),
                    '''if (values[i] == values[j] || std::string_view(descriptor.choices[i]) == std::string_view(descriptor.choices[j])) {''',
                    '''if (values[i] == values[j] || descriptor.choices.size() != values.size()) {''')
definitions.noticed('axis: a colon in a name is accepted', AXIS,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.axis_name_with_a_colon'),
                    r'''    return c == ':' || c == ',' || c == ' ' ||''', r'''    return c == ',' || c == ' ' ||''')
definitions.noticed('axis: a comma in a name is accepted', AXIS,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.choice_name_with_a_comma'),
                    r'''    return c == ':' || c == ',' || c == ' ' ||''', r'''    return c == ':' || c == ' ' ||''')
definitions.noticed('axis: a space in a name is accepted', AXIS,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.axis_name_with_a_space'),
                    r'''    return c == ':' || c == ',' || c == ' ' ||''', r'''    return c == ':' || c == ',' ||''')
definitions.noticed('axis: a tab in a name is accepted', AXIS,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.choice_name_with_a_tab'),
                    r'''c == ' ' || c == '\t' || c == '\n' ''', r'''c == ' ' || c == '\n' ''')
definitions.noticed('axis: a line break in a name is accepted', AXIS,
                    (AXIS_FORMS_TEST, MODULE_MISUSE_CONTROL, 'core.module.misuse.axis_name_with_a_line_break',
                     'core.module.misuse.choice_name_with_a_carriage_return'),
                    r'''c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r';''', r'''c == '\t';''')
definitions.noticed('axis: the names of the choices may contain what separates', AXIS,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.choice_name_with_a_comma'),
                    '''    return plain(descriptor.name) && std::ranges::all_of(descriptor.choices, plain);''',
                    '''    return plain(descriptor.name);''')
definitions.noticed('axis: the name of the axis may contain what separates', AXIS,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.axis_name_with_a_colon'),
                    '''    return plain(descriptor.name) && std::ranges::all_of(descriptor.choices, plain);''',
                    '''    return std::ranges::all_of(descriptor.choices, plain);''')
definitions.noticed('axis: the name that dicxx::named gives is ignored', AXIS, (MODULE_TEST,),
                    r'''    return annotated[0] != '\0' ? annotated :''', r'''    return annotated[0] != '\0' && false ? annotated :''')

# ---- choices and conditions ----
definitions.noticed('choice: a value that is not an enumerator is the first choice of its axis', AXIS,
                    (MODULE_TEST, PLANNER_TEST),
                    '''    std::int32_t index_ = not_a_choice;''', '''    std::int32_t index_ = 0;''')
definitions.noticed('choice: the index after the last choice of an axis is a choice', AXIS, (MODULE_TEST, PLANNER_TEST),
                    '''static_cast<std::size_t>(index) < descriptor_->choices.size();''',
                    '''static_cast<std::size_t>(index) <= descriptor_->choices.size();''')
definitions.noticed('choices: two choices of one axis in one condition are accepted', AXIS,
                    (MODULE_TEST, PLANNER_TEST),
                    '''            if (choices[j].index() != c.index()) {''',
                    '''            if (false && choices[j].index() != c.index()) {''')
definitions.noticed('choices: a value that is not an enumerator is accepted', AXIS, (MODULE_TEST, PLANNER_TEST),
                    r'''        if (!c.valid()) {
            defects.push_back((c.index() == Choice::excluded_choice ? std::string("an enumerator that is marked dicxx::no_choice")
                                                                    : std::string("a value that is not an enumerator")) +
                              " was given as a choice of the axis \"" + text(c.axis_name()) + "\"");
            continue;
        }
''', '')
definitions.noticed('choices: the default Choice is taken for a value that is not an enumerator', AXIS,
                    (PLANNER_TEST, MODULE_TEST),
                    '''        if (!c.axis()) {
            defects.push_back("the default Choice is not a choice of any axis");
            continue;
        }
''', '')
definitions.noticed('choices: a choice is compared with every earlier choice of its axis, not with the latest', AXIS,
                    (MODULE_TEST,),
                    '''            }
            break;
        }
    }
    return defects;''', '''            }
        }
    }
    return defects;''')
definitions.noticed('choices: a choice is compared with an earlier value that is not an enumerator', AXIS,
                    (MODULE_TEST, PLANNER_TEST),
                    '''            if (choices[j].axis() != c.axis() || !choices[j].valid()) {''',
                    '''            if (choices[j].axis() != c.axis()) {''')
definitions.noticed('choices: a condition is printed in the order given, not sorted', AXIS, (MODULE_TEST, PLANNER_TEST),
                    '''    std::ranges::sort(parts);
''', '')
definitions.noticed('activation: with keeps the earlier choice of the axis', AXIS, (MODULE_TEST,),
                    '''            if (c.axis() != choice.axis()) {
                out.push_back(c);
            }''', '''            out.push_back(c);''')

# ---- the axes of a module ----
definitions.noticed('axes: two enumerations with one axis name are accepted', MODULE, (MODULE_TEST,),
                    '''                if (known.axis_name() == c.axis_name()) {''',
                    '''                if (false && known.axis_name() == c.axis_name()) {''')
definitions.noticed('axes: an axis is registered again by every choice that mentions it', MODULE,
                    (MODULE_TEST, PLANNER_TEST),
                    '''            if (!c.axis() || index_of(c.axis()) != none) {''', '''            if (!c.axis()) {''')
definitions.noticed('axes: a clash of names is reported at the first of the two enumerations', MODULE,
                    (MODULE_TEST,),
                    '''errors_.push_back(DefinitionError{Key(), c.axis_origin(),''',
                    '''errors_.push_back(DefinitionError{Key(), known.axis_origin(),''')
definitions.noticed('validate: axes that cannot be told apart are not reported', MODULE, (MODULE_TEST,),
                    '''        errors.insert(errors.end(), space.errors().begin(), space.errors().end());
''', '')

# ---- what a binding says ----
definitions.noticed('seal: the defects of a provider are not defects of its binding', MODULE,
                    (RUN_REFUSALS_TEST, MODULE_TEST, PLANNER_TEST),
                    '''    if (data.provider.has_value()) {
        for (const std::string& defect : data.provider->defects()) {
            data.defects.push_back(defect);
        }
    }
''', '')
definitions.noticed('seal: the condition of a binding is not checked', MODULE, (MODULE_TEST, PLANNER_TEST),
                    '''    for (std::string& defect : of_choices) {
        data.defects.push_back(std::move(defect));
    }
''', '')
definitions.noticed('seal: a choice that is given twice is two tags', MODULE, (MODULE_TEST, PLANNER_TEST),
                    '''    data.tags = unique_choices(data.tags);
''', '')
definitions.noticed('validate: the defects of a binding are not reported', MODULE, (MODULE_TEST, PLANNER_TEST),
                    '''        for (const std::string& defect : b.defects()) {
            errors.push_back(DefinitionError{b.key(), b.origin(), defect});
        }
''', '')
definitions.noticed('validate: the definition errors of the module of a subcontext are not reported', MODULE,
                    (SUBCONTEXT_TEST,),
                    '''            std::vector<DefinitionError> nested = sub->module.definition_errors(space);
            errors.insert(errors.end(), nested.begin(), nested.end());''',
                    '''            sub->module.definition_errors(space);''')
definitions.noticed('subcontext: the defects of the extractor are not defects of the binding', SUBCONTEXT,
                    (SUBCONTEXT_TEST,),
                    '''        if (definition.extract.has_value()) {
            for (const std::string& defect : definition.extract->defects()) {
                data.defects.push_back("extract_with: " + defect);
            }
        }
''', '')
definitions.noticed('annotate_arg: the position after the last parameter is accepted', PROVIDER,
                    (FUNCTOID_EXTRACTION_TEST, FUNCTOID_COMBINATORS_TEST, MODULE_TEST, PLANNER_TEST),
                    '''        if (index >= params.size()) {''', '''        if (index > params.size()) {''')
definitions.noticed('annotate_arg: an empty name is accepted', PROVIDER,
                    (FUNCTOID_EXTRACTION_TEST, FUNCTOID_COMBINATORS_TEST, MODULE_TEST),
                    '''        } else if (argument_name.empty()) {''', '''        } else if (false) {''')
definitions.noticed('annotate_arg: an added dependency is given a name', PROVIDER,
                    (FUNCTOID_EXTRACTION_TEST, FUNCTOID_COMBINATORS_TEST, MODULE_TEST),
                    '''        } else if (params[index].kind == ParamKind::unused) {''', '''        } else if (false) {''')
definitions.noticed('annotate_type: several parameters of the type are accepted', PROVIDER,
                    (FUNCTOID_EXTRACTION_TEST, FUNCTOID_COMBINATORS_TEST, MODULE_TEST),
                    '''        if (hits != 1) {''', '''        if (hits == 0) {''')

# ---- kinds of bindings of one key ----
definitions.noticed('kinds: a key bound as a set and as a single component is accepted', MODULE, (MODULE_TEST,),
                    '''        if (const std::int32_t single = first[k][0]; single != none) {''',
                    '''        if (const std::int32_t single = first[k][0]; single != none && false) {''')
definitions.noticed('kinds: a modification of a set is accepted', MODULE, (MODULE_TEST,),
                    '''        if (const std::int32_t modified = first[k][2]; modified != none) {''',
                    '''        if (const std::int32_t modified = first[k][2]; modified != none && false) {''')

# ---- composition and overriding ----
definitions.noticed('module: a definition that reaches a module twice is two bindings', MODULE, (MODULE_TEST,),
                    '''            if (seen.insert(b).second) {
                out.bindings_.push_back(b);
            }
        }
    };''', '''            out.bindings_.push_back(b);
        }
    };''')
definitions.noticed('override: what is overridden is kept', MODULE, (MODULE_TEST,),
                    '''            if (b.defects().empty() && !overriding.contains(b) && replaceable && replaced.contains(b.key())) {''',
                    '''            if (false && replaceable) {''')
definitions.noticed('override: the modifications and the elements of an overridden key are dropped', MODULE,
                    (MODULE_TEST,),
                    '''            const bool replaceable = b.kind() == BindingKind::make || b.kind() == BindingKind::set;''',
                    '''            const bool replaceable = true;''')
definitions.noticed('override: the declaration of a set is not replaced', MODULE, (MODULE_TEST,),
                    '''            const bool replaceable = b.kind() == BindingKind::make || b.kind() == BindingKind::set;''',
                    '''            const bool replaceable = b.kind() == BindingKind::make;''')
definitions.noticed('override: a faulty definition is dropped', MODULE, (MODULE_TEST,),
                    '''            if (b.defects().empty() && !overriding.contains(b) && replaceable && replaced.contains(b.key())) {''',
                    '''            if (!overriding.contains(b) && replaceable && replaced.contains(b.key())) {''')
definitions.noticed('override: overriding twice moves the overriding definitions', MODULE, (MODULE_TEST,),
                    '''            if (b.defects().empty() && !overriding.contains(b) && replaceable && replaced.contains(b.key())) {''',
                    '''            if (b.defects().empty() && replaceable && replaced.contains(b.key())) {''')
definitions.noticed('override: a modification or an element of the overriding module replaces the bindings of its key',
                    MODULE, (MODULE_TEST,),
                    '''            if (b.kind() == BindingKind::make || b.kind() == BindingKind::set) {
                replaced.insert(b.key());''', '''            if (true) {
                replaced.insert(b.key());''')
definitions.noticed('override: a definition that both modules have is taken twice', MODULE, (MODULE_TEST,),
                    '''            if (seen.insert(b).second) {
                out.bindings_.push_back(b);
            }
        }
        return out;''', '''            out.bindings_.push_back(b);
        }
        return out;''')

# ---- the definitions of the DSL ----
definitions.noticed('alias: an alias loses the condition of its binding', MODULE, (MODULE_TEST, PLANNER_TEST),
                    '''            reference.tags = draft_.tags;
''', '')
definitions.noticed('alias: an alias that is the key itself is accepted', MODULE, (MODULE_TEST,),
                    '''            if (alias.key == draft_.key) {''', '''            if (false && alias.key == draft_.key) {''')
definitions.noticed('modify: the first parameter of a modification is not tied to the name of its key', MODULE,
                    (MODULE_TEST, PRODUCE_TEST),
                    '''            renamed[0].key = data.key;
''', '')
definitions.noticed('modify: a modification whose first parameter does not take the component is accepted', MODULE,
                    (MODULE_TEST,),
                    '''        } else if (params[0].kind != ParamKind::dependency || params[0].key.type != type_id<K>()) {''',
                    '''        } else if (false) {''')
definitions.noticed('set: tagging the last element changes the identity of the elements before it', MODULE,
                    (MODULE_TEST,),
                    '''        std::vector<Binding> kept(this->elements_.begin(), this->elements_.end() - 1);''',
                    '''        std::vector<Binding> kept;''')
definitions.noticed('set: tagged puts its condition on every element, not on the one added last', MODULE,
                    (MODULE_TEST, PLANNER_TEST),
                    '''        detail::add_tags(elements.back(), choices...);
        // the declaration and the elements before the last stay what they are
        std::vector<Binding> kept(this->elements_.begin(), this->elements_.end() - 1);''',
                    '''        for (detail::BindingData& element : elements) {
            detail::add_tags(element, choices...);
        }
        std::vector<Binding> kept;''')
definitions.noticed('set: naming a set leaves its elements under the key without the name', MODULE,
                    (MODULE_TEST, PLANNER_TEST),
                    '''        for (detail::BindingData& e : elements) {
            e.key = declaration.key;
        }
''', '')
definitions.noticed('set: every element that is added declares the set anew', MODULE, (MODULE_TEST,),
                    '''        return ElementDsl<T>(declaration_draft_, std::move(elements), declaration_, elements_);''',
                    '''        return ElementDsl<T>(declaration_draft_, std::move(elements), std::nullopt, elements_);''')
definitions.noticed('from_resource: a release function for another type is not refused in the words of the library',
                    MODULE,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.release_of_another_type', 'ownership.misuse.control',
                     'ownership.misuse.release_of_another_type'),
                    '''        static_assert(std::is_object_v<V> && std::invocable<const Release&, V&>,''',
                    '''        static_assert(std::is_object_v<V> || std::invocable<const Release&, V&>,''')

# ---- enumerators that are no choices, and activations read from text ----
definitions.noticed('axis: dicxx::no_choice is ignored', AXIS, (AXIS_FORMS_TEST,),
                    '''    return std::meta::annotations_of_with_type(enumerator, ^^::dicxx::no_choice_t).empty();''',
                    '''    return std::meta::annotations_of_with_type(enumerator, ^^::dicxx::no_choice_t).empty() || true;''')
definitions.noticed('choice: an enumerator that is no choice counts as a choice where it is used', AXIS,
                    (AXIS_FORMS_TEST,),
                    '''return static_cast<bool>(axis_) && index_ >= 0; }''',
                    '''return static_cast<bool>(axis_) && index_ != not_a_choice; }''')
definitions.noticed('choice: an enumerator that is no choice is taken for a value that is not an enumerator', AXIS,
                    (AXIS_FORMS_TEST,),
                    '''        if (index_ == not_a_choice && std::ranges::contains(detail::excluded_values<E>, value)) {
            index_ = excluded_choice;
        }
''', '')
definitions.noticed('parse_activation: of two axes with one name the first is read', AXIS, (AXIS_FORMS_TEST,),
                    '''            if (axes[i].name == axes[j].name && axes[i].type != axes[j].type) {''',
                    '''            if (false && axes[i].name == axes[j].name) {''')
definitions.noticed('parse_activation: what the empty activation prints as is not read back', AXIS, (AXIS_FORMS_TEST,),
                    '''    if (trimmed(input) == empty_activation_text) {''', '''    if (false && trimmed(input).empty()) {''')
definitions.noticed('parse_activation: an item without the name of a choice is looked up', AXIS, (AXIS_FORMS_TEST,),
                    '''        if (axis_name.empty() || choice_name.empty() || std::ranges::contains(choice_name, ':')) {''',
                    '''        if (axis_name.empty() || std::ranges::contains(choice_name, ':')) {''')
definitions.noticed('parse_activation: an item with two colons is looked up', AXIS, (AXIS_FORMS_TEST,),
                    '''        if (axis_name.empty() || choice_name.empty() || std::ranges::contains(choice_name, ':')) {''',
                    '''        if (axis_name.empty() || choice_name.empty()) {''')
definitions.noticed('parse_activation: two choices of one axis are read', AXIS, (AXIS_FORMS_TEST,),
                    '''    std::vector<std::string> defects = check_choices(choices);
    if (!defects.empty()) {
        return std::unexpected(std::move(defects.front()));
    }
''', '')
definitions.noticed('parse_activation: a choice that is given twice is two choices', AXIS, (AXIS_FORMS_TEST,),
                    '''    return Activation(unique_choices(choices));''', '''    return Activation(std::move(choices));''')

# ---- another key for a component means the same object ----
definitions.noticed('use: a key that is merely constructible from the other component is bound to a copy of it', MODULE,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.use_that_would_be_a_copy',
                     'core.module.misuse.element_use_that_would_be_a_copy'),
                    '''    static_assert(!bindable<K, Other&> || std::is_convertible_v<Other*, K*>,''',
                    '''    static_assert(!bindable<K, Other&> || std::is_convertible_v<Other*, K*> || true,''')
definitions.noticed('alias: an alias that is merely constructible from the component is a copy of it', MODULE,
                    (MODULE_MISUSE_CONTROL, 'core.module.misuse.alias_that_would_be_a_copy'),
                    '''        static_assert(!detail::bindable<A, K&> || std::is_convertible_v<K*, A*>,''',
                    '''        static_assert(!detail::bindable<A, K&> || std::is_convertible_v<K*, A*> || true,''')
definitions.noticed('seal: the choices of a condition are checked after its repetitions were removed', MODULE,
                    (MODULE_TEST, PLANNER_TEST),
                    '''    std::vector<std::string> of_choices = check_choices(data.tags);
    data.tags = unique_choices(data.tags);''', '''    data.tags = unique_choices(data.tags);
    std::vector<std::string> of_choices = check_choices(data.tags);''')

# ---- a definition on its way into a module: copied and moved from one step of the DSL to the next ----
definitions.noticed('moves: a definition that is moved on loses its condition', BINDING, (PLANNER_TEST, MODULE_TEST),
                    '''        : Counted(), key(std::move(other.key)), kind(other.kind), tags(std::move(other.tags)),''',
                    '''        : Counted(), key(std::move(other.key)), kind(other.kind),''')
definitions.noticed('moves: a definition that is moved on loses its defects', BINDING, (MODULE_TEST, PLANNER_TEST),
                    '''          defects(std::move(other.defects)), subcontext(std::move(other.subcontext)) {}''',
                    '''          subcontext(std::move(other.subcontext)) {}''')
definitions.noticed('copies: what a provider says is copied without its defects', PROVIDER,
                    (FUNCTOID_COMBINATORS_TEST, FUNCTOID_EXTRACTION_TEST, MODULE_TEST),
                    '''          state(other.state), defects(other.defects) {}''', '''          state(other.state) {}''')
definitions.noticed('copies: the definition of a subcontext is copied without its local dependencies', MODULE,
                    (SUBCONTEXT_TEST, SHAPE_TEST),
                    '''        : Counted(), module(other.module), locals(other.locals), result(other.result), extract(other.extract),''',
                    '''        : Counted(), module(other.module), result(other.result), extract(other.extract),''')

# ---- what a result and a parameter may be ----
definitions.noticed('factory: a component parameter of the constructor is not held to the rules of a provider',
                    'include/dicxx/factory.hpp',
                    ('factory.misuse.control', 'factory.misuse.component_by_rvalue',
                     'factory.misuse.component_that_is_none'),
                    '''    static_assert(check_components<Match>(Params{}, indices_t<Params>{}));
''', '')
definitions.noticed('factory: a component that the constructor takes by value is copied twice', 'include/dicxx/factory.hpp',
                    (FACTORY_TEST,),
                    '''    } else if constexpr (ParameterTraits<P>::by_value) {
        // The component itself, not a copy of it: the argument is forwarded once more before it
        // reaches the constructor, and the parameter makes the one copy there.
        using Component = typename ParameterTraits<P>::Component;
        return static_cast<const Component&>(*static_cast<const Component*>(components[Match.sources[I].index]));
    } else {''', '''    } else {''')
definitions.noticed('result: a value that cannot be moved out of a std::expected is not refused in the words of the '
                    'library', PROVIDER,
                    ('ownership.misuse.control', 'ownership.misuse.fallible_value_that_cannot_be_moved'),
                    '''    static_assert(!Expected::is_expected || !std::is_object_v<X> || std::move_constructible<X>,''',
                    '''    static_assert(!Expected::is_expected || !std::is_object_v<X> || std::move_constructible<X> || true,''')
definitions.noticed('from_resource: a value that cannot be moved is bound without its release function', MODULE,
                    ('ownership.misuse.control', 'ownership.misuse.resource_value_that_cannot_be_moved'),
                    '''        static_assert(std::move_constructible<V>,''',
                    '''        static_assert(std::move_constructible<V> || true,''')
definitions.noticed('from_resource: a release function that cannot be copied is dropped', MODULE,
                    ('ownership.misuse.control', 'ownership.misuse.release_that_cannot_be_copied'),
                    '''        static_assert(std::copy_constructible<Release>,''',
                    '''        static_assert(std::copy_constructible<Release> || true,''')

# ---- a constructor and a signature that the definition names itself ----
SIGNATURE_TEST = 'test_functoid_explicit_signature'
FUNCTOID_MISUSE_CONTROL = 'functoid.misuse.control'

definitions.noticed('constructor_with: the names that the constructor gives its parameters are not read', FUNCTOID,
                    (SIGNATURE_TEST,),
                    '''    if constexpr (declared != std::meta::info{}) {''',
                    '''    if constexpr (declared != std::meta::info{} && false) {''')
definitions.noticed('constructor_with: a parameter that is declared const is not found by its type',
                    'include/dicxx/detail/reflect.hpp', (SIGNATURE_TEST,),
                    '''    return std::meta::is_reference_type(type) ? type : std::meta::decay(type);''',
                    '''    return type;''')
definitions.noticed('constructor_with: a class without such a constructor is not refused in the words of the library',
                    FUNCTOID, (FUNCTOID_MISUSE_CONTROL, 'functoid.misuse.no_such_constructor'),
                    '''    static_assert(detail::constructible_with<T, Ps...>,''',
                    '''    static_assert(detail::constructible_with<T, Ps...> || true,''')
definitions.noticed('signature: a callable that cannot be called as declared is not refused in the words of the library',
                    FUNCTOID, (FUNCTOID_MISUSE_CONTROL, 'functoid.misuse.signature_not_callable'),
                    '''    static_assert(Traits::template callable_with<Callable>,''',
                    '''    static_assert(Traits::template callable_with<Callable> || true,''')

# ---------------------------------------------------------------------------------------------
# A plan that the compiler made, joined with a module at run time: the check that the module has
# the shape of the one the plan was made from. include/dicxx/static_plan.hpp.
# ---------------------------------------------------------------------------------------------

STATIC_PLAN = 'include/dicxx/static_plan.hpp'

static_plan = Group('static-plan', DEFAULT)

STATIC = (STATIC_PLAN_TEST,)

static_plan.noticed('thaw: the number of bindings is not compared', STATIC_PLAN, STATIC,
                    '''        if (bindings.size() != bindings_) {''', '''        if (false) {''')
static_plan.noticed('thaw: the shape of the module is not compared', STATIC_PLAN, STATIC,
                    '''        if (!detail::same(shape_, shape)) {''', '''        if (false) {''')
static_plan.noticed('thaw: a plan that could not be made is joined with a module', STATIC_PLAN, STATIC,
                    '''        if (!ok_) {
            return std::unexpected(detail::text(message()));
        }
''', '')
static_plan.noticed('shape: which definition a binding is among those of the module is not part of it', STATIC_PLAN,
                    (SHAPE_TEST,) + STATIC,
                    '''    shape.number(static_cast<std::uint64_t>(ordinal));
''', '''    static_cast<void>(ordinal);
''')
static_plan.noticed('shape: the key of a binding is not part of it', STATIC_PLAN, (SHAPE_TEST,) + STATIC,
                    '''    shape.key(binding.key());
''', '')
static_plan.equivalent('table of bindings: the key is not part of the hash of a binding', BINDING,
                       (SHAPE_TEST,) + STATIC + (PLANNER_TEST, MODULE_TEST),
                       '''        std::uint64_t hash = key().hash();
        hash = (hash ^ origin().line()) * mix;''', '''        std::uint64_t hash = origin().line() * mix;''',
                       'the hash only places a binding in a table; two bindings are equal when they are one '
                       'definition, whatever their hashes, so a weaker hash costs comparisons and changes no result. '
                       'It was part of the shape of a static plan while that shape was a hash.')
static_plan.noticed('shape: the conditions of the bindings are not part of it', STATIC_PLAN, (SHAPE_TEST,) + STATIC,
                    '''    shape.number(binding.tags().size());
    for (const Choice& tag : binding.tags()) {
        shape.type(tag.axis());
        shape.number(static_cast<std::uint64_t>(tag.index()));
    }
''', '')
static_plan.noticed('shape: which choice of an axis a condition names is not part of it', STATIC_PLAN,
                    (SHAPE_TEST,) + STATIC,
                    '''        shape.number(static_cast<std::uint64_t>(tag.index()));
''', '')
static_plan.noticed('shape: the signature of a provider is not part of it', STATIC_PLAN, (SHAPE_TEST,) + STATIC,
                    '''    if (binding.has_provider()) {
        describe(binding.provider(), shape);
    }
''', '')
static_plan.noticed('shape: which components a provider takes is not part of it, only how many', STATIC_PLAN,
                    (SHAPE_TEST,) + STATIC,
                    '''    for (const Param& p : provider.params()) {
        shape.key(p.key);
        shape.number(static_cast<std::uint64_t>(p.kind));
    }
''', '')
static_plan.noticed('shape: the type that a provider produces is not part of it', STATIC_PLAN, (SHAPE_TEST,) + STATIC,
                    '''    shape.type(provider.result());
''', '')
static_plan.noticed('shape: that a binding has defects is not part of it', STATIC_PLAN, (SHAPE_TEST,) + STATIC,
                    '''    shape.number(binding.defects().size());
''', '')
static_plan.noticed('shape: the local dependencies of a subcontext are not part of it', STATIC_PLAN,
                    (SHAPE_TEST,) + STATIC,
                    '''        shape.number(sub->locals.size());
        for (const Key& local : sub->locals) {
            shape.key(local);
        }
''', '')
static_plan.noticed('shape: the extractor of a subcontext is not part of it', STATIC_PLAN, (SHAPE_TEST,) + STATIC,
                    '''        shape.number(sub->extract.has_value() ? 1 : 0);
        if (sub->extract.has_value()) {
            describe(sub->extract->provider(), shape);
        }
''', '')
static_plan.noticed('shape: the bindings of the module of a subcontext are not part of it', STATIC_PLAN,
                    STATIC + (SUBCONTEXT_TEST,),
                    '''        if (const SubcontextData* sub = subcontext_of(b); sub != nullptr) {
            flatten(sub->module, out);
        }
''', '')
static_plan.noticed('thaw: the modifications of a step are not joined', STATIC_PLAN, STATIC,
                    '''            for (std::size_t m = 0; m < from.modifications.size; ++m) {
                step.modifications.push_back(bindings[from.modifications.data[m]]);
            }
''', '')
static_plan.noticed('thaw: the elements of a set are not joined', STATIC_PLAN, STATIC,
                    '''            for (std::size_t e = 0; e < from.elements.size; ++e) {
                step.elements.push_back(bindings[from.elements.data[e]]);
            }
''', '')
static_plan.noticed('thaw: the plan of the runs of a subcontext is not joined', STATIC_PLAN, STATIC,
                    '''            if (from.subplan != detail::no_subplan) {''',
                    '''            if (false && from.subplan != detail::no_subplan) {''')
static_plan.noticed('thaw: the dependencies of a step are lost', STATIC_PLAN, STATIC,
                    '''            step.dependencies = detail::thaw(from.dependencies);
''', '')
static_plan.noticed('thaw: the last choice of the activation is lost', STATIC_PLAN, STATIC,
                    '''        for (std::size_t i = 0; i < choices_size_; ++i) {''',
                    '''        for (std::size_t i = 0; i + 1 < choices_size_; ++i) {''')

static_plan.noticed('shape: in which module a binding stands is not part of it', STATIC_PLAN, (SHAPE_TEST,) + STATIC,
                    '''    shape.number(module.bindings().size());
    for (const Binding& b : module.bindings()) {''', '''    for (const Binding& b : module.bindings()) {''')
static_plan.noticed('shape: the types of a module are compared by what they print', STATIC_PLAN,
                    (SHAPE_TEST,) + STATIC,
                    '''        if (TypeAccess::restore(kept.types[i]) != read.types[i]) {''',
                    '''        if (TypeAccess::restore(kept.types[i]).name() != read.types[i].name()) {''')
static_plan.noticed('shape: the names of the keys are not compared', STATIC_PLAN, (SHAPE_TEST,) + STATIC,
                    '''        if (std::string_view(kept.names[i].text, kept.names[i].size) != read.names[i].view()) {''',
                    '''        if (false) {''')
static_plan.noticed('shape: the numbers that were read are not compared', STATIC_PLAN, (SHAPE_TEST,) + STATIC,
                    '''        if (kept.numbers[i] != read.numbers[i]) {''', '''        if (false) {''')
static_plan.noticed('thaw: the name of a key ends at its first zero character', STATIC_PLAN, (SHAPE_TEST,) + STATIC,
                    '''Name(std::string_view(key.name, key.name_size))''', '''Name(std::string_view(key.name))''')
static_plan.noticed('plan_static: the compiler makes the text of a plan that it made', STATIC_PLAN,
                    STATIC + ('static_plan.cost.long_file_name',),
                    '''    if (!planned.has_value()) {
        const std::string message = planned.error().to_string();
        out.message_ = std::define_static_string(message);
        out.message_size_ = message.size();
        return out;
    }
''', '''    const std::string message = planned.has_value() ? planned->to_string() : planned.error().to_string();
    out.message_ = std::define_static_string(message);
    out.message_size_ = message.size();
    if (!planned.has_value()) {
        return out;
    }
''')

# ---------------------------------------------------------------------------------------------
# The report of a verification: include/dicxx/verify.hpp, which passes a module to the verifier of
# the solver and translates its verdict.
# ---------------------------------------------------------------------------------------------

REPORT = 'include/dicxx/verify.hpp'

report = Group('report', DEFAULT)

VERIFICATION = (VERIFY_TEST, STATIC_VERIFY_TEST)

report.noticed('report: the exclusions are not passed on', REPORT, VERIFICATION,
               '''    for (const std::vector<Choice>& conjunction : verification.exclusions()) {
        options.excluded.push_back(compiled.points(unique_choices(conjunction)));
    }
''', '')
report.noticed('report: the axes of the exclusions are not registered', REPORT, VERIFICATION,
               '''    for (const std::vector<Choice>& conjunction : verification.exclusions()) {
        space.add(conjunction);
    }
''', '')
report.noticed('report: an exclusion without choices is passed on', REPORT, VERIFICATION,
               '''        if (conjunction.empty()) {''', '''        if (false) {''')
report.noticed('report: a faulty exclusion is passed on', REPORT, VERIFICATION,
               '''        for (const std::string& defect : check_choices(conjunction)) {
            report.invalid_options.push_back("exclusion " + decimal(i) + ": " + defect);
        }
''', '')
report.noticed('report: a verification without roots passes', REPORT, VERIFICATION,
               '''    if (verification.root_keys().empty()) {''', '''    if (false) {''')
report.noticed('report: a budget that is not positive is passed on', REPORT, VERIFICATION,
               '''    if (verification.budget_given() && verification.budget_pairs() <= 0) {''', '''    if (false) {''')
report.noticed('report: an unused binding does not fail the report', REPORT, VERIFICATION,
               '''        return ran() && !incomplete && !vacuous && failures.empty() && (unused_allowed || unused.empty());''',
               '''        return ran() && !incomplete && !vacuous && failures.empty();''')
report.noticed('report: an incomplete report is a success', REPORT, VERIFICATION,
               '''        return ran() && !incomplete && !vacuous && failures.empty() && (unused_allowed || unused.empty());''',
               '''        return ran() && !vacuous && failures.empty() && (unused_allowed || unused.empty());''')
report.noticed('report: a verification that did not run is a success', REPORT, VERIFICATION,
               '''        return ran() && !incomplete && !vacuous && failures.empty() && (unused_allowed || unused.empty());''',
               '''        return !incomplete && !vacuous && failures.empty() && (unused_allowed || unused.empty());''')
report.noticed('report: allow_unused has no effect', REPORT, VERIFICATION,
               '''    report.unused_allowed = verification.unused_allowed();
''', '')
report.noticed('report: a binding that a failure names is listed as unused too', REPORT, VERIFICATION,
               '''        if (!named[static_cast<std::size_t>(b)] && !used.contains(binding) && listed.insert(binding).second) {''',
               '''        if (!used.contains(binding) && listed.insert(binding).second) {''')
report.noticed('report: a binding that another subcontext selects is listed as unused', REPORT,
               VERIFICATION + (SUBCONTEXT_TEST,),
               '''        if (!named[static_cast<std::size_t>(b)] && !used.contains(binding) && listed.insert(binding).second) {''',
               '''        if (!named[static_cast<std::size_t>(b)] && listed.insert(binding).second) {''')
report.noticed('report: a binding that two subcontexts leave unused is listed twice', REPORT,
               VERIFICATION + (SUBCONTEXT_TEST,),
               '''        if (!named[static_cast<std::size_t>(b)] && !used.contains(binding) && listed.insert(binding).second) {''',
               '''        if (!named[static_cast<std::size_t>(b)] && !used.contains(binding)) {''')
report.noticed('report: a failure is not what planning reports under the counterexample', REPORT, VERIFICATION,
               '''    if (solved.has_value()) {''', '''    if (false && solved.has_value()) {''')
report.noticed('report: the activation under which a failure shows is given as the counterexample', REPORT,
               VERIFICATION,
               '''counterexample_issue(compiled, finding), compiled.activation_of(finding.cube),''',
               '''counterexample_issue(compiled, finding), compiled.activation_of(finding.example),''')
report.noticed('report: every failure is said to show under one partial activation', REPORT, VERIFICATION,
               '''compiled.activation_of(finding.example), finding.regions});''',
               '''compiled.activation_of(finding.example), 1});''')
report.noticed('report: a verification of nothing is a success', REPORT, (BOUNDS_TEST,) + VERIFICATION,
               '''        return ran() && !incomplete && !vacuous && failures.empty() && (unused_allowed || unused.empty());''',
               '''        return ran() && !incomplete && failures.empty() && (unused_allowed || unused.empty());''')
report.noticed('report: that nothing was verified is not passed on', REPORT, (BOUNDS_TEST,) + VERIFICATION,
               '''    report.vacuous = verdict.vacuous;
''', '')
report.noticed('report: a report of nothing verified reads as a failure of the module', REPORT,
               (BOUNDS_TEST,) + VERIFICATION,
               '''        } else if (vacuous) {''', '''        } else if (false) {''')
report.noticed('report: which budget ran out is not passed on', REPORT, (BOUNDS_TEST,) + VERIFICATION,
               '''    report.search_exhausted = verdict.search_exhausted;
''', '')
report.noticed('report: the budget of the searches is not passed on', REPORT, (BOUNDS_TEST,) + VERIFICATION,
               '''    options.search_budget = verification.search_budget_steps();
''', '')
report.noticed('report: a budget of the searches that is not positive is passed on', REPORT,
               (BOUNDS_TEST,) + VERIFICATION,
               '''    if (verification.search_budget_given() && verification.search_budget_steps() <= 0) {''',
               '''    if (false) {''')

# ---------------------------------------------------------------------------------------------
# The identity of a type and of a key: include/dicxx/type_id.hpp and include/dicxx/key.hpp. At run
# time the identity of a type is the address of one static object; during constant evaluation,
# where such addresses are not compared under every set of flags, the language tells the types
# apart. The name of a key is compared by what it says.
# ---------------------------------------------------------------------------------------------

TYPE_ID = 'include/dicxx/type_id.hpp'

identity = Group('identity', DEFAULT)

identity.noticed('name: two names are equal only when they share one text', 'include/dicxx/key.hpp',
                 (PLANNER_TEST, PRODUCE_TEST, TYPE_ID_TEST),
                 '''{ return a.view() == b.view(); }''', '''{ return a.text_ == b.text_; }''')
identity.noticed('identity: during constant evaluation two types that print alike are one type', TYPE_ID,
                 (TYPE_ID_TEST,),
                 '''return a.descriptor_->hash == b.descriptor_->hash && a.descriptor_->recognise(b.descriptor_->announce);''',
                 '''return a.descriptor_->hash == b.descriptor_->hash;''')
identity.noticed('identity: at run time two types that print alike are one type', TYPE_ID,
                 (TRANSLATION_UNITS_TEST, TYPE_ID_TEST),
                 '''            return a.descriptor_ == b.descriptor_;''',
                 '''            return a.descriptor_->hash == b.descriptor_->hash;''')
# Two translation units may have two printed names of one type folded into their code; what a
# running program looks up by must not be made of the name.
identity.noticed('identity: at run time the hash of a type is made of its printed name', TYPE_ID,
                 (SPELLING_TEST, TRANSLATION_UNITS_TEST),
                 '''            const std::uint64_t mixed = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(descriptor_)) *
                                        0x9E3779B97F4A7C15ULL;
            // the low bits of an address say little: fold the high ones in
            return mixed ^ (mixed >> 32);''',
                 '''            return descriptor_->hash;''')

# During constant evaluation the address of the descriptor is no identity that the compiler accepts
# under every set of flags: with the sanitizers it refuses the comparison.
compared = Group('identity', SANITIZE)

compared.noticed('identity: during constant evaluation it is the address of the descriptor', TYPE_ID, (TYPE_ID_TEST,),
                 '''return a.descriptor_->hash == b.descriptor_->hash && a.descriptor_->recognise(b.descriptor_->announce);''',
                 '''return a.descriptor_ == b.descriptor_;''')

# ---------------------------------------------------------------------------------------------
# The frontend without static reflection: what replaces detail/reflect.hpp for a compiler that has
# none (Clang 23), and what an application declares instead of annotations. The entries are built
# with the preset `no-reflection`, GCC with DICXX_NO_REFLECTION, which compiles the same code as
# Clang does, and two of them with the preset `clang`: what they change only Clang compiles.
# docs/reflection.md, "Without static reflection", states the rules.
# ---------------------------------------------------------------------------------------------

NO_REFLECTION = 'no-reflection'
CLANG = 'clang'

VERSION = 'include/dicxx/version.hpp'
ANNOTATIONS = 'include/dicxx/annotations.hpp'
READERS = 'include/dicxx/detail/reflect_classic.hpp'
CONSTRUCTION = 'include/dicxx/detail/construction_classic.hpp'
INJECTION = 'include/dicxx/detail/injection.hpp'
PRINTED = 'include/dicxx/detail/printed.hpp'
FIXED_TEXT = 'include/dicxx/detail/fixed_text.hpp'
STATIC_TABLES = 'include/dicxx/detail/static_plan_classic.hpp'
ROLES_CHECK = 'include/dicxx/roles/check.hpp'

READERS_TEST = 'test_functoid_readers'
# the decisions of the readers as static assertions alone: a change that makes the library refuse
# a class of readers_test.cpp or of injection_test.cpp does not compile there, and is noticed here
DECISIONS_TEST = 'test_functoid_reader_decisions'
INJECTION_TEST = 'test_functoid_injection'
TYPE_NAME_TEST = 'test_type_name'
ENUMERATORS_TEST = 'test_core_enumerators_test'
AXIS_DECLARATION_TEST = 'test_core_axis_declaration_test'
CAPACITY_TEST = 'test_core_static_capacity_test'
ROLES_CHECK_TEST = 'test_roles_check'
READERS_MISUSE_CONTROL = 'functoid.readers.misuse.control'

classic = Group('without-reflection', NO_REFLECTION)

# ---- how a class is made: detail/construction_classic.hpp ----
classic.noticed('construction: the alias dicxx_inject decides for an aggregate only', CONSTRUCTION, (DECISIONS_TEST,),
                '''    } else if constexpr (declares_injection<T>) {
        using Declared = DeclaredSignature<typename T::dicxx_inject>;''',
                '''    } else if constexpr (declares_injection<T> && std::is_aggregate_v<T>) {
        using Declared = DeclaredSignature<typename T::dicxx_inject>;''')
classic.noticed('construction: an alias that is no function type is not refused', CONSTRUCTION,
                (FUNCTOID_MISUSE_CONTROL, 'functoid.misuse.inject_not_a_signature'),
                '''        if constexpr (!Declared::is_signature) {''', '''        if constexpr (false && !Declared::is_signature) {''')
classic.noticed('construction: the alias of an aggregate is not held to its data members', CONSTRUCTION,
                (FUNCTOID_MISUSE_CONTROL, 'functoid.misuse.inject_fewer_members', 'functoid.misuse.inject_other_members'),
                '''                return names_the_members<typename Declared::Params, members_t<T>> ? Construction::declared
                                                                                   : Construction::declared_members_differ;''',
                '''                return Construction::declared;''')
classic.noticed('construction: a class that cannot be constructed from what its alias says is not refused', CONSTRUCTION,
                (FUNCTOID_MISUSE_CONTROL, 'functoid.misuse.inject_no_such_constructor'),
                '''        } else if constexpr (!constructible_from_parameters<T, typename Declared::Params>) {''',
                '''        } else if constexpr (false && !constructible_from_parameters<T, typename Declared::Params>) {''')
classic.noticed('construction: an aggregate with base classes is made member by member', CONSTRUCTION, (READERS_TEST,),
                '''        return aggregate_with_bases<T> ? Construction::aggregate_with_bases : Construction::aggregate;''',
                '''        return Construction::aggregate;''')
classic.noticed('construction: of two numbers of arguments the larger is taken', CONSTRUCTION, (READERS_TEST,),
                '''        if constexpr (constructor_search<T>.readable > 1) {
            return Construction::several_constructors;
        } else if constexpr (constructor_search<T>.readable == 0) {''',
                '''        if constexpr (constructor_search<T>.readable == 0) {''')
classic.noticed('construction: a class that only a constructor template makes is said to have no constructor',
                CONSTRUCTION, (READERS_TEST,),
                '''            return constructor_search<T>.templates > 0 ? Construction::constructor_template : Construction::no_public_constructor;''',
                '''            return Construction::no_public_constructor;''')
classic.noticed('construction: a constructor is read beside what takes an argument as it is', CONSTRUCTION, (READERS_TEST,),
                '''        } else if constexpr (constructor_search<T>.templates > 0) {''',
                '''        } else if constexpr (false) {''')
classic.noticed('construction: a constructor that nothing declares is looked for unasked', CONSTRUCTION,
                ('functoid.readers.misuse.control_without_detection', 'functoid.readers.misuse.constructor_not_declared'),
                '''#if !defined(DICXX_CONSTRUCTOR_DETECTION)
        return Construction::constructor_not_declared;''',
                '''#if 0
        return Construction::constructor_not_declared;''')
classic.noticed('construction: DICXX_CONSTRUCTOR_DETECTION does not switch the search on', CONSTRUCTION, (DECISIONS_TEST,),
                '''#if !defined(DICXX_CONSTRUCTOR_DETECTION)
        return Construction::constructor_not_declared;''',
                '''#if 1
        return Construction::constructor_not_declared;''')

# ---- what is read from a declaration: detail/reflect_classic.hpp ----
classic.noticed('constructor: the search stops one short of DICXX_CONSTRUCTOR_PARAMETERS_MAX', READERS, (DECISIONS_TEST,),
                '''search_constructors<T>(std::make_index_sequence<constructor_parameters_max + 1>{});''',
                '''search_constructors<T>(std::make_index_sequence<constructor_parameters_max>{});''')
classic.noticed('constructor: a parameter that is a pointer is read as a reference to a pointer', READERS,
                (READERS_TEST,),
                '''struct ReadParameter<U&> {
    using type = U;''', '''struct ReadParameter<U&> {
    using type = U&;''')
classic.noticed('call operator: one that cannot be called on a const object is read', READERS, (READERS_TEST,),
                '''            return Traits::is_const ? CallOperatorKind::readable : CallOperatorKind::not_const;''',
                '''            return CallOperatorKind::readable;''')
classic.noticed('enumerators: the scan stops one value short of DICXX_ENUMERATOR_MAX', READERS, (ENUMERATORS_TEST,),
                '''static_cast<std::size_t>(enumerator_max - enumerator_min) + 1;''',
                '''static_cast<std::size_t>(enumerator_max - enumerator_min);''')
classic.noticed('enumerators: a value that no enumerator has is taken for one', READERS, (ENUMERATORS_TEST,),
                '''            return at + 1 < printed.size() && printed[at + 1] == ':';''', '''            return true;''')
classic.noticed('enumerators: an enumerator is named with its enumeration', PRINTED, (DECISIONS_TEST,),
                '''        if (printed[at] == ':' && printed[at - 1] == ':') {
            return at + 1;
        }''', '''        if (printed[at] == ':' && printed[at - 1] == ':') {
            return 0;
        }''')
classic.noticed('functoid<&f>: a function is named by the type of its pointer', FUNCTOID, (READERS_TEST,),
                '''                                    detail::text(detail::printed_function<Function>()), origin,''',
                '''                                    detail::text(detail::type_name<decltype(Function)>()), origin,''')
classic.noticed('names: the closing brackets of nested templates stay apart', PRINTED, (TYPE_NAME_TEST,),
                '''    for (std::size_t before = size + 1; size != before;) {
        before = size;
        size = replace_every(text, size, "> >", ">>");
    }
''', '')

# ---- what a class declares: detail/injection.hpp ----
classic.noticed('dicxx_inject: the name of a NamedParameter is dropped', INJECTION, (INJECTION_TEST,),
                '''    using Type = P;
    static constexpr const char* name = Name.text;''', '''    using Type = P;
    static constexpr const char* name = "";''')
classic.noticed('dicxx_inject: a NamedParameter with an empty name is accepted', INJECTION,
                (FUNCTOID_MISUSE_CONTROL, 'functoid.misuse.inject_an_empty_name'),
                '''    static_assert(Name.text[0] != '\\0', "dicxx: dicxx::NamedParameter needs a name that is not empty");''',
                '''    static_assert(Name.text[0] != '\\0' || true, "dicxx: dicxx::NamedParameter needs a name that is not empty");''')
classic.noticed('dicxx_inject of an aggregate: a member that is const is another type than its parameter', INJECTION,
                (DECISIONS_TEST,),
                '''using as_parameter_t = std::conditional_t<std::is_reference_v<Member>, Member, std::remove_cv_t<Member>>;''',
                '''using as_parameter_t = Member;''')

# ---- an enumeration as an axis: the scan of its enumerators, and its AxisDeclaration ----
classic.noticed('axis declaration: the name that it gives the axis is not read', AXIS, (AXIS_DECLARATION_TEST,),
                '''        if (axis_declaration<E>.has_name()) {
            name = axis_declaration<E>.name();
        }
        declared = axis_declaration<E>.declared();''', '''        declared = axis_declaration<E>.declared();''')
classic.noticed('axis declaration: an enumerator that it keeps out stays a choice', AXIS, (AXIS_DECLARATION_TEST,),
                '''                out.choice = out.choice && entry.choice;''', '''                out.choice = true;''')
classic.noticed('axis declaration: the name that it gives a choice is not read', AXIS, (AXIS_DECLARATION_TEST,),
                '''            names[at++] = declared.named ? declared.name : enumerators<E>.names[i];''',
                '''            names[at++] = enumerators<E>.names[i];''')
classic.noticed('axis declaration: it may speak of a value that no enumerator has', AXIS,
                (MODULE_MISUSE_CONTROL, 'core.module.misuse.axis_declaration_of_no_enumerator'),
                '''            if (!found) {
                return false;
            }''', '''            static_cast<void>(found);''')
# ---- what the compiler computed and keeps without static storage ----
classic.noticed('static report: a report that does not fit ends without the line that says so', FIXED_TEXT,
                (CAPACITY_TEST,),
                '''        out.append(text.substr(0, mark.size() < Capacity ? Capacity - mark.size() : 0));
        out.append(mark);''', '''        out.append(text.substr(0, Capacity));
        static_cast<void>(mark);''')
classic.noticed('static report: the report of a verification that failed is ok', REPORT,
                (CAPACITY_TEST, STATIC_VERIFY_TEST),
                '''    return StaticReport{report.ok(), detail::static_text(report.to_string())};''',
                '''    return StaticReport{true, detail::static_text(report.to_string())};''')
classic.noticed('static report: the check of the roles that failed is ok', ROLES_CHECK, (ROLES_CHECK_TEST,),
                '''    return StaticReport{report.ok(), dicxx::detail::static_text(report.to_string())};''',
                '''    return StaticReport{true, dicxx::detail::static_text(report.to_string())};''')
classic.noticed('static plan: a plan is joined with a module of another shape', STATIC_TABLES,
                (SHAPE_TEST, STATIC_PLAN_TEST),
                '''        if (!detail::same_shape(in, shape)) {''',
                '''        if (static_cast<void>(detail::same_shape(in, shape)), false) {''')
classic.noticed('static plan: the types of a module are compared by what they print', STATIC_TABLES,
                (SHAPE_TEST, STATIC_PLAN_TEST),
                '''        same = same && i < read.types.size() && type == read.types[i];''',
                '''        same = same && i < read.types.size() && type.name() == read.types[i].name();''')
classic.noticed('static plan: the plan of the runs of a subcontext is not joined', STATIC_TABLES, (STATIC_PLAN_TEST,),
                '''            step.subplan = read_plan(in, activation, bindings);''',
                '''            static_cast<void>(read_plan(in, activation, bindings));''')
classic.noticed('static plan: the dependencies of a step are lost', STATIC_TABLES, (STATIC_PLAN_TEST,),
                '''        step.dependencies = in.keys();''', '''        static_cast<void>(in.keys());''')
classic.noticed('static plan: a plan that does not fit its tables is kept all the same', STATIC_TABLES, (CAPACITY_TEST,),
                '''    if (!detail::fits(record)) {''', '''    if (false && !detail::fits(record)) {''')
classic.noticed('static plan: the compiler makes the text of a plan that it made', STATIC_TABLES,
                (STATIC_PLAN_TEST, CAPACITY_TEST),
                '''    out.tables_ = detail::keep(record);
    out.ok_ = true;''', '''    out.tables_ = detail::keep(record);
    out.message_ = detail::static_text(planned->to_string());
    out.ok_ = true;''')

# ---- what a review of the frontend found, and the rule that each correction made ----
# A constructor template whose constraint asks what its argument converts to was read as the
# constructor; a reference to a const pointer as the pointer; a class whose data members are those
# of a base class as an aggregate without one; GCC without -freflection got this frontend unasked,
# and an annotation went unread in it. That the name of a type is a text with its own length, and
# no variable whose size a translation unit decides, is a matter of structure: no single change
# of the code brings that defect back, and test_core_names holds the property.
classic.noticed('frontend: a compiler that was not asked for its static reflection gets this frontend unasked', VERSION,
                ('frontend.choice.flag_given', 'frontend.choice.flag_forgotten'),
                '''#if !defined(DICXX_NO_REFLECTION) && defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 16''',
                '''#if !defined(DICXX_NO_REFLECTION) && defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 99''')
classic.noticed('annotations: dicxx::named is accepted in this frontend, where nothing reads it', ANNOTATIONS,
                ('frontend.choice.on_request', 'frontend.choice.annotation_named.with_the_flag',
                 'frontend.choice.annotation_named.without_the_flag'),
                '''void named(std::string_view) = delete(
    "dicxx::named is an annotation, and annotations are read with static reflection only; this is the frontend without "
    "it: name a parameter in the member alias dicxx_inject, 'using dicxx_inject = void(Database&, "
    "dicxx::NamedParameter<Database&, \\"replica\\">)', or with annotate_arg where the function is bound, and an axis or a "
    "choice in the function dicxx_axis");''',
                '''constexpr int named(std::string_view) { return 0; }''')
classic.noticed('constructor: the arguments that note what they are converted to convert for everybody', READERS,
                (DECISIONS_TEST,),
                '''template <class T, std::size_t Arity, std::size_t Index> class NotedArgument {''',
                '''template <class T, std::size_t Arity, std::size_t Index> struct NotedArgument {''')
classic.noticed('constructor: the first conversion that was noted is taken for the parameter', READERS, (DECISIONS_TEST,),
                '''                      !ConstructorProbe::without<T, noted_t<T, Arity, Index, Turn>, Index, std::make_index_sequence<Arity>>,''',
                '''                      true || !ConstructorProbe::without<T, noted_t<T, Arity, Index, Turn>, Index, std::make_index_sequence<Arity>>,''')
classic.noticed('constructor: a reference to a const pointer is read as the pointer', READERS, (DECISIONS_TEST,),
                '''    requires std::is_pointer_v<U> && std::same_as<U, std::remove_cv_t<U>>
struct ReadParameter<U&> {
    using type = U;''',
                '''    requires std::is_pointer_v<U>
struct ReadParameter<U&> {
    using type = std::remove_cv_t<U>;''')
classic.noticed('aggregate: a class whose data members are those of a base class has no base class', READERS,
                (DECISIONS_TEST,),
                '''    if constexpr ((initialised_by_bases<T, std::make_index_sequence<Counts + 1>> || ...)) {''',
                '''    if constexpr (false && (initialised_by_bases<T, std::make_index_sequence<Counts + 1>> || ...)) {''')

# What only Clang compiles: without exceptions during constant evaluation (P3068) the identity of
# a type is the address of its descriptor there too, and the names that Clang prints are brought
# to the spelling of GCC.
clang_only = Group('without-reflection', CLANG)

clang_only.noticed('identity: without exceptions in constant evaluation two types that print alike are one type',
                   TYPE_ID, (TYPE_ID_TEST,),
                   '''        // the two functions of the descriptors are not called: nothing can be thrown here
        return a.descriptor_ == b.descriptor_;''',
                   '''        // the two functions of the descriptors are not called: nothing can be thrown here
        return a.descriptor_->hash == b.descriptor_->hash;''')
clang_only.noticed('names: a namespace without a name is spelled as Clang spells it', PRINTED, (TYPE_NAME_TEST,),
                   '''    size = replace_every(text, size, "(anonymous namespace)", "{anonymous}");
''', '')
