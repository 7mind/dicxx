# Mutation testing: a fixed list of deliberate defects

`mutants.py` lists single changes to the library. Each is a mistake that someone could plausibly
make in a rule that the documentation states: the activation rule, the translation of a module
into a plan, who owns a component and when its life ends, what a definition may say, when a plan
that the compiler made fits a module, when two types are one. `run.py` applies every change to a
copy of the tree and says whether the tests notice it. The working tree is never changed.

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
(the check that a module has the shape of the one a static plan was made from), `report` (what
`verify` makes of the verdict of the solver), `identity` (when two types, and two names of
keys, are the same) and `without-reflection` (the frontend for a compiler without static
reflection: which constructor a class is made by, what `dicxx_inject` and `dicxx_axis` say, the
scan of enumerators, the names of types, and what the compiler keeps of a report and of a plan).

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
   changes that only a sanitizer can see: they name `sanitize` (AddressSanitizer and
   UndefinedBehaviorSanitizer) or, one of them, `tsan` (ThreadSanitizer). The group
   `without-reflection` is built with `no-reflection`, GCC with the frontend that a compiler
   without static reflection gets, and two of its entries with `clang`: they change what only
   Clang compiles.
3. The tests that the entry names are taken in the order of the entry: what the test needs is
   built, then `ctest` runs it. The first test that notices ends the entry.
4. An entry that is expected to survive goes through every test of the preset instead.

A test **notices** a change when

- it fails;
- it does not end in time: ten times what it took in the unchanged tree, and at least the time
  limit. A solver that has lost the bounds of its search is noticed this way;
- its program does not build because a static assertion of a test fails, or cannot be evaluated:
  the constant evaluation that the test asked for throws, runs out of bounds, or does what no
  constant expression may do. The tests check most rules both at run time and during constant
  evaluation, so this is frequent.

A build that fails for any other reason proves nothing and makes the entry **invalid**: an error
in the library, a warning (warnings are errors), a static assertion of the library itself, a
constant of a test that cannot be evaluated where no static assertion of the test fails.

Before any entry, the unchanged copy is built as a whole and the tests in question are run there:
they must pass, and their times give the limits. `ctest` tells the command of a test only once
its program exists, which is why the unchanged copy is always built whole, once for every preset
that a selected entry names; that takes a minute or two each.

## The list

An entry has a group, a name that says which rule the change breaks, the file, the fragment and
its replacement, the tests that are expected to notice it, and what is expected:

- `noticed`: one of the named tests notices;
- `equivalent`: no test can notice, for the reason that the entry gives;
- `gap`: a test could notice and none does; the entry gives a scenario that would, one that was
  tried as a scratch test: it passes with the library as it is and fails with the change. When a
  test is written for a gap, the run reports the entry as `NOTICED` and fails until the entry is
  changed to `noticed` and names the test. The list has no gap at present.

When an entry is added:

- the fragment must occur exactly once in the file, so it usually carries a line of context;
- the change must compile without warnings: what it leaves unused has to be kept in use
  (`if (false && ...)`, `static_cast<void>(...)`);
- a change that only a sanitizer sees goes into a group of its preset (`Group('ownership',
  SANITIZE)`): the unchanged tree is then built with that preset as well;
- an entry that names a compile-failure test (a test that passes when the compiler prints the
  words of the library) names the control of that group first, the program that must build: only
  then is a change that does not compile at all found invalid;
- `python3 tools/mutants/run.py --only '<name>' --all-tests` tells which test notices a new entry.

## Results

`python3 tools/mutants/run.py`, 32 jobs, on a machine with 128 hardware threads that other work
shared: 383 entries in 1121 seconds (19 minutes), exit status 0. That is the unchanged tree built and
tested with the five presets, the 379 entries that end with the first test that notices, and the 4
entries that are expected to survive, each of which builds and runs every test. `--named-tests`
leaves that last part out. One entry alone takes two to three minutes, most of it the unchanged
tree.

| group | entries | noticed | equivalent | gap | unexpected |
| --- | ---: | ---: | ---: | ---: | ---: |
| solver | 90 | 89 | 1 | 0 | 0 |
| planner | 44 | 44 | 0 | 0 | 0 |
| ownership | 78 | 76 | 2 | 0 | 0 |
| definitions | 78 | 78 | 0 | 0 | 0 |
| static-plan | 26 | 25 | 1 | 0 | 0 |
| report | 22 | 22 | 0 | 0 | 0 |
| identity | 5 | 5 | 0 | 0 | 0 |
| without-reflection | 40 | 40 | 0 | 0 | 0 |
| total | 383 | 379 | 4 | 0 | 0 |

No entry that is expected to be noticed survives, none is a gap, and none is invalid. Of the 379
that are noticed, 300 are noticed by a test that fails, 76 by a static assertion of a test, and 3 by
a test that does not end in time (in the verifier of the solver).

The group `without-reflection` alone (`--group without-reflection`) takes three minutes: 16 of its
entries are noticed by a test that fails and 24 by a static assertion of a test. Many of its rules
are decisions of the readers of that frontend, and a change to one of them often makes the library
refuse a class of the test that states the rule, which is no failed assertion of a test and would
make the entry invalid. `tests/functoid/reader_decisions_test.cpp` therefore states such decisions
as static assertions alone, with no functoid made from the classes, and the entries name it.

Six of its entries are the rules that the corrections after a review of that frontend made: which
compiler gets the frontend, that an annotation does not go unread in it, that an argument with
which a constructor is read converts for the reader alone, which of the conversions that were
noted is the parameter, that a reference to a const pointer is no pointer, and that a class whose
data members are those of a base class has a base class. One correction has no entry. The name of
a type was a variable whose size a translation unit decided; it is a text of its own now, and no
single change of the new code makes it such a variable again. `test_core_names`, a program of two
translation units, holds the property.

The entries that are expected to survive were also tried against every test of the preset `sanitize`
(`--preset sanitize`): they survive there too. The one entry that needs ThreadSanitizer depends on
what two threads do at the same time; it was tried eleven times and noticed every time.

### The gaps of the first list

The first list, 280 entries against the library as it was then, had 23 entries that no test noticed
although one could. Every one is noticed now: 13 through tests that reviews of the library added in
the meantime, 10 through tests that were written for them. Such a test states the rule that it holds
the library to, and stands in the file of its area.

| group | entry | noticed by | where the test comes from |
| --- | --- | --- | --- |
| planner | sets: the step of a set carries its last declaration, not its first | `test_core_planner_test` | written for the entry |
| planner | order: a key takes the place of its first binding, not of the binding that was selected | `test_core_corpus_api_test` | a review of the library |
| planner | order: a key without a selected definition takes the place of its last binding | `test_core_corpus_api_test` | a review of the library |
| planner | plan: a dependency that two bindings of a step need is listed twice | `test_core_corpus_api_test` | a review of the library |
| ownership | failure: a provider that fails with an empty text has no description | `test_core_produce_test` | written for the entry |
| ownership | modification: only its first parameter receives the component as it is so far | `test_core_produce_test` | written for the entry |
| ownership | run: the value of the function is not destroyed after it was moved out | `test_core_produce_test` | written for the entry |
| ownership | subcontext: what the release after a failed extractor throws is dropped | `test_core_subcontext_lifetime_test` | a review of the library |
| ownership | subcontext: what an extractor throws leaves the run as an exception | `test_core_subcontext_lifetime_test` | a review of the library |
| ownership | subcontext: the exception of an extractor is not kept | `test_core_subcontext_lifetime_test` | written for the entry |
| ownership | run: what the caller gives for a key stays in the place of the component that the run makes for it | `test_core_subcontext_test` | written for the entry |
| ownership | subcontext: what the extractor acquires is released under the key of the last step | `test_core_subcontext_lifetime_test` | a review of the library |
| ownership | sanitizer: a component may start inside a unit of eight bytes | `test_core_sanitizer_test` | written for the entry |
| definitions | axis: a line break in a name is accepted | `test_core_axis_forms_test` | written for the entry |
| static-plan | shape: the order of the bindings is not part of it | `test_core_static_plan_shape_test` | a review of the library |
| static-plan | shape: the key of a binding is not part of it | `test_core_static_plan_shape_test` | a review of the library |
| static-plan | shape: the conditions of the bindings are not part of it | `test_core_static_plan_shape_test` | a review of the library |
| static-plan | shape: which choice of an axis a condition names is not part of it | `test_core_static_plan_shape_test` | a review of the library |
| static-plan | shape: which components a provider takes is not part of it, only how many | `test_core_static_plan_shape_test` | written for the entry |
| static-plan | shape: the type that a provider produces is not part of it | `test_core_static_plan_shape_test` | written for the entry |
| static-plan | shape: that a binding has defects is not part of it | `test_core_static_plan_shape_test` | a review of the library |
| static-plan | shape: the local dependencies of a subcontext are not part of it | `test_core_static_plan_shape_test` | a review of the library |
| static-plan | shape: the extractor of a subcontext is not part of it | `test_core_static_plan_shape_test` | a review of the library |

One of them has another name than in the first list, where it was "subcontext: the function receives
the component that a step made, not what the extractor made". That rule has moved in the library:
what the extractor made used to be written into the table of the run, and is an override for the
function now. An entry of its own breaks it there, and a test of a review notices. The fragment that
the old entry changes still decides something, which its new name says.

The budgets of a verification are newer than the first list. When the list was brought up to the
code, four changes to them were noticed by no test: a report that blames the budget of the search
when the budget of pairs ended the verification, one step more than the budget of the search allows,
a search that was cut short and counts as one that found nothing, and a negative budget of the
search that the solver accepts. `tests/core/verify_bounds_test.cpp` has the tests for them.

### Equivalent changes

| group | entry | why no test can notice it |
| --- | --- | --- |
| solver | cycles: a finished walk is recorded after the budget is exhausted | once the budget is exhausted no walk starts any more, so the keys that are then added to `done` are off the path, and entering one of them again ends at `spend()` whether or not `done` lists it. |
| ownership | close: a locator that is closed again goes through what it owns again | the first close empties the list of what the locator owns before it returns, so a second pass over that list releases nothing and reports nothing. |
| ownership | subcontext: runs are children of the parent of the locator that holds the subcontext | what a run takes from around it was looked up when the subcontext was made and is put into the table of the run before its first step, like what the caller gives: every key that a run looks up is in its own table, so no lookup goes on to the parent, and nothing else asks whose child a run is. |
| static-plan | table of bindings: the key is not part of the hash of a binding | the hash only places a binding in a table; two bindings are equal when they are one definition, whatever their hashes, so a weaker hash costs comparisons and changes no result. It was part of the shape of a static plan while that shape was a hash. |

In the third the library says a thing twice: a run is made a child of the locator that holds its
subcontext and never asks that locator for anything. A run without any parent was tried as well:
every test of `default` and of `sanitize` passes with it.

### After the last corrections of the library

The shape of a static plan is no hash any more: the plan keeps what planning reads from every
binding as numbers, names and types, and compares them. The entries that changed the hash were
written again for that code, with new ones: which definition a binding is among those of its
module, types compared as types and not by what they print, names and numbers compared at all. The
entry about the marks around the module of a subcontext went with the marks.

One of the new entries survived its first run: leaving the line and column of a definition out of
the shape. No test could have noticed, because the rule was wrong and not only untested: planning
does not read where a definition stands, so `thaw` refused modules for nothing. The library no
longer reads the place, and `a_module_of_the_same_shape_from_other_source_code_is_joined` holds
that.

One entry was added with a correction: `plan_static` rendered the plan that it had made, which
cost a third of its constant evaluation and more under a long file name. The entry puts the
rendering back; `a_plan_that_was_made_has_no_message` notices it, and so does the compilation
under a file name of 2,000 characters with a limit (`static_plan.cost.long_file_name`).
