# Activation semantics

This is the specification of how a plan is chosen from a module. It is implemented in
`include/dicxx/solver/` and nowhere else; the same code runs when the program plans and when the
compiler evaluates a `static_assert`.

The rules are those of Gore, the Go port of distage, whose document of the same name this one
follows; Gore took them from the Scala implementation and checked them against it. "Conformance"
says how far the agreement of this port has been checked, and "Differences from Scala distage"
lists the places where both ports decide otherwise than upstream on purpose.

## Terms

An **axis** is an enumeration; its **choices** are its enumerators. An **activation** gives a
choice to some axes; it is **complete** when it gives one to every axis and **partial** otherwise.
A binding carries **tags**: a conjunction of choices, at most one per axis.

```cpp
enum class Repo { prod, dummy };
enum class Mode { test, prod };

make<Repository>().tagged(Repo::prod, Mode::prod).from<Postgres>()   // a binding with two tags
Activation{Repo::prod}                                               // a partial activation
```

Under an activation the tags of a binding are in one of three states:

| State | Meaning |
| --- | --- |
| contradicted | the axis of some tag has another choice |
| satisfied | the axis of every tag has that tag's choice |
| undetermined | nothing contradicts, and the axis of some tag has no choice |

An untagged binding is always satisfied. Under a complete activation nothing is undetermined.

## Selecting the definition of a key

Take the definitions of the key and drop the contradicted ones.

1. None is left: the key is **unbound** (see "Unbound keys").
2. One is left: it is selected, even when it is undetermined.
3. Several are left: a binding is selected if its tags strictly include the tags of every other
   remaining binding **and** it is satisfied. Otherwise the bindings **conflict** and planning fails.

Consequences:

| Bindings of the key | Activation | Outcome | Rule |
| --- | --- | --- | --- |
| untagged; `repo:prod` | `repo:prod` | the tagged one | 3 |
| untagged; `repo:prod` | `repo:dummy` | the untagged one | 2 |
| untagged; `repo:prod` | none | conflict: the tagged one is not satisfied | 3 |
| `repo:prod, mode:prod` only | none, or one of the two | that binding | 2 |
| `mode:test`; `mode:prod`; `mode:prod, style:caps` | `mode:prod, style:caps` | the third | 3 |
| the same | `style:normal` | conflict: no binding includes the others | 3 |
| `a:1`; `a:2`; `b:1`; `b:2` | `a:2, b:2` | conflict: two satisfied bindings, neither includes the other | 3 |
| two untagged bindings | any | conflict | 3 |

Counting tags is not this rule: `{a:1, b:1}` does not beat `{c:1}`. Filtering by the activation and
expecting one survivor is not this rule either: it loses the default beside a more specific binding.

## Sets and modifications

A set key is always bound. Each of its element bindings is examined on its own:

| State of the element | Outcome |
| --- | --- |
| satisfied | a member |
| contradicted | not a member |
| undetermined | planning fails |

A modification is applied to the selected definition of its key under the same table: applied,
dropped, or planning fails. Modifications are applied in the order in which they were defined,
elements are listed in that order too. A modification whose key has no selected definition is an
error.

## Reachability

Resolution starts at the roots. The dependencies of a key are those of its selected definition, of
its applied modifications and of its member elements; only keys reached this way are resolved. A
conflict, an undetermined element or a missing binding on a key that is not reached is not an error
and is not looked at.

Planning does not stop at the first failure: a failed key is recorded, its dependencies are not
followed, and everything reached through other bindings is still resolved.

If the selected bindings depend on each other in a circle, planning fails and reports the circle.

## Unbound keys

A reached key without a selectable definition is resolved in this order:

1. if it has a **fallback** key, that key stands in for it. A subcontext is planned as a nested
   scope whose keys fall back to the keys of the enclosing scope;
2. else, if it is **provided** from outside (a parent locator has it, or the caller declared it),
   it is an import;
3. else planning fails with a missing binding, and the error carries the path from a root.

## Subcontexts

The binding of a subcontext carries a module of its own. That module is planned with the module
around it, under the same activation, as a **scope**: a second set of keys with the same rules.

- The binding of the subcontext depends on what a run needs in the end: the dependencies of its
  extractor, or the key of its result.
- A key of the scope is resolved among the bindings of the module of the subcontext.
- A key of the scope without a binding there **falls back** to the same key of the enclosing scope.
  Whatever is reached that way is a dependency of the subcontext in the enclosing module: it is
  constructed once, before the subcontext, and shared by all runs.
- Two kinds of key do not fall back. A **local dependency** is supplied by the caller of every run
  and is never looked for outside. The **key of the subcontext itself** is available inside, so a
  component of a run can start further runs; otherwise the subcontext would depend on itself.

Scopes nest. Verification needs nothing more: a fallback is an edge like any other, so failures
inside a subcontext, unused bindings there and cycles through it are found by the same pass. A
module that serves several subcontexts is a scope in each of them; a binding of it is unused only
if none of them selects it.

## Partial activations

Planning under a partial activation is legitimate, and two facts about it hold:

- Completing an activation under which planning succeeded never gives a key another binding and
  never reaches a new key. The only possible change: a definition that was selected by rule 2 while
  undetermined becomes contradicted, and its key becomes unbound.
- So when no selected definition is undetermined, the plan is the plan of every completion.

"Planning succeeds under every complete activation" and "planning succeeds under this partial
activation" are different properties and neither implies the other. The verifier checks the first.

## Verification

Verification answers one question without constructing anything: does planning the roots succeed
under **every permitted complete activation**? The activations are all combinations of the
choices of the axes that the bindings and the exclusions mention; the choices of an axis are the
enumerators of its enumeration, except those annotated `dicxx::no_choice`. An **exclusion** is a
conjunction of choices; a complete activation that has all the choices of some exclusion is not
permitted. Excluding `{repo:dummy, scene:managed}` forbids the activations that have both and
none that has one of them.

The verdict is exact: it is the verdict of planning under each permitted complete activation in
turn. It is one of four:

| Verdict | Meaning | `Report::ok()` |
| --- | --- | --- |
| verified | planning succeeds under every permitted complete activation, and no binding is unused (or unused bindings are allowed) | true |
| failed | some permitted complete activation makes planning fail, or a binding is never selected although it could be | false |
| incomplete | a budget was exhausted; nothing is proved | false |
| vacuous | the exclusions forbid every complete activation; nothing was verified | false |

A module or options that are faulty in themselves give no verdict: the report lists the definition
errors and did not run.

### Method

The activations are not enumerated. For every key the verifier keeps the **partial** activations
under which planning reaches the key, starting with the empty one for the roots. To examine a key
under a partial activation it applies the selection rule; when the tags of some binding of the key
are undetermined, it examines the key under each choice of that axis instead. Otherwise the outcome
is the same for every completion, and the dependencies of what was selected are reached under the
same partial activation. A partial activation that a more general one of the same key covers is
dropped, and keys are taken in dependency order so that the general ones arrive first. A partial
activation is thus refined only on the axes that the bindings on the way actually test.

Exclusions need care in one place. A partial activation is skipped when one exclusion forbids all
its completions. Several exclusions can forbid all of them only together; that is found by looking
for a permitted completion before anything is concluded, and without one nothing is concluded:
neither a failure nor that the dependencies are reached.

A cycle in the union of all possible dependencies is a failure only if one activation selects all
its edges. After the pass above, the keys that can depend on each other at all are searched depth
first under the partial activations that reach them, refining as before; a key met again on the
current path closes a cycle under the activation at hand.

The work is counted in pairs of a key and a partial activation. A module can be built on which
their number explodes, so there is a budget (`Verification::budget`, 4,000,000 pairs unless
given); when it is exhausted the verdict is **incomplete**, which is not a success.

The search for a permitted completion is the other place where work can explode: whether a set of
exclusions leaves anything of a region is a satisfiability question. It branches only on the axes
of exclusions that can still forbid part of the region, and it has a budget of its own
(`Verification::search_budget`, 4,000,000 steps unless given). When that is exhausted the verdict
is incomplete too, and the report says which budget it was. The search inside the walk over
cycles is bounded by the budget of pairs.

Exclusions that forbid every complete activation leave nothing that could fail. The verdict is
then **vacuous**: a verification that verified nothing is not reported as a success.

### What is reported

- Every distinct **failure** once: a missing binding, a conflict, a modification of a key that
  nothing makes, or a cycle. It comes with the partial activation under which it was first found,
  the number of partial activations under which it was found, and a **counterexample**: one
  permitted complete activation under which planning fails that way.
- The bindings that are **never selected although they could be**: the key is reached under some
  permitted activation, some permitted activation satisfies the tags of the binding, and no
  permitted activation selects it. Typical cases are a default beside bindings for every choice of
  an axis, and a binding whose tags never hold where its key is needed. A binding whose tags the
  exclusions forbid is not reported, and neither are the bindings of keys that the roots never
  reach. By default an unused binding fails verification.

### During constant evaluation

`verify_static` is `verify` evaluated by the compiler, and its report is the message of the
`static_assert` it is used in:

```text
examples/shop/module.hpp:144:22: error: static assertion failed: verification failed: 1 failure, 0 unused bindings

missing binding: std::string
    path: shop::Server -> dicxx::Subcontext<shop::OrderHandler> -> shop::OrderHandler -> shop::OrderService -> shop::OrderRepository -> shop::DataDir -> std::string
    needed by:
        make shop::DataDir {scene:provided} := shop::existing_data_dir(std::string) -> shop::DataDir (shop/module.hpp:71)
    under: repo:prod, scene:provided
    counterexample: repo:prod, scene:provided, world:real
```

That is the shop example with one annotation removed. The activation is still chosen when the
program runs; what the compiler has established is that every choice gives a plan.

A parent locator does not exist during constant evaluation: keys that the surroundings will supply
are declared with `Verification::provided`.

### The upstream verifier

Upstream's `PlanVerifier` checks axes one at a time and takes the choices of an axis from the tags
it sees. Gore recorded its answers and those of the upstream planner for four small modules
(distage-core 1.2.25, no exclusions):

| Module | Upstream verifier | Upstream planner |
| --- | --- | --- |
| `k` under `{x0:v1, x2:v1}` and under `{x0:v0}` | passes | under `x0:v1, x2:v0` the key is left unbound |
| `k` under `{x0:v1, x1:v0}` and under `{x0:v0, x1:v1}` | passes | unbound under `x0:v0, x1:v0` and `x0:v1, x1:v1` |
| `k` untagged and under `{repo:prod}`; `dummy` occurs nowhere | fails: the default is shadowed | under `repo:dummy` the default is selected |
| the same, with `repo:dummy` on a binding of an unrelated key | passes | the same |

This port, like Gore, reports the first two modules as failures with a counterexample and passes
the other two.

## Conformance

The solver is held to its references by recordings, which the tests replay; nothing below needs
a JVM, Go or the network when the tests run.

**Scala distage.** `tests/solver/corpus/distage-1.2.25.txt.gz` is Gore's conformance corpus,
unchanged: 56,459 questions and the answers of `io.7mind.izumi:distage-core_2.13:1.2.25`, for
4,000 random modules, each planned under every partial activation of its axes (39,184 of the
questions use a partial activation). `tests/solver/corpus_test.cpp` replays them:

| | Cases |
| --- | --- |
| same verdict, same definition per key, same modifications, same set members, same unbound keys | 52,885 |
| upstream refuses for the module-wide reason of difference 1 from Scala distage below, this port plans | 3,574 |
| any other difference | 0 |

These are the numbers that Gore's own replay gives. The modules have up to 10 keys and 4 axes of
2 or 3 choices; they contain definitions, set elements and modifications, and no cycles. The
corpus says nothing about cycles, subcontexts, exclusions or verification. In the 3,574 cases it
cannot show whether upstream would also have failed for a reason this port agrees with; the
refusal hides it.

`tests/core/corpus_api_test.cpp` replays the same 56,459 questions through the public interface:
every model becomes a `Module` built with `make`, `many` and `modify`, with enumerations as axes,
and is planned by the planner. The counts are the same (52,885 and 3,574, no other difference),
no plan differs from the answer of the solver, the order of steps is checked, and a counter in
every provider shows that planning and verification call none. The same program verifies each of
the 4,000 modules and compares the report with planning under every complete activation.

**Gore.** `tests/gore/corpus/gore-solver-742f5dd.txt.gz` holds what Gore's solver answers on 2,403
generated problems: 28,827 solutions (planning under the empty activation, under complete and
under partial ones) and 4,803 verdicts of verification, with every field of every answer: the
status and the definition of every key, modifications, members, the order, the issues, the
findings with their counterexamples, what is reached, used and unused, and the number of pairs
examined. The problems come from the generators of Gore's own tests and have what the corpus of
distage lacks: cycles, exclusions, provided keys and fallbacks. `tests/gore/replay_test.cpp` asks
`dicxx::solver` the same questions and compares field by field; there is no difference.
`tools/record-gore/record.sh` records the corpus again from a checkout of Gore and reproduces the
file byte for byte. One field is not Gore's: whether a verdict is vacuous (see "Differences from
Gore" below); the replay computes what it must be by trying every complete activation.

**Transcribed tests.** `tests/solver/solve_test.cpp` and `tests/solver/verify_test.cpp` are Gore's
`solve_test.go` and `verify_test.go`, with the expectations that Gore transcribed from upstream's
`AxisTest` and `PlanVerifierTest` (`tests/solver/upstream_expectations.hpp`).
`verify_agrees_with_exhaustive_planning` compares the verifier with planning under every permitted
complete activation on 40,000 random problems per run, with cycles, exclusions, provided keys and
fallbacks; `completions_preserve_a_successful_plan` checks the two facts of "Partial activations".

**The compiler.** `tests/solver/constexpr_test.cpp` asserts planning and verification inside
`static_assert`, and compares the answers that the compiler gives with those of the running
program for the hand-written cases.

**Deliberate defects.** 65 single changes of the solver, among them Gore's own list of solver
mutants, were run against the replay of Gore's answers while the port was made: 61 change an
answer and were noticed. Three of the others make the solver accept an invalid problem, which the
corpus does not contain; the transcribed tests notice them. One changes bookkeeping after the
budget is exhausted, when the verdict is already incomplete. A further change, tried
independently, survived both corpora and Gore's tests: swapping fallback and provided in "Unbound
keys". No recorded problem has a key with both; `a_fallback_comes_before_what_the_outside_provides`
now holds the order. The changes are not part of the test suite.

## Differences from Gore

Where Gore deliberately differs from Scala distage, this port follows Gore (the table of the next
section). It differs from Gore in what verification says about itself:

| | Gore | Here | Reason |
| --- | --- | --- | --- |
| 1 | Exclusions that forbid every activation: verification passes | The verdict is vacuous, and `ok()` is false | A verification that verified nothing must not look like one that did |
| 2 | The search for a permitted completion is unbounded | It has a budget; exhausting it gives an incomplete verdict | No work without a bound |
| 3 | The choices of an axis are listed when the axis is declared | The enumerators of an enumeration, without those annotated `dicxx::no_choice` | The language closes the list |

In everything else the solver gives Gore's answers, field by field; see "Conformance". The replay
of Gore's recorded verdicts holds the first difference to an enumeration of all complete
activations: 310 of the 4,803 recorded verdicts are vacuous here.

## Differences from Scala distage

They are Gore's, and this port keeps them:

| | Upstream | Here | Reason |
| --- | --- | --- | --- |
| 1 | A set element or a modification on an unset axis fails planning wherever it is in the module | Only when its key is reached | A module should not fail on a branch the roots do not use |
| 2 | An unbound key becomes an import; the failure comes at provisioning | A planning error, unless the key is provided or has a fallback | The planner knows the parent locator |
| 3 | Two set elements with one implementation are one element; if both are active, planning fails | Every element binding is an element | Closures cannot be compared, so bindings are identified by their definition |
| 4 | Modifications are applied in an unspecified order | In the order of definition | Determinism |
| 5 | A modification without a definition is planned into a degenerate chain | A planning error | The upstream result refers to itself |
| 6 | Cycles are resolved with proxies | A planning error | C++ has no runtime proxies |
| 7 | The choices of an axis are those that tags mention | The enumerators of the enumeration | A choice nobody mentions is still a configuration |
| 8 | The verifier checks each axis on its own | Exact: the verdict of planning under every permitted complete activation | The first two modules of the table above |
| 9 | A shadowed binding is a verification failure; so is a binding on an axis that is not saturated | One notion: a binding that is never selected although it could be | Both upstream checks approximate it |
