# Compiler support

Which compilers were tried with which part of the library, which flags are needed, and what the
limits of constant evaluation mean in practice. The language proposals and the state of each in
GCC are pinned in [upstream-reference.md](upstream-reference.md); every facility has a probe under
`probes/` that is built and run with the tests.

## Compilers

| Compiler | The solver alone (`dicxx/solver/`) | The library | Evidence |
| --- | --- | --- | --- |
| GCC 16.2.0, `-std=c++26 -freflection` | yes | yes | the test suite, in five configurations; the compiler of `flake.nix` |
| GCC 16.2.0, `-std=c++23` | yes | no: it needs reflection | `tests/solver/standalone.cpp`, part of the suite |
| GCC 13.3.0, `-std=c++23` | yes | no | `tests/solver/standalone.cpp`, compiled and run by hand on Ubuntu 24.04 on 7 December 2026; not part of the suite |
| GCC 15 and earlier | not tried, except 13.3 above | no: no reflection | |
| Clang, MSVC | not tried | not tried | |

The library was developed with one compiler. Everything it does with reflection is in the C++26
working draft as adopted, and nothing is specific to GCC on purpose, but what another
implementation accepts is unknown until it is tried.

The solver is ordinary C++23: `std::expected`, `constexpr` `std::vector` and `std::string`. It
includes nothing of the rest of the library and no `<meta>`.

## Flags

- **`-std=c++26 -freflection`**, both. `-std=c++26` alone does not enable reflection in GCC 16:
  `^^` is refused with "reflection is only available with '-freflection'". The CMake target
  `dicxx::dicxx` carries both flags. A translation unit that includes the library without them
  stops at an `#error` of `dicxx/version.hpp` that names the flags.
- **Sanitizers.** `-fsanitize=address,undefined` and `-fsanitize=thread` are supported and are
  part of how the library is tested (`sanitize` and `tsan` below). Under AddressSanitizer the
  library tells the sanitizer which bytes of a locator hold a live component. Under
  `-fsanitize=undefined` GCC refuses comparisons of addresses of static objects during constant
  evaluation; the library is written for that (see "What the probes showed" in
  upstream-reference.md).
- **Exceptions.** Required: `-fno-exceptions` stops at the `#error` of `dicxx/version.hpp`. The
  library catches what constructors throw, throws from `Locator::get` for a key that is not there,
  and tells types apart during constant evaluation by throwing and catching (P3068), which costs
  nothing in the running program.
- **RTTI.** The library uses no `typeid` and no `dynamic_cast`. A small program (an interface
  bound under a choice, a run, and a constructor that throws) was built with `-fno-rtti` and ran
  as it should, once; the test suite is not built that way.
- **Limits of constant evaluation.** See below; `-fconstexpr-ops-limit` is the one that matters.

## Build configurations

`CMakePresets.json` has five; the whole suite passes in each (164 tests, 165 with AddressSanitizer
and 165 with ThreadSanitizer, which each add a control of their own; counted on 8 December 2026).
`nix build` compiles the release configuration in a sandbox and runs the same tests.

| Preset | Build | What it is for |
| --- | --- | --- |
| `default` | `-O2 -g` | everyday |
| `debug` | `-O0 -g` | a debugger |
| `release` | `-O3` | what ships |
| `sanitize` | `-O0 -g`, AddressSanitizer and UndefinedBehaviorSanitizer, no recovery | ownership and lifetimes; a program that reads a destroyed component must be stopped |
| `tsan` | `-O2 -g`, ThreadSanitizer | the concurrency tests; a program with a data race must be reported |

Warnings (`-Wall -Wextra -Wpedantic`) are errors for the code of this repository, not for a
consumer of the library.

## Constant evaluation: what it costs and where it stops

Verifying or planning a module in a `static_assert` runs the solver inside the compiler. GCC bounds
that work, and reports when a bound is exceeded:

| Limit | Default in GCC 16.2 | What reaches it | Flag |
| --- | --- | --- | --- |
| operations of one constant evaluation | 33,554,432 | the size of a module | `-fconstexpr-ops-limit=` |
| iterations of one loop | 262,144 | not reached by the library on any module tried | `-fconstexpr-loop-limit=` |
| depth of nested calls | 512 | not reached: the walks of the solver are iterative | `-fconstexpr-depth=` |

The first limit is the one a large application meets. Measured with GCC 16.2.0 on 7 December 2026,
on a chain of components that each depend on the one before (the smallest
`-fconstexpr-ops-limit` with which the translation unit compiles, to 2 %):

| Step, during constant evaluation | Operations per component |
| --- | --- |
| building the module, `make<K>().from(closure)` | about 50,000 |
| building and planning | about 139,000 |
| building and verifying | about 127,000 |
| building and `plan_static`, which also keeps the shape of the module | about 161,000 |

With the default limit, a chain of 240 components is built and verified in one `static_assert`
(16 s of compile time on a machine that was busy with other work); a chain of 260 is not. A module
with more axes costs more per component, in proportion to the partial activations that
verification has to tell apart. The eight assemblies of `examples/shop` (three axes, 20 bindings
and a subcontext) need 4.1 million operations.

An application that is more than a chain costs more per component. The generated application of
`benchmarks/` (components with one to three dependencies, sets, modifications and two axes) at 100
components needs 6.5 million operations to build, 17.5 million with `verify_static` and 23.2
million with `plan_static`: both fit the default limit there, and a plan by the compiler fits it
at 140 components and not at 150. At 1000 components all three need the flag
(`benchmarks/README.md`).

What a step costs does not depend on where the source file is. It did for `plan_static` until the
compiler stopped making the text of a plan that it had made: every step named the file of its
definition, and the same plan of 100 components cost 35 million operations under a file name of 5
characters and 57 million under one of 205. A test compiles a plan under a name of 2,000
characters with a limit (`tests/core/static_plan_cost.cmake`).

A module that exceeds the limit does not compile, and the compiler names the flag. Nothing is
verified silently in part: the alternatives are to raise the limit for that translation unit, to
verify the parts of an application separately, or to verify at startup with `dicxx::verify`, which
runs the same code without a limit of the compiler.

The cost has a cause that is not the algorithm: GCC counts every operation inside `std::string`
and `std::vector`, and an empty `std::string` costs about 800 of them to make. The library shares
texts and lists between the values that pass through a definition for that reason.

The message of a failed `static_assert` is static text, not a `std::string`: GCC evaluates a
message that is computed by a call once per character.

## Time

A translation unit that includes `dicxx/dicxx.hpp` and nothing else takes 2.0 s to parse; one that
includes the same standard headers and not the library takes 0.76 s (GCC 16.2.0, `-fsyntax-only`,
the best of five runs on one machine, 7 December 2026). The library itself is therefore about
1.2 s of every translation unit that includes all of it.

`benchmarks/README.md` has the programs that measure compile time and run time, and what they
gave on that machine. It measured the same pair again: 2.11 s against 0.74 s. A program
of 100 components that builds its module with the library compiled in 27.8 s with `-O2` and in
14.0 s without optimisation, about 0.2 s and 0.1 s per component; the same application wired by
hand compiled in 0.4 s.
