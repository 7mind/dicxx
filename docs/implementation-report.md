# Implementation report

What was asked for, what exists, how it was checked, what is not done. Written on 7 December 2026
and brought up to date with the repository since; the numbers are those of the commit that last
changed this file, measured on one machine (x86_64-linux, GCC 16.2.0 and Clang 23.1.5).

## What exists

dicxx is a header-only C++26 library: distage with Gore's semantics, with the module as constexpr
data, so that one function builds a module for the compiler, which verifies every assembly in a
`static_assert`, and for the running program, which chooses an assembly when it starts.

| Part | Where | Checked by |
| --- | --- | --- |
| Solver: planning and exact verification on integer problems, a transcription of Gore's `internal/solver` | `include/dicxx/solver/` | a port of Gore's solver tests; the recorded answers of distage 1.2.25 (56,459 cases: 52,885 agree, 3,574 differ only by upstream's module-wide check, none otherwise); Gore's own answers on 2,403 generated problems, field by field (28,827 solutions, 4,803 verdicts, no difference); verification against planning under every complete activation on 40,000 random problems per run; the same inside `static_assert` |
| Functoid: a function with the list of what it needs, read by reflection | `functoid.hpp`, `provider.hpp`, `detail/reflect.hpp` | `tests/functoid/`: extraction from functions, closures, constructors and aggregates, names by annotation, explicit signatures, all combinators, 32 compile-failure tests on the words of the diagnostics |
| Axes, activations, definitions, modules | `axis.hpp`, `binding.hpp`, `module.hpp` | ports of Gore's `module_test.go` and `planner_test.go`; compile-failure tests |
| Planner and plans | `planner.hpp`, `plan.hpp` | the port of `planner_test.go`; the distage corpus again through the public interface, with a counter that shows that planning and verification call no provider |
| Provisioning, locators, resources | `locator.hpp`, `injector.hpp`, `resource.hpp`, `set.hpp` | a port of `produce_test.go`; tests of ownership (types that can be neither copied nor moved, multiple and virtual inheritance, stable addresses, alignment, reverse order, a failure at every provider call); everything under AddressSanitizer and UndefinedBehaviorSanitizer; concurrency under ThreadSanitizer |
| Verification, at run time and by the compiler | `verify.hpp` | a port of `verify_test.go`; 37 scenarios asserted inside the compiler and compared with the report at run time; compile-failure tests that show the report as the compiler prints it |
| Plans made by the compiler | `static_plan.hpp` | the thawed plan against the plan of planning; a matrix of modules that differ in one thing, each refused |
| Subcontexts, factories | `subcontext.hpp`, `factory.hpp` | a port of `subcontext_test.go`; tests of the life of a subcontext, also with threads; factory tests |
| Command line and role launcher: several entrypoints of one application, tasks and services, `-u axis:choice`, bundled roles, stopping on signals, a check of every role under every activation, also in a `static_assert` | `include/dicxx/cli/`, `include/dicxx/roles/` | ports of all 48 tests of Gore's `cli`, `roles` and shop launcher; its recorded command-line corpus (34,425 lines, all agree); the help text byte for byte; the stopping tests under ThreadSanitizer |
| Examples | `examples/quickstart`, `examples/shop` (also as a role application) | their recorded outputs; the shop's tests, ported from Gore; the shop assembled from its command line |
| A second frontend, for a compiler without static reflection: Clang 23, and GCC on request | `detail/config.hpp`, `detail/printed.hpp`, `detail/reflect_classic.hpp`, `detail/construction_classic.hpp`, `detail/injection.hpp`, `detail/static_plan_classic.hpp`; `dicxx_inject`, `NamedParameter`, `AxisDeclaration` for both frontends | the whole suite under three more configurations (`no-reflection`, `clang`, `clang-sanitize`); the tests of the readers under every configuration; an application that both frontends compile to the same plans and reports (`tests/core/portable_test.cpp`), and one whose classes all say how they are constructed (`tests/core/without_detection_test.cpp`), both built without the detection of constructors; the classes that the detection makes otherwise than reflection does (`tests/core/detection_test.cpp`); 42 deliberate defects; probes for what each compiler does |
| That frontend with the standard libraries that a machine without GCC 16 has: that of LLVM 23, and those of GCC 13 to 15 | `detail/move_only_function.hpp` and `detail/whole_write.hpp`, which stand in where a standard library has no `std::move_only_function` or no `std::osyncstream` that can be used; `roles::write_whole` | the whole suite under three more configurations (`clang-libcxx`, `clang-libcxx-sanitize`, `clang-libstdcxx13`); the tests of the replacements under every configuration, where they are compared with the standard facilities; probes for what each standard library has and does |

`docs/architecture.md` has the map of tests in full. `docs/api.md` is a tour of the interface that
is compiled and run as a test.

## The acceptance criteria of the task

| Criterion | State | Evidence |
| --- | --- | --- |
| Builds reproducibly with a pinned C++26 compiler | yes | `flake.nix`, `flake.lock`; `nix build` runs the tests, and `nix build .#clang`, `.#clang-libcxx` and `.#clang-libstdcxx13` run them with Clang 23 and three standard libraries |
| Static reflection extracts provider metadata | yes | `detail/reflect.hpp`; `docs/reflection.md`; ten probes in `probes/` |
| Functoids of any arity without generated families | yes | one variadic implementation; `tests/functoid/extraction_test.cpp` |
| Functoids typed, composable, introspectable | yes | `Functoid<X>`; `tests/functoid/combinators_test.cpp`, `compile_time_test.cpp` |
| Axes are first-class and declarative | yes | enumerations, `Axis<E>`, `dicxx::named`, `dicxx::no_choice`; `docs/activation-semantics.md` |
| Activation semantics agree with Gore | yes | the replay of Gore's answers, `tests/gore/` |
| The Scala corpus is replayed, deviations documented | yes | `tests/solver/corpus_test.cpp`, `tests/core/corpus_api_test.cpp`; `docs/activation-semantics.md`, "Conformance" and "Differences" |
| Root-driven pruning | yes | `tests/core/planner_test.cpp`; the shop's tests name the steps that must be absent |
| Activation chosen at run time | yes | `examples/shop/main.cpp` reads it from the command line |
| Exact symbolic verification | yes | `solver/verify.hpp`, a transcription of Gore's |
| Verification tested against exhaustive planning | yes | `tests/solver/verify_test.cpp`, `tests/core/verify_test.cpp`, `tests/core/corpus_api_test.cpp` |
| Representative graphs verified during compilation | yes | the shop: eight assemblies in one `static_assert`; limits in `docs/compiler-support.md` |
| One implementation for the compiler and the program | yes | `verify_static` calls `verify`; there is no second resolver |
| Invalid graphs fail compilation with a usable message | yes | `tests/core/static_verify_fail.cmake`; the README shows the output |
| Modules and plans are reusable | yes | immutable values; tests of determinism and of repeated production |
| Constructors run only during provisioning | yes | the counters in `tests/core/corpus_api_test.cpp` and `tests/core/verify_test.cpp` |
| Types that can be neither copied nor moved | yes | `tests/core/ownership_test.cpp` |
| Interfaces and multiple inheritance | yes | `tests/core/ownership_test.cpp`, `tests/core/virtual_inheritance_test.cpp` |
| A failure halfway releases what was acquired | yes | `tests/core/produce_test.cpp`: every provider call of a plan fails in turn |
| Destruction in reverse order | yes | the same tests |
| The integration example under several activations | yes | `examples/shop/shop_test.cpp` and three runs from the command line |
| All tests pass; sanitizers report nothing | yes | see "How to check" |
| Public interface and ownership documented | yes | `docs/api.md`, `docs/ownership.md` |

## Where the result differs from the sketches of the task

The task called its API examples design targets. These are the differences, each a choice of the
implementer that the owner may strike:

| The task's sketch | Here | Why |
| --- | --- | --- |
| namespace `distage`, `di::module_of`, `from_type<T>()` | namespace `dicxx`, `module(...)`, `from<T>()`, `from<&f>()`, `from<^^f>()`, `from(callable)` | the project is named dicxx; one name `from` for every source |
| `inline constexpr auto app = di::module_of(...)` | `constexpr Module app() { return module(...); }` | a module allocates, and an object that allocates cannot be a `constexpr` variable; a function can be evaluated by the compiler and called by the program |
| `static_assert(di::check(app, roots))` | `constexpr auto wiring = verify_static(app, Verification().roots<...>()); static_assert(wiring.ok, wiring.message);` | the report is the message of the assertion |
| axes declared as objects, `di::axis<Repo>("repo")`, `repo.is(Repo::prod)` | the enumeration is the axis, `tagged(Repo::prod)`; `Axis<Repo>` and `.is(...)` exist for those who prefer them; names by `dicxx::named` | no second declaration to keep in step with the enumeration |
| `di::key<Database, "primary">`, `get<Database, "primary">()` | `key_of<Database>("primary")`, `get<Database>("primary")` | names are ordinary texts, also ones read at run time |
| `functoid<Result, Dependencies, Callable>` | `Functoid<Result>`; the dependencies are a value, the call is erased | `annotate_arg`, `add_dependency` and the module change dependencies as values; the same object is read by the compiler |
| `di::factory<Handler(Request)>` | `std::function<Handler(Request)>` made by `factory<...>()` or `factory_of<...>()` | a type the application already knows |
| `annotate_arg<0, "primary">()` | `annotate_arg(0, "primary")` | a position out of range is a definition error with the position of the binding |

## What independent review found

Two reviewers who had not written the code read the ownership layer and the newer parts, with the
rule that a finding blocks only with a reproduction. They found, and the corrections with their
tests are in the history:

- a data race between runs of a subcontext on another thread and the production of the
  application; `extract_with` replacing the component of the key for nested subcontexts;
- type identity that depended on the translation unit: first through the position of a
  declaration, then, in the check of the correction, through the printed name (GCC prints one
  specialisation in two ways). Identity is now decided by the language during constant
  evaluation and by one address at run time, and nothing semantic depends on a name;
- distinct types that were one type to a `static_assert`, so that verification by the compiler
  passed a module with a missing binding;
- a static plan joined with a module of another shape;
- smaller ones: aliases that made a second object, factories that accepted `T&&`, names dropped
  by `constructor_with`, unused bindings listed in a report that proves nothing.

Each reviewer then checked the corrections of the own findings, and the second check found one
more of the same kind (the printed name), which was corrected and checked a last time.

A third reviewer read the frontend without static reflection after it was written, by the same
rule, and found five things, each of which could wire an application otherwise than the other
frontend does, or read memory that is not there:

- GCC without `-freflection` got that frontend unasked, and accepts an annotation without reading
  it: an application written for reflection compiled and was wired without its names. The library
  stops there again, and its annotations do not compile in the frontend that reads none;
- the name of a type was a variable whose size followed what a translation unit printed. Two
  units that print one type with two lengths read beyond the end of the one that the linker kept.
  A name is a text of its own now, with its own length, whichever unit printed it;
- a constructor template whose constraint asks what its argument converts to was read as the
  constructor, `Timeout(int)` for a class that is made from a `Config`. The arguments with which
  a class is tried convert for the reader alone now, and such a class is read as with reflection;
- a reference to a const pointer was read as the pointer, which is another dependency;
- a class whose data members are those of a base class was taken for an aggregate without one.

Three smaller ones went with them: a constant pointer to a function that is null, an enumeration
in a class template whose enumerators Clang had not instantiated yet, and a message that was not
true of a class with a constructor beside a template. Each correction has a test that failed
before it, and the programs of two translation units for the second are run under the sanitizers
of both compilers.

A second reading, of the corrected code, found two more in the reader of constructors. A
constructor beside a constructor template that takes any number of arguments, or whose last
parameter has a default argument, was read as the template with the fewest arguments: `Service()`
for a class that reflection makes from a `Config`, and no diagnostic. And of two constructors of
which one ends with an ellipsis, Clang read that one since the correction of the third finding,
where reflection and GCC say that there are several. What takes an argument as it is may take
fewer arguments too, and is then not told from a constructor; so no constructor is read beside it
now, and the class says which to use. That refuses two kinds of classes which were read before,
and read as reflection reads them: a constructor beside a template that takes another number of
arguments, and a constructor with an ellipsis that is the only one. The same reading found three
sentences of [reflection.md](reflection.md) that a command contradicted: that `dicxx_inject` is
enough for every class, that a constructor with an ellipsis is found where reflection finds none,
and that one compiler has the same names in both frontends.

A third reading looked for classes that the reader of constructors still makes in another way than
reflection does, without a diagnostic, and found a kind that no further condition closes. Such a
class has a constructor that reflection reads and the reader cannot see (ambiguous with an
overload that is deleted, private or protected; a `std::any` taken by value; a deleted template
before it; seventeen parameters) and, beside it, a constructor that is inherited or a constructor
template whose parameters all convert. The reader learns how many converted arguments make a
class, and not which declaration takes them. A library that wires an application must not do it
in another way than its user wrote, so the search for a constructor is no longer what a user gets.
Without static reflection a class that is no aggregate is constructed by what it declares with
`dicxx_inject`, or by what its binding says, and a class that declares nothing does not compile as
a component. `DICXX_CONSTRUCTOR_DETECTION` asks for the search, and
[reflection.md](reflection.md), "What the detection cannot see", says what there is to know first.
`tests/core/detection_test.cpp` has the classes of that reading and holds each to what reflection,
the detection and the default do with it; `tests/core/without_detection_test.cpp` is an
application as the default asks for it; and what the documents show as code for both frontends,
and the examples, are built without the macro. The library's own components of roles (`Help`,
`RunAllTasks` and `RunAllRoles`) declare their constructors for the same reason: `test_roles_docs`,
`roles_doc_shop`, `example_shop_launcher` and `example_shop_launcher_test` are built without the
macro and hold them to the rule. The same reading found that the first of the three sentences
above was still wrong, as it had been corrected, for one class: a parameter that is taken by value
and cannot be copied receives no component, and its class is refused by every frontend, with
`dicxx_inject` as without it (`functoid.misuse.inject_a_value_that_cannot_be_copied`).

Deliberate defects are kept as a tool: `tools/mutants/` applies a fixed list of single changes of
the library and says which the tests notice: 343 for the code that both frontends share and for
the frontend with reflection, and 42 for the frontend without. The first list had 23 changes that
no test noticed although one could; tests were written for them. The last run, on the code as it
is: 381 noticed, 4 that no test can notice, for reasons that the list gives, and none left over
(`tools/mutants/README.md`). One change that survived was not a missing test but a wrong rule: a
static plan read where a definition stands in its file, which planning does not, and refused
modules for nothing.

Checking the figures of the benchmarks found one more thing that no reader had: `plan_static`
rendered every plan it made, a third of what it cost the compiler, and more the longer the path of
the source file. It no longer does; a test compiles a plan under a file name of 2,000 characters
with a limit on the operations.

The command line and the role launcher were written after the reviews and were read by nobody but
their author; their tests are ports of Gore's. The same holds for what stands in where a standard
library lacks a facility: its tests compare it with the standard facility where there is one.

## Known limits

- **Two compilers, and the standard libraries that were tried.** GCC 16.2.0 with its standard
  library, and Clang 23.1.5 with that of GCC 16.2.0, with that of LLVM 23.1.5 and with that of
  GCC 13.5.0, on x86_64-linux; with those of GCC 14.4.0 and 15.3.0 the suite was run once by
  hand. The flake names aarch64-linux, which was not built. The solver alone also compiles as
  C++23. With the standard library of GCC 13 the quickstart and the shop are not built: they
  print with `<print>`, which it does not have. `docs/compiler-support.md`, "Standard libraries",
  has what each library lacks, what stands in, and what follows for an application.
- **With the standard library of LLVM the library has locks of its own for what it writes.** The
  `std::osyncstream` of LLVM 23 is experimental and does not flush, so the log of the launcher and
  the output of the roles do not go through it. A component that writes to the same stream
  through a `std::osyncstream` of its own is not kept apart from them; `roles::write_whole` is.
- **Clang reads less.** It has no static reflection, and gets a frontend that reads a function,
  the data members of an aggregate, one call operator and the enumerators from -128 to 127. No
  annotation, no names of parameters, and no constructor that its class does not declare: a class
  with a constructor has one line more than with reflection,
  `using dicxx_inject = void(const Config&, Logger&);`, and a class without it does not compile as
  a component. The choices of an axis stand in the order of their values. A class and an
  enumeration say the rest with `dicxx_inject` and `dicxx_axis`, which both frontends read.
  `docs/api.md`, "One source for both frontends", and `docs/reflection.md`, "Without static
  reflection", have every limit with its test.
- **The detection of constructors is an option with a known hazard.**
  `DICXX_CONSTRUCTOR_DETECTION` lets that frontend look for the constructor of a class that
  declares none. For some classes it finds another constructor than reflection reads, and nothing
  says so (`docs/reflection.md`, "What the detection cannot see"; `tests/core/detection_test.cpp`).
  It finds a constructor by friend injection, a technique that the committee has an open issue
  against (CWG 2118). The default uses neither.
- **Clang verifies less within its default limit.** It stops a constant evaluation after
  1,048,576 steps: a chain of about 90 components is verified without a flag, against 240 with
  GCC.
  `-fconstexpr-steps` lifts the limit; two programs of the suite need it.
- **What the compiler keeps without reflection has a capacity.** A report of `verify_static` is
  cut at 4096 characters and says so, and a plan of `plan_static` that needs more than 4096
  entries of a table is not made; two macros set the capacities.
- **Cost for the compiler.** Including the library costs about 1.4 s per translation unit over
  the standard headers it includes. A program of 100 components compiled in 28 s with `-O2`
  against 0.4 s for the same application wired by hand. Verification by the compiler costs about
  130,000 counted operations per binding of a plain chain, more for an application with axes and
  sets. Within GCC's default limit the compiler verifies a chain of 240 components and a generated
  application of 100; it plans that application at 140 components and not at 150.
  `-fconstexpr-ops-limit` lifts the limit. The report as the message of a
  `static_assert` must be static text (`StaticReport`), or the compiler evaluates it once per
  character. See `docs/compiler-support.md`.
- **Cost for the running program.** Assembling an application through the library takes 600 to
  1,100 times as long as constructing the same objects by hand: 0.18 ms against 0.16 us for 100
  components, most of it in building the module and planning. It is paid once per
  assembly; reaching a component afterwards is a reference. `benchmarks/README.md` has the tables,
  measured on one shared machine.
- **Verification of axes in a chain** needs a number of partial activations that doubles with
  every axis (16 axes: 2.5 s); axes side by side cost three pairs each. The algorithm is Gore's.
- **Not zero-cost.** Nothing here supports such a claim, and none is made.
- **Exceptions are required**; `-fno-exceptions` is refused with a message.
- **Shared libraries.** One type has one identity within a program that is linked as one. Across
  shared objects with hidden visibility it may have two; this was not tried.
- **Lifetimes are documented, not enforced.** A child locator must end before its parent, a copy
  of a factory must not outlive its locator, `close()` must not run beside anything else. Under
  AddressSanitizer the library marks destroyed components, so that a use after close is reported.
- **A component kept through `std::shared_ptr` whose destructor throws** ends the program.
- **A pointer to a function that is null**, given as a value, is found when the program runs, not
  by the compiler; given as a template argument, `functoid<F>()`, it does not compile.
- **A static plan** knows no parent locator, and is joined only with a module of the same shape.
- **A key that is declared local and also bound** in the module of a subcontext is made by the
  binding, without a word (as in Gore).

## Not done

- **Specialised execution of a static plan** (the task's mode C). One experiment: with the plan
  as a template argument the calls of the providers are direct instead of indirect; GCC did not
  inline them at `-O2` in that experiment. Nothing of it is in the library.
- **Cancellation and asynchronous release.** There is no context; `close()` is synchronous.
- **Of Gore's launcher**: a context passed to roles (a `std::stop_token` is a component instead),
  one component under two role names (refused), local time in the log (UTC). `docs/roles.md`,
  "Differences from Gore".
- **What Gore does not port either**: weak sets, automatic sets, `Roots.Everything`, locator
  privacy, by-name parameters, configuration, plugins, the testkit.
- **A fuzzing harness.** The random tests use generators with fixed seeds; no coverage-guided
  fuzzer was run.
- **Other compilers and libraries.** MSVC was not tried, and neither was a standard library of
  GCC before 13 or of LLVM before 23. The frontend with reflection for Clang waits for Clang to
  implement reflection: nothing in it is specific to GCC but the workarounds that
  `docs/upstream-reference.md` lists. GCC 14 and 15 lack a language facility that the frontend
  without reflection uses, a structured binding that introduces a pack; Clang 21 and 22 have it,
  and were tried once (`docs/compiler-support.md`). The sanitizers of Clang were run with the
  standard libraries of GCC 16 and of LLVM; ThreadSanitizer with GCC alone.

## How to check

    nix develop
    cmake --preset default  && cmake --build --preset default  && ctest --preset default
    cmake --preset sanitize && cmake --build --preset sanitize && ctest --preset sanitize
    cmake --preset tsan     && cmake --build --preset tsan     && ctest --preset tsan
    cmake --preset clang    && cmake --build --preset clang    && ctest --preset clang
    cmake --preset clang-libcxx && cmake --build --preset clang-libcxx && ctest --preset clang-libcxx
    nix build                                   # builds and runs the tests in the sandbox
    nix build .#clang                           # the same with Clang 23
    nix build .#clang-libcxx .#clang-libstdcxx13   # and with the standard libraries of LLVM and of GCC 13
    python3 tools/mutants/run.py --list         # the deliberate defects
    tools/record-gore/record.sh <gore checkout> # records Gore's answers again, byte for byte

`default` is an optimised build, `sanitize` a debug build with AddressSanitizer and
UndefinedBehaviorSanitizer, `tsan` an optimised build with ThreadSanitizer; `debug` and `release`
exist as well. `clang` and `clang-sanitize` build with Clang 23, and `no-reflection` builds with
GCC the frontend that Clang gets. `clang-libcxx`, `clang-libcxx-sanitize` and `clang-libstdcxx13`
build with Clang 23 and another standard library than that of GCC 16. The verdict of a run is the
exit status of `ctest`.
