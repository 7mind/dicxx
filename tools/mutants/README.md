# Mutation testing: a fixed list of deliberate defects

`mutants.py` lists single changes to the library. Each is a mistake that someone could plausibly
make in a rule that the documentation states: the activation rule, the translation of a module
into a plan, who owns a component and when its life ends, what a definition may say, when a plan
that the compiler made fits a module. `run.py` applies every change to a copy of the tree and
says whether the tests notice it. The working tree is never changed.

The tool follows `internal/tools/mutate` of Gore (github.com/7mind/gore, MIT licence, Copyright (c)
2026 Septimal Mind) at revision 742f5dd; the entries of the group `solver` that the list marks
"Gore" are its mutants of the solver, transliterated.

## Running it

In a shell that has the toolchain of the project (`nix develop`: cmake, ninja, the compiler) and
`python3` (3.9 or later; only the standard library is used):

    python3 tools/mutants/run.py                      # every entry
    python3 tools/mutants/run.py --only '<name>'      # one entry, by its exact name
    python3 tools/mutants/run.py --group planner      # one group
    python3 tools/mutants/run.py --match subcontext   # the entries whose name contains the text
    python3 tools/mutants/run.py --list               # the entries, without running them

The groups are `solver` (the activation rules), `planner` (the translation of a module into a
problem of the solver and of its answer into a plan), `ownership`, `definitions`, `static-plan`
(the check that a module has the shape of the one a static plan was made from) and `report` (what
`verify` makes of the verdict of the solver).

| Option | Meaning |
| --- | --- |
| `--jobs N` | compilers and tests that run at the same time; 32 by default, fewer on a smaller machine |
| `--time-limit S` | the least time that a test gets, 60 seconds by default; see below |
| `--named-tests` | try the entries that are expected to survive against the tests they name only: quicker, and blind to a gap that another test has closed |
| `--all-tests` | go on with every test of the preset when an entry survives the tests it names: tells who else notices it |
| `--preset P` | build every selected entry with the preset `P` instead of its own |
| `--verbose` | quote the end of the output of the test that noticed |
| `--keep`, `--scratch D` | keep the copies of the tree; make them in the directory `D` |

The exit status is 0 when every entry had the outcome that the list expects, 1 when one had not,
and 2 when nothing can be said: a fragment of the list does not occur exactly once in its file
(the code has moved on), the tests fail without any change, or the run was stopped. A run that is
interrupted or sent SIGTERM ends what it started and removes its scratch directory.

## What happens to an entry

1. The tree is copied into a scratch directory, without build trees and without what Git ignores,
   and the one fragment of the entry is replaced in the copy.
2. The copy is configured with the preset of the entry. That is `default`, except for the few
   changes that only AddressSanitizer can see, which name `sanitize`.
3. The tests that the entry names are taken in the order of the entry: what the test needs is
   built, then `ctest` runs it. The first test that notices ends the entry.
4. An entry that is expected to survive goes through every test of the preset instead.

A test **notices** a change when

- it fails;
- it does not end in time: ten times what it took in the unchanged tree, and at least the time
  limit. A solver that has lost the bounds of its search is noticed this way;
- its program does not build because a static assertion of a test fails, or cannot be evaluated
  because the constant evaluation that the test asked for throws or runs out of bounds. The tests
  check most rules both at run time and during constant evaluation, so this is frequent.

A build that fails for any other reason proves nothing and makes the entry **invalid**: an error
in the library, a warning (warnings are errors), a static assertion of the library itself.

Before any entry, the unchanged copy is built as a whole and the tests in question are run there:
they must pass, and their times give the limits. `ctest` tells the command of a test only once
its program exists, which is why the unchanged copy is always built whole; that takes a minute.

## The list

An entry has a group, a name that says which rule the change breaks, the file, the fragment and
its replacement, the tests that are expected to notice it, and what is expected:

- `noticed`: one of the named tests notices;
- `equivalent`: no test can notice, for the reason that the entry gives;
- `gap`: a test could notice and none does; the entry gives a scenario that would. Each of them
  was tried once as a scratch test: it passes with the library as it is and fails with the change.
  When a test is written for a gap, the run reports the entry as `NOTICED` and fails until the
  entry is changed to `noticed` and names the test.

When an entry is added:

- the fragment must occur exactly once in the file, so it usually carries a line of context;
- the change must compile without warnings: what it leaves unused has to be kept in use
  (`if (false && ...)`, `static_cast<void>(...)`);
- an entry that names a compile-failure test (a test that passes when the compiler prints the
  words of the library) names the control of that group first, the program that must build: only
  then is a change that does not compile at all found invalid;
- `python3 tools/mutants/run.py --only '<name>' --all-tests` tells which test notices a new entry.

## Results

`python3 tools/mutants/run.py`, 32 jobs, on a machine with 128 hardware threads that other work
shared: 280 entries in 1547 seconds (26 minutes), exit status 0. Of that, about 4 minutes build and
test the unchanged tree with both presets, 5 minutes go to the 255 entries that end with the first
test that notices, and 17 minutes to the 25 entries that are expected to survive, each of which
builds and runs every test. `--named-tests` leaves that last part out. One entry alone takes two to
three minutes, most of it the unchanged tree.

| group | entries | noticed | equivalent | gap | unexpected |
| --- | ---: | ---: | ---: | ---: | ---: |
| solver | 80 | 79 | 1 | 0 | 0 |
| planner | 44 | 40 | 0 | 4 | 0 |
| ownership | 68 | 58 | 1 | 9 | 0 |
| definitions | 53 | 52 | 0 | 1 | 0 |
| static-plan | 19 | 10 | 0 | 9 | 0 |
| report | 16 | 16 | 0 | 0 | 0 |
| total | 280 | 255 | 2 | 23 | 0 |

No entry that is expected to be noticed survives, and no entry is invalid. Of the 255 that are
noticed, 213 are noticed by a test that fails, 39 by a static assertion of a test, and 3 by a test
that does not end in time (all three in the verifier of the solver).

The entries that are expected to survive were also tried against every test of the other preset
(`--preset sanitize`, and `--preset default` for the entry of the sanitizer): they survive there
too.

### Gaps

Changes that no test notices although one could. The scenario is the smallest one found that passes
with the library as it is and fails with the change.

| group | entry | a scenario that would notice it |
| --- | --- | --- |
| planner | sets: the step of a set carries its last declaration, not its first | two declarations of one set in one module, `many<P>()` and `many<P>().add<A>()`: `Step::binding` of the step of `Set<P>` is the first of them. |
| planner | order: a key takes the place of its first binding, not of the binding that was selected | `make<Late>().tagged(Mode::test)`, `make<Early>()`, `make<Late>().tagged(Mode::prod)`, planned under `Mode::prod` for both roots: the step of `Early` comes before the step of `Late`. |
| planner | order: a key without a selected definition takes the place of its last binding | `many<P>().add<A>()`, `make<Early>()`, `many<P>().add<B>()`, planned for both roots: the step of `Set<P>` comes before the step of `Early`. |
| planner | plan: a dependency that two bindings of a step need is listed twice | a component and a modification of it that both take `Config`: `Step::dependencies` of its step names `Config` once. |
| ownership | failure: a provider that fails with an empty text has no description | a provider that returns `std::unexpected(std::string())`: the message of the cause of the `ProvisioningError` is "the provider reported a failure without a description". |
| ownership | modification: only its first parameter receives the component as it is so far | `modify<Logger>().by([](Logger& log, const Logger& again) { log.prefix += again.prefix; })`: the locator is produced, and both parameters were the component as it is so far. |
| ownership | run: the value of the function is not destroyed after it was moved out | `Injector::run` with a function that returns an object of a class that counts its constructions and destructions: when the result of the run is gone, no object of the class is alive. |
| ownership | subcontext: what the release after a failed extractor throws is dropped | a run whose extractor returns an error while the release function of a `Resource` of the run throws: the `ProvisioningError` in the `RunError` lists the `ReleaseError` in `cleanup`. |
| ownership | subcontext: what an extractor throws leaves the run as an exception | a run whose extractor throws: the run returns a `RunError` with a `ProvisioningError` whose message is what was thrown, and nothing leaves the run as an exception. |
| ownership | subcontext: the exception of an extractor is not kept | a run whose extractor throws: `Failure::exception` of the cause of the `ProvisioningError` holds what was thrown. |
| ownership | subcontext: the function receives the component that a step made, not what the extractor made | a subcontext of `int` whose module binds `int` to 1 and whose extractor returns that `int` plus 41: the function of a run receives 42. |
| ownership | subcontext: what the extractor acquires is released under the key of the last step | an extractor that returns a `Resource<Handle>` whose release function throws: the `ReleaseError` of the run names the key of `Handle`, not the key of the component that the run made last. |
| ownership | sanitizer: a component may start inside a unit of eight bytes | two components of one byte made one after the other, with the sanitizer: the byte before the second one is marked (`__asan_address_is_poisoned`). |
| definitions | axis: a line break in a name is accepted | an enumeration with `[[=dicxx::named("a\nb")]]` as an axis does not compile, and the compiler prints the words of the library, as it does for a space and for a tab. |
| static-plan | shape: the order of the bindings is not part of it | a plan made from `module(config, logger)` is not thawed with `module(logger, config)`, built from the same two definitions. |
| static-plan | shape: the key of a binding is not part of it | a plan made from the instance for `Base` of a function template with `make<K>().from<Impl>()` is not thawed with the module of its instance for another base of `Impl`. |
| static-plan | shape: the conditions of the bindings are not part of it | a plan made from a function template with `make<Config>().tagged(Tag)` for `Mode::test` is not thawed with the module of its instance for a choice of another axis. |
| static-plan | shape: which choice of an axis a condition names is not part of it | a plan made from a function template with `make<Config>().tagged(Tag)` for `Mode::test` is not thawed with the module of its instance for `Mode::prod`. |
| static-plan | shape: which components a provider takes is not part of it, only how many | a plan made from a function template with `make<Logger>().from(closure)` for a closure that takes `const Left&` is not thawed with the module of its instance for a closure that takes `const Right&`. |
| static-plan | shape: the type that a provider produces is not part of it | a plan made from a function template with `make<Logger>().from(closure)` for a closure that returns `Logger` is not thawed with the module of its instance for a closure that returns a class derived from `Logger`. |
| static-plan | shape: that a binding has defects is not part of it | a plan made during constant evaluation from a function with `make<Logger>().from(pointer)`, for a pointer to a function, is not thawed with the module that the function builds from a null pointer, whose binding has the defect "the function is null" only at run time. |
| static-plan | shape: the local dependencies of a subcontext are not part of it | a plan made from `make_subcontext<Handler>(m).local<Request>()` is not thawed with the module in which the same subcontext declares no local dependency. |
| static-plan | shape: the extractor of a subcontext is not part of it | a plan made from `make_subcontext<int>(m)` is not thawed with the module in which the same subcontext has an extractor. |

### Equivalent changes

| group | entry | why no test can notice it |
| --- | --- | --- |
| solver | cycles: a finished walk is recorded after the budget is exhausted | once the budget is exhausted no walk starts any more, so the keys that are then added to `done` are off the path, and entering one of them again ends at `spend()` whether or not `done` lists it. |
| ownership | close: a locator that is closed again goes through what it owns again | the first close empties the list of what the locator owns before it returns, so a second pass over that list releases nothing and reports nothing. |
