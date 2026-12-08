# Architecture

## Phases

```text
constexpr Module app()                    typed C++ declarations: make, many, modify, make_subcontext
            |
            v
  reflection frontend                     functoid.hpp, detail/reflect.hpp: parameters, names,
            |                             constructors; one generated call per signature
            v
  Module: bindings as data                keys, kinds, conditions, dependencies; no application code runs
            |
            v
  compile to the graph IR                 planner.hpp: keys, axes and bindings numbered from zero
            |
            v
  dicxx::solver                           solver/: the semantics, on integers, constexpr
       |          |
       v          v
     solve      verify                    one function selects bindings for both
       |          |
       v          v
     Plan       Report                    plan.hpp, verify.hpp: translated back to keys and bindings
       |
       v
   Executor                               locator.hpp: runs the providers of the steps in order
       |
       v
   Locator                                owns the components; destroys them in reverse order
```

Everything above the executor is `constexpr`. The same functions run when the program runs and
when the compiler evaluates a `static_assert`:

| At run time | During constant evaluation |
| --- | --- |
| `plan(module, activation, roots)` | `plan_static(app, activation, roots)`: a `StaticPlan` |
| `verify(module, verification)` | `verify_static(app, verification)`: a `StaticReport` |

There is no second implementation of binding resolution. `verify_static` calls `verify`, and
`plan_static` calls `plan`; the results leave constant evaluation as text and tables in static
storage.

What holds, and where it is checked:

| Property | Enforced by | Checked by |
| --- | --- | --- |
| A module describes a family of graphs and is immutable | every step of the DSL and every composition builds new values | `tests/core/module_test.cpp` |
| Planning and verification run no constructor | they read `Provider::params()`; a provider is called only by the executor | a count of provider calls that stays at zero over 56,459 plannings and 4,000 verifications (`tests/core/corpus_api_test.cpp`) and over the random modules of `tests/core/verify_test.cpp`; planning and verification inside `static_assert`: `examples/shop/module.hpp`, `tests/core/static_verify_test.cpp` |
| Only what the roots need is planned and made | the solver walks from the roots | `tests/core/planner_test.cpp`, `examples/shop/shop_test.cpp` |
| Dependencies are known before anything runs | a functoid cannot ask for a component while it runs: there is no locator parameter | by construction |
| Conditions are data | tags are enumerators, not predicates | `Binding::tags()` |
| A plan can be executed many times, each time with its own components | the executor builds a new locator | `tests/core/produce_test.cpp` |
| What was constructed is destroyed, in reverse order, also after a failure | the locator records every component as soon as it exists | `tests/core/produce_test.cpp`, `tests/core/ownership_test.cpp`, under AddressSanitizer |
| Constructors do not depend on the library | functoids are read from ordinary declarations | `examples/shop/shop.hpp` does not include it |
| One program holds many assemblies and chooses at startup | the activation is a value of the running program; the space is verified before | `examples/shop/main.cpp` takes it from the command line |

## Headers

```text
include/dicxx/
  dicxx.hpp                 everything
  type_id.hpp key.hpp       TypeId: the identity of a type as a value; Key: a type and a name
  annotations.hpp           named, inject, no_choice: annotations for parameters, members,
                            constructors and enumerators
  provider.hpp              Provider: parameters, result type, an erased call; how parameters
                            receive components and how results become components
  functoid.hpp              Functoid<X>: extraction by reflection, explicit signatures, combinators
  factory.hpp               assisted injection
  resource.hpp set.hpp      Resource<T>, Set<T>
  axis.hpp                  axes as enumerations, Choice, Axis<E>, Activation, parse_activation
  binding.hpp module.hpp    Binding, Module, the definitions make, many, modify
  subcontext.hpp            make_subcontext, Subcontext<T>
  planner.hpp plan.hpp      translation to the solver and back, plan(), Plan, Issue, PlanningError
  static_plan.hpp           plan_static, StaticPlan
  verify.hpp                Verification, verify(), Report, verify_static, StaticReport
  locator.hpp injector.hpp  the executor, Locator, Injector, the errors of provisioning
  solver/                   problem.hpp solve.hpp verify.hpp: the semantics on integers
  cli/                      cli.hpp: the command line of a role application (not part of dicxx.hpp)
  roles/                    roles.hpp: roles, the launcher, its check, roles::main (not part of
                            dicxx.hpp; needs POSIX for signals)
  detail/                   reference counting, a hash table and text helpers that work during
                            constant evaluation; the reflection queries; what AddressSanitizer is told;
                            config.hpp, which chooses the frontend, and the frontend for a compiler
                            without static reflection: printed.hpp (names), reflect_classic.hpp and
                            construction_classic.hpp (functions, constructors, aggregates,
                            enumerations), injection.hpp (the alias dicxx_inject, for both
                            frontends), static_plan_classic.hpp (the tables of a StaticPlan);
                            and what stands in where a standard library lacks a facility:
                            move_only_function.hpp, whole_write.hpp
```

The first phase has two implementations. A compiler with static reflection reads declarations
with it; a compiler without, Clang 23, reads what template argument deduction, a structured
binding and the printed name of a function give, and the application says the rest in forms that
both read: among it, which constructor of a class receives components. Everything after the first
phase is the same code for both ([reflection.md](reflection.md), "Without static reflection").

`dicxx::solver` knows nothing about C++ types, constructors or modules. A problem has keys and
axes numbered from zero, bindings with a kind (define, mutate, element), tags and dependencies, and
three properties per key: whether it is a set, whether the surroundings provide it, and which key
stands in for it when nothing binds it. It is a transcription of `internal/solver` of Gore, the Go
port, and is held to it by recorded answers (see [activation-semantics.md](activation-semantics.md),
"Conformance").

One function, `resolve`, holds the rule that selects the bindings of a key under an activation.
Planning calls it with the activation as it is; verification calls it in a mode in which an
undecided condition is not decided but reported as the axis to split on.

## From a definition to a component

1. A step of the DSL (`make<T>()`, `.tagged(...)`, `.from(...)`) takes a draft, changes it and
   seals it into a `Binding`: a reference-counted, immutable definition. Its address is the
   identity of the definition. The steps share what they do not change: during constant evaluation
   every copy of a text or a list counts against the limits of the compiler.
2. `module(...)` and `overridden_by` build new lists of those bindings.
3. `CompiledModule` numbers the keys, the axes and the bindings. The module of a subcontext becomes
   a **scope**: its keys are numbered separately, and a key that it does not bind falls back to
   the same key of the enclosing scope.
4. `solver::solve` walks from the roots: for every key it selects a definition, the modifications
   that apply and, for a set, the elements; it follows their dependencies; it records every failure
   and goes on with the keys that other bindings reach.
5. The planner orders the reached keys of a scope (dependencies first, then the order of
   definition) and builds one `Step` per key. The step of a subcontext holds the plan of a run.
6. The executor runs the steps into a new locator: it looks up the components that the parameters
   of a provider name, calls the provider, and records the result.

## Functoids

A `Provider` is a list of parameters, a result type, a name, the position of its definition, and a
pointer to a function over erased arguments. The list is data that exists during constant
evaluation; the function is generated per signature by the template that the extraction
instantiates, and calls the constructor directly: no interpretation happens at run time, and no
reflection.

`Functoid<X>` is a provider with the type of what it produces. Extraction reads:

| Source | Form | What reflection gives |
| --- | --- | --- |
| a free function, as a constant | `functoid<&f>()`, `functoid<^^f>()` | parameter types and `dicxx::named` annotations, the name |
| a closure or function object | `functoid(callable)` | the same, from its one call operator |
| a pointer to a function | `functoid(pointer)` | parameter types (the declaration is not known) |
| a class | `constructor<T>()` | the constructor to use, its parameters and annotations; for an aggregate, its data members |
| a class, with the constructor named | `constructor_with<T, Ps...>()` | the names of the parameters, when a constructor is declared with exactly these types |
| a generic or overloaded callable | `functoid<R(Ps...)>(callable)` | nothing: the signature is declared |

[reflection.md](reflection.md) has the rule for constructors and the cases where reflection ends.

The combinators (`map`, `map2`, `zip`, `ap`, `flat_ap`, `add_dependency`, `annotate_arg`,
`annotate_type`) build new functoids whose parameters are those of their operands. There is no
`flat_map`: what a computation needs must not depend on a value that exists only at provisioning.

## Components, parameters and results

A component is an object that a locator owns, at an address that does not change. Its key is its
type without qualifiers and an optional name.

A parameter says how the provider accesses a component:

| Parameter | Receives |
| --- | --- |
| `T&`, `const T&` | the component |
| `T*`, `const T*` | its address |
| `T` | a copy |
| `T&&` | does not compile |

A result says how the component comes to exist:

| Result | Becomes |
| --- | --- |
| a value `X` | constructed in place in storage of the locator; `X` may be neither copyable nor movable |
| `std::unique_ptr<X>`, `std::shared_ptr<X>` | the pointer is kept by the locator, the pointee is the component |
| `X&`, `X*` | an object owned elsewhere; a null pointer is a failure |
| `dicxx::Resource<X>` | the value, with a function that releases it before it is destroyed |
| `std::expected<R, E>` of any of these | the same, or a failure of provisioning with the error |

The binding adapts the result to the type of its key: the same type, a base class of it (the
pointer is adjusted, also under multiple inheritance), or a type implicitly constructible from it.
Anything else does not compile. [ownership.md](ownership.md) is the specification of lifetimes.

A locator allocates components from an arena of chunks; a chunk is never moved, so a component
keeps its address when later components are constructed. Components are destroyed in the reverse
order of their construction: when the locator is closed, when it is destroyed, and when
provisioning fails halfway.

## Type identity

`std::meta::info` exists only during constant evaluation and `std::type_index` only at run time. A
`TypeId` is a pointer to one static descriptor per type, which holds the printed name of the type,
a hash of the name, and two functions.

At run time two `TypeId` are equal when the pointers are. During constant evaluation the pointers
cannot be compared: GCC does not accept a comparison of the addresses of two such objects as a
constant expression when it must not assume that addresses are not null, which
`-fsanitize=undefined` implies (`probes/static_addresses.cpp`). There the two functions decide:
one throws a tag of the type, the other reports whether a given function throws the tag of its own
type, which it finds out by catching. The language matches the types, exactly; names and positions
play no part, so two types that print alike are two types to the compiler as well. A compiler
without exceptions during constant evaluation, Clang 23, compares the pointers there too, which it
accepts with and without the sanitizer (`probes/classic_identity.cpp`).

The descriptor is an inline variable, so the linker makes it one for all translation units of a
program: its address and its two functions are the same whatever a unit sees of the type
(`tests/core/tu/` has a type that one unit defines and another only declares). Its printed name is
not always the same: GCC prints a specialisation the way a unit first wrote it
(`tests/core/tu/spelling_test.cpp`), and Clang names a closure by its file as the file was given
to it. Each name is a text of its own with its own length, never an object whose size a unit
decides for the others (`tests/core/tu/names_test.cpp`). So the hash of a type, which only speeds
up lookups, is made of the address of the descriptor in a running program, and of the name only
during constant evaluation, which happens within one unit. The two differ; nothing carries one
into the other.

A place in a source file is kept as plain data (`dicxx::Position`: file, line, column) where it
belongs to a static object: GCC does not link two translation units that have an inline variable
template with a `std::source_location` under `-fsanitize=address`
(`probes/asan_source_location`).

## Errors

Errors are values. Nothing in the library throws, with one exception that is a programming mistake:
`Locator::get` for a key that the locator does not have.

| Error | Returned by | Carries |
| --- | --- | --- |
| a compiler diagnostic | definitions | what C++ can check: a constructor of the wrong shape, a result that does not fit its key, a parameter that cannot receive a component |
| `DefinitionError` | `Module::validate`, inside `PlanningError` and `Report` | the key and the position of the definition |
| `PlanningError` | `plan`, `Injector::plan`, `Injector::run` | every `Issue`: kind, key, path from a root, bindings concerned |
| `ProvisioningError` | `Injector::produce`, `Injector::run`, `Subcontext::run` | key, binding, cause, errors of the cleanup |
| `ReleaseError` | `Locator::close` | the key whose release failed |
| `RunError` | `Injector::run`, `Subcontext::run` | one of the above, or the error that the function returned, and what the release of the components threw |
| `StaticReport`, `StaticPlan` | `verify_static`, `plan_static` | the rendered report or error, as the message of a `static_assert` |

A `Report` has four verdicts and only one of them is a success: verified; failed, with
counterexamples; incomplete, when a budget was exhausted; vacuous, when the exclusions forbid every
activation. Faulty definitions or options make it a report that did not run.

An exception that a constructor throws during provisioning is caught: everything constructed so far
is destroyed, and the exception becomes the cause of a `ProvisioningError`. An exception of the
function given to `run` is not caught: that function is the application. The components are
destroyed and the exception goes on.

## Concurrency

Modules, bindings, plans and injectors are immutable values with atomic reference counts and can be
shared between threads. A locator does not change after `produce` returned it; reading it needs no
lock. Provisioning itself is sequential: the steps of a plan run one after another on the calling
thread. A subcontext may be run from several threads at once; every run has a locator of its own.
The configuration `tsan` runs the suite under ThreadSanitizer.

## Tests

| Kind | What | Where |
| --- | --- | --- |
| Compile probes | every language facility the library relies on, one program each | `probes/` |
| Recorded corpus of distage | the answers of distage-core 1.2.25, replayed against the solver and through the public API | `tests/solver/corpus_test.cpp`, `tests/core/corpus_api_test.cpp` |
| Recorded corpus of Gore | the answers of Gore's solver on generated problems, field by field | `tests/gore/`, `tools/record-gore/` |
| Transcribed tests | Gore's tests of the solver, of definitions, planning, provisioning, verification and subcontexts | `tests/solver/`, `tests/core/` |
| Oracle | the verifier against planning under every permitted activation, on random problems and on random modules | `tests/solver/verify_test.cpp`, `tests/core/verify_test.cpp` |
| Constant evaluation | planning and verification inside `static_assert`, compared with the running program | `tests/solver/constexpr_test.cpp`, `tests/core/static_verify_test.cpp`, `tests/core/static_plan_test.cpp`, `tests/functoid/compile_time_test.cpp` |
| Diagnostics | programs that must not compile, and the words the compiler must print | `tests/*/fail/`, `tests/core/*_fail.cmake`, `tests/core/*_misuse.cmake` |
| Ownership | immovable types, base-pointer adjustment under multiple and virtual inheritance, stable addresses, reverse destruction, a failure at every provider call | `tests/core/produce_test.cpp`, `tests/core/ownership_test.cpp`, `tests/core/virtual_inheritance_test.cpp`, `tests/core/sanitizer_test.cpp` |
| Negative controls | a failing check, a use after close under AddressSanitizer, a data race under ThreadSanitizer: each must be reported | `tests/support/`, `tests/core/fail/use_after_close.cpp` |
| Several translation units | one identity per type across the units of a program; a name that two units print differently | `tests/core/tu/` |
| The frontend without static reflection | what its readers read, refuse and cannot tell; which compiler gets it; one application for both frontends. Compiled with `DICXX_NO_REFLECTION` under every configuration, and the whole suite under three configurations of their own | `tests/functoid/readers_test.cpp`, `reader_decisions_test.cpp`, `injection_test.cpp`, `fail/readers_misuse.cpp`, `fail/frontend_choice.cpp`; `tests/core/enumerators_test.cpp`, `no_reflection_test.cpp`, `static_capacity_test.cpp`, `portable_test.cpp`; [compiler-support.md](compiler-support.md) |
| The detection of constructors, which that frontend has on request | an application whose classes all say how they are constructed, and the code that the documents show for both frontends, built without `DICXX_CONSTRUCTOR_DETECTION`; classes that the detection makes by another constructor than static reflection does, held to what each of the two does and refused without the macro | `tests/core/without_detection_test.cpp`, `portable_test.cpp`, `detection_test.cpp`, `fail/detection_not_asked_for.cpp` |
| Other standard libraries | what stands in for `std::move_only_function` and for `std::osyncstream` where a standard library has none, compared with the standard facility where there is one. Compiled under every configuration, and the whole suite under three configurations of Clang with the standard libraries of LLVM and of GCC 13 | `tests/core/move_only_function_test.cpp`, `tests/roles/whole_write_test.cpp`; `probes/standard_library.cpp`, `synced_flush.cpp`, `constant_string_of_characters.cpp`; [compiler-support.md](compiler-support.md), "Standard libraries" |
| The solver alone | compiled as C++23, without reflection | `tests/solver/standalone.cpp` |
| Documents | the code that the documents show, compiled and run; the quickstart as quoted in the README | `tests/core/api_tour_test.cpp`, `tests/core/docs_examples_test.cpp`, `examples/CMakeLists.txt` |
| Command line and roles | ports of Gore's `cli_test.go`, `roles_test.go` and `check_test.go`; the recorded command-line corpus (34,425 lines); the shop as a role application, also as a process that receives signals | `tests/cli/`, `tests/roles/` (its README says where every test of Gore went), `examples/shop/launcher_test.cpp`, `examples/shop/launcher_process_test.cpp` |
| The compiler itself | what the library relies on and what it works around | `probes/` |
| Examples | the quickstart and the shop under each of its assemblies, with their recorded output | `examples/` |
