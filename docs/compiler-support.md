# Compiler support

Which compilers and which standard libraries were tried with which part of the library, which
flags are needed, and what the limits of constant evaluation mean in practice. The language
proposals and the state of each in the compilers are pinned in
[upstream-reference.md](upstream-reference.md); every facility has a probe under `probes/` that
is built and run with the tests.

## Compilers

The library has two frontends. Where the compiler has C++26 static reflection, declarations are
read with it. Where it has none, a second frontend reads what can be read without, and the
application declares the rest ([reflection.md](reflection.md), "Without static reflection").
`dicxx/detail/config.hpp` chooses by what the compiler announces.

| Compiler | The solver alone (`dicxx/solver/`) | The library | Evidence |
| --- | --- | --- | --- |
| GCC 16.2.0, `-std=c++26 -freflection` | yes | yes, with static reflection | the test suite, in five configurations; the compiler of `flake.nix` |
| GCC 16.2.0, `-std=c++26 -freflection -DDICXX_NO_REFLECTION` | yes | yes, with the frontend without reflection | the suite in the configuration `no-reflection` |
| Clang 23.1.5 with the standard library of GCC 16.2.0, `-std=c++26` | yes | yes, with the frontend without reflection | the suite in the configurations `clang` and `clang-sanitize`; `nix build .#clang` |
| Clang 22.1.8 with the standard library of GCC 16.2.0 | not tried apart | yes, with the frontend without reflection | the suite, built and run once by hand on 8 December 2026 with the compiler of the same nixpkgs revision: 214 tests, all passed; not part of the suite |
| Clang 21.1.8 with the same library | not tried apart | but for one test: Clang 21 prints a pointer to a member without the namespace of its class, `int Outer::*`, where `tests/functoid/type_name_test.cpp` expects `int app::Outer::*`, and that program does not build | the same: 213 of 214 tests passed |
| Clang 23.1.5 with the standard library of LLVM 23.1.5 (libc++), `-std=c++26` | yes | yes, with the frontend without reflection | the suite in the configurations `clang-libcxx` and `clang-libcxx-sanitize`; `nix build .#clang-libcxx` |
| Clang 23.1.5 with the standard library of GCC 13.5.0 | yes | yes, with the frontend without reflection; two example programs print with `<print>`, which that library does not have, and are not built | the suite in the configuration `clang-libstdcxx13`; `nix build .#clang-libstdcxx13` |
| Clang 23.1.5 with the standard libraries of GCC 14.4.0 and of GCC 15.3.0 | yes | yes, with the frontend without reflection | the suite, built and run once by hand on 8 December 2026 with a driver for each library ("Standard libraries" below): 232 tests with each, all passed; not part of the suite |
| GCC 15.3.0 and GCC 14.4.0, `-DDICXX_NO_REFLECTION` | not tried apart | no: neither has a structured binding that introduces a pack (P1061), and `dicxx/version.hpp` stops with an `#error` that says so | the same, one commit earlier |
| GCC 16.2.0, `-std=c++23` | yes | no: it needs C++26 | `tests/solver/standalone.cpp`, part of the suite |
| GCC 13.3.0, `-std=c++23` | yes | no | `tests/solver/standalone.cpp`, compiled and run by hand on Ubuntu 24.04 on 7 December 2026; not part of the suite |
| MSVC | not tried | not tried | |

The library was written with GCC and brought to Clang afterwards. Everything the first frontend
does with reflection is in the C++26 working draft as adopted. The second frontend uses one thing
that is not, the text of `__PRETTY_FUNCTION__`, which is why it asks for Clang or GCC. Its
detection of constructors, which runs only where `DICXX_CONSTRUCTOR_DETECTION` asks for it, uses a
second: friend injection, against which the committee has an open issue (reflection.md says what
depends on it).

The solver is ordinary C++23: `std::expected`, `constexpr` `std::vector` and `std::string`. It
includes nothing of the rest of the library and no `<meta>`.

## Standard libraries

The library was written with the standard library of GCC 16 (libstdc++), and that is the one that
GCC uses. Who cannot install GCC 16 does not have it: with Clang such a machine has the standard
library of LLVM (libc++), or that of an older GCC. Clang 23.1.5 was therefore tried with each
standard library that the nixpkgs revision of `flake.lock` has. Nothing is asked of the user: the
headers go by what the standard library announces (`dicxx/detail/config.hpp`), and where
something is missing the library has a replacement of its own.

| Standard library | What it lacks or does otherwise | What the library does | How it was found |
| --- | --- | --- | --- |
| LLVM 23.1.5 | no `std::move_only_function` (P0288) | the release function of a `Resource` and what stops a service are a replacement of the library's own, `detail::replacement::MoveOnlyFunction` in `dicxx/detail/move_only_function.hpp`, where `__cpp_lib_move_only_function` is not announced | 55 of 87 translation units did not compile: "no template named 'move_only_function' in namespace 'std'"; `probes/standard_library.cpp` |
| | `std::osyncstream` (P0053) only with `-fexperimental-library`, and that one does not flush a stream when it is asked to before it hands its text over | the log of the launcher and the output of the roles are written by `roles::write_whole`, which with this library is a replacement of the library's own, with and without the flag (`dicxx/detail/whole_write.hpp`) | "no member named 'osyncstream' in namespace 'std'"; `probes/synced_flush.cpp` |
| | the call of `std::default_delete` is declared `noexcept`, which the standard permits: what a destructor throws ends the program when a `std::unique_ptr` deletes the object | where `std::default_delete` is declared so and the destructor of the class may throw, the library calls `delete` itself, or `delete[]` for an array, which is what that deleter is specified to do ([ownership.md](ownership.md)) | `test_core_ownership_test` ended with "terminating due to uncaught exception"; `probes/standard_library.cpp` |
| | it tells Clang by which name a specialisation of its templates goes: `std::ostream`, `std::wstring` | nothing: the names in plans and reports are those ([reflection.md](reflection.md), "Names and identity of types"). The shop has a recorded output for this library | `example.shop.output` differed in two lines; `tests/functoid/type_name_test.cpp` has both spellings |
| GCC 13.5.0 | Clang cannot evaluate `std::string(n, c)` during constant evaluation | the one place of the library that made a text in that way, the help of the command line, appends the characters | `test_cli` did not compile: "undefined function '_M_construct' cannot be used in a constant expression"; `probes/constant_string_of_characters.cpp` |
| | no `<print>` (P2093), which the library does not use | the quickstart and the shop print with `std::println` and are not built with this library; their five tests are absent | "'print' file not found"; `probes/standard_library.cpp` |
| GCC 13.5.0 and 14.4.0 | no `std::format` of a range (P2286), which the library does not use | the ported tests of the solver format lists in their messages; `tests/solver/listed.hpp` does it for them | six test programs did not compile; `probes/standard_library.cpp` |
| GCC 15.3.0 | nothing that the library, its tests or its examples use | | the suite passed unchanged |

Each replacement is used only where the standard facility is absent or cannot be used, so GCC 16
and Clang with the standard library of GCC keep the standard one. And each has a test that is
compiled and run under every configuration, also where the library itself uses the standard
facility, and that compares the two there: `tests/core/move_only_function_test.cpp`,
`tests/roles/whole_write_test.cpp`, `tests/solver/listed_test.cpp`.

What follows for an application:

- **Nothing to pass.** `clang++ -std=c++26 -stdlib=libc++` is enough. `-fexperimental-library` is
  not needed, and changes nothing in what the library does.
- **`Resource<T>::release`** is a `std::move_only_function<void(T&)>` where there is one and the
  replacement elsewhere. Both are made from a closure, from a function or from nothing, are moved
  and not copied, convert to `bool` and are called; a program that names the type writes
  `decltype(resource.release)`. The replacement throws `std::bad_function_call` when it is called
  empty, where the standard one has no defined behaviour.
- **Writing to the stream of the log.** With the standard library of GCC the library writes
  through `std::osyncstream`, and a component that writes to the same stream through one does not
  mix its lines with the log. With the standard library of LLVM the library has locks of its own:
  such a component writes with `roles::write_whole`, which works with both.
- **Names.** A plan or a report names `std::ostream` with the standard library of LLVM where it
  names `std::basic_ostream<char>` with that of GCC. A name is for people and never an identity.
- **A default deleter of the program.** With a standard library whose `std::default_delete` is
  declared `noexcept`, the library deletes a component of a class whose destructor may throw
  itself. A program that specialises `std::default_delete` for such a class, declares its call
  `noexcept` too and has it do something else than `delete` is not served by that: it gives the
  pointer a deleter type of its own, which is always called.

How the drivers are made: the nixpkgs revision has Clang 23 wrapped with the standard library of
LLVM (`llvmPackages_23.libcxxClang`) and lets the wrapper of Clang be given the standard library
of another GCC (`llvmPackages_23.clang.override { gccForLibs = gcc13.cc; }`). `flake.nix` has
both; the development shell names them `clang++-libcxx` and `clang++-libstdcxx13`, and for the
standard libraries of GCC 14 and 15 the same expression was evaluated by hand. The standard
library of LLVM in nixpkgs is linked with `libgcc_s` and `libatomic` of GCC 16; nothing of the
standard library of GCC is in a program that is built with it (`ldd`).

## Flags

- **GCC: `-std=c++26 -freflection`**, both. `-std=c++26` alone does not enable reflection in
  GCC 16: `^^` is refused with "reflection is only available with '-freflection'". The library
  does not compile without the flag either, and does not fall back to the frontend without
  reflection: GCC accepts an annotation without the flag, looks at its expression and keeps
  nothing of it (`probes/annotation_without_reflection.cpp`), so an application that names a
  component with `[[=dicxx::named("replica")]]` would compile and be wired without the name.
  `dicxx/version.hpp` stops with an `#error` that names the two ways on, the flag and
  `DICXX_NO_REFLECTION` (the tests `frontend.choice.*`). The CMake target `dicxx::dicxx` asks the
  compiler whether `-freflection` gives reflection and passes the flag when it does.
- **Clang: `-std=c++26`.** Clang 23 accepts `-freflection`, with a warning that the argument is
  unused, and has no reflection behind it: it announces no `__cpp_impl_reflection`
  (`probes/feature_macros.cpp`), which is what the library and the CMake target go by. Which
  standard library Clang uses is its own matter (`-stdlib=libc++`, or the libstdc++ that it
  finds): the library needs no flag for either ("Standard libraries" above).
- **`DICXX_NO_REFLECTION`**, a CMake option and a macro, chooses the frontend without reflection
  for a compiler that has it. All translation units of a program must agree on it. In that
  frontend `dicxx::named`, `dicxx::inject` and `dicxx::no_choice` are deleted functions: an
  annotation that names one is a compile error whose message says what to write instead, with GCC
  as well, which would otherwise accept the annotation and ignore it.
- **`DICXX_CONSTRUCTOR_DETECTION`**, a CMake option and a macro, lets the frontend without
  reflection look for the constructor of a class that declares none. It is off unless it is asked
  for: without it such a class does not compile as a component, and the message names what to
  write, `dicxx_inject` first. The macro is defined before the first header of the library, and
  all translation units of a program must agree on it. With static reflection it changes nothing.
  What the detection finds is not always the constructor that static reflection reads, and where
  it is another one no diagnostic says so: [reflection.md](reflection.md), "What the detection
  cannot see".
- **Sanitizers.** `-fsanitize=address,undefined` and `-fsanitize=thread` are supported and are
  part of how the library is tested (`sanitize`, `tsan`, `clang-sanitize` and
  `clang-libcxx-sanitize` below). Under AddressSanitizer the library tells the sanitizer which
  bytes of a locator hold a live component.
  Under `-fsanitize=undefined` GCC refuses comparisons of addresses of static objects during
  constant evaluation; the library is written for that (see "What the probes showed" in
  upstream-reference.md). Clang accepts them with and without the sanitizers.
- **Exceptions.** Required: `-fno-exceptions` stops at the `#error` of `dicxx/version.hpp`. The
  library catches what constructors throw and throws from `Locator::get` for a key that is not
  there. With GCC it also tells types apart during constant evaluation by throwing and catching
  (P3068), which costs nothing in the running program; Clang 23 has no P3068, and compares
  addresses there.
- **RTTI.** The library uses no `typeid` and no `dynamic_cast`. A small program (an interface
  bound under a choice, a run, and a constructor that throws) was built with GCC and `-fno-rtti`
  and ran as it should, once; the test suite is not built that way.
- **Limits of constant evaluation.** See below; `-fconstexpr-ops-limit` is the one that matters
  for GCC, `-fconstexpr-steps` for Clang.

## Build configurations

`CMakePresets.json` has eleven; the whole suite passes in each (counted on 8 December 2026):

| Preset | Compiler, frontend, standard library | Build | Tests | What it is for |
| --- | --- | --- | ---: | --- |
| `default` | GCC, reflection | `-O2 -g` | 264 | everyday |
| `debug` | GCC, reflection | `-O0 -g` | 264 | a debugger |
| `release` | GCC, reflection | `-O3` | 264 | what ships |
| `sanitize` | GCC, reflection | `-O0 -g`, AddressSanitizer and UndefinedBehaviorSanitizer, no recovery | 265 | ownership and lifetimes; a program that reads a destroyed component must be stopped |
| `tsan` | GCC, reflection | `-O2 -g`, ThreadSanitizer | 265 | the concurrency tests; a program with a data race must be reported |
| `no-reflection` | GCC, without reflection | `-O2 -g` | 260 | the frontend that Clang gets, held to the same tests by the other compiler |
| `clang` | Clang 23, without reflection, the standard library of GCC 16 | `-O2 -g` | 232 | Clang |
| `clang-sanitize` | the same | `-O0 -g`, AddressSanitizer and UndefinedBehaviorSanitizer | 233 | the same under Clang's sanitizers |
| `clang-libcxx` | Clang 23, without reflection, the standard library of LLVM 23 | `-O2 -g` | 234 | Clang as a machine without GCC 16 has it |
| `clang-libcxx-sanitize` | the same | `-O0 -g`, AddressSanitizer and UndefinedBehaviorSanitizer | 235 | the replacements of the library, and everything else, under Clang's sanitizers |
| `clang-libstdcxx13` | Clang 23, without reflection, the standard library of GCC 13 | `-O2 -g` | 227 | the oldest standard library of GCC that was tried |

The two configurations with a sanitizer of GCC and the two of Clang each have one test more: a
program that must be stopped by the sanitizer. `nix build` compiles the release configuration with
GCC in a sandbox and runs the same tests; `nix build .#clang`, `.#clang-libcxx` and
`.#clang-libstdcxx13` do it with Clang 23 and each of the three standard libraries. The three
presets of Clang with another standard library name a driver that the development shell of the
flake provides, `clang++-libcxx` and `clang++-libstdcxx13`: the standard library of a build of
this repository is chosen by the compiler driver that `CMAKE_CXX_COMPILER` names. Flags do not
choose it: the tests that expect a diagnostic and several probes run the compiler by a command
of their own, which has nothing of `CMAKE_CXX_FLAGS`, and would ask another standard library
than the one the rest of the suite was built with.

Warnings (`-Wall -Wextra -Wpedantic`) are errors for the code of this repository, not for a
consumer of the library.

## Without static reflection: what differs

[reflection.md](reflection.md) says how the second frontend reads and why it reads less, and
[api.md](api.md), "One source for both frontends", what to write for both. This section is the
list of what a program for Clang 23 cannot do that a program for GCC 16 can, and the list of what
the test suite does not run there.

What a user of Clang cannot do:

- write an annotation: `[[=dicxx::named]]`, `[[=dicxx::inject]]`, `[[=dicxx::no_choice]]`, and
  `functoid<^^f>()`. `dicxx_inject`, `dicxx_axis` and `annotate_arg` say the same, for both
  frontends;
- have the names of the parameters of a function or of a closure read from its declaration;
- have the constructor of a class read that the class does not declare. A class with a
  constructor has two lines there, `using dicxx_inject = void(const Config&, Logger&);` beside
  `Postgres(const Config& config, Logger& log);`, and a class that cannot be changed is bound with
  `constructor_with<T, Ps...>()` or with a function (`tests/core/without_detection_test.cpp`).
  `DICXX_CONSTRUCTOR_DETECTION` lets the library look for the constructor instead, with what that
  costs: a class with a constructor that the detection cannot see, beside an inherited constructor
  or a constructor template, is made in another way than with static reflection, and nothing says
  so (`tests/core/detection_test.cpp`). And with the detection a class still declares
  `dicxx_inject` when it has several constructors, a default argument, a constructor template that
  takes any argument or a constructor with an ellipsis (alone or beside a constructor), a
  parameter taken by value whose type has such a template (`std::any`), or a parameter that is a
  reference to a pointer that is not const;
- have the constructor that `dicxx_inject` names checked against the declarations of the class:
  it is checked that the class can be constructed from these types;
- be told exactly what is wrong in some cases: a `final` class with no call operator or with
  several gets one message for both; and with the detection, two constructors with the same number
  of parameters and a private constructor are both "no constructor that is found", and a parameter
  taken by value that cannot be copied likewise;
- use an enumerator with a value outside -128 to 127 as a choice without moving the range
  (`DICXX_ENUMERATOR_MIN`, `DICXX_ENUMERATOR_MAX`), have the choices of an axis in the order of
  their declaration when the values say another order, or have an enumeration with two
  enumerators of one value refused as an axis;
- keep a report of `verify_static` of more than 4096 characters whole
  (`DICXX_STATIC_REPORT_CAPACITY`), or use its message as a `std::string_view` without converting
  it; make a plan with `plan_static` that needs more than 4096 entries of a table
  (`DICXX_STATIC_PLAN_CAPACITY`);
- have the compiler verify, without a flag, a module as large as GCC verifies without a flag: a
  chain of about 90 components against one of 240 (below);
- read the names that GCC gives to closures, to the integer types and to types that are local to
  a function in plans and reports: Clang spells them in its own way.

GCC with `DICXX_NO_REFLECTION` has the same list, except the last two entries, and with one
difference in the first: it knows the syntax of an annotation, and the three annotations of the
library are a compile error there by what they name.

What does not differ, although the two frontends read in different ways: a class that declares its
constructor, an aggregate without base classes, a closure, a function, and an enumeration whose
values go up from 0 give the same keys, the same plans and the same reports
(`tests/core/portable_test.cpp` holds one application to one set of expectations for both, and is
built without `DICXX_CONSTRUCTOR_DETECTION`). With the detection, a class that declares nothing,
has one public constructor and no other way to be made is read alike as well, whatever its
parameters are: references, pointers, values, a reference to a const pointer, a `std::optional`
taken by value (`tests/core/detection_test.cpp`).

What the suite does not run without reflection:

| Test or case | Absent under | Why |
| --- | --- | --- |
| `functoid.misuse.several_marked` | `no-reflection` and the five presets of Clang | two constructors annotated with `[[=dicxx::inject]]`: there is no annotation |
| `core.module.misuse.axis_with_one_value_twice` | the same | two enumerators with one value are not seen; `test_core_enumerators_test` shows what happens instead |
| `core.module.misuse.axis_declaration_of_a_distant_enumerator.compiles` | the same | a declaration that speaks of an enumerator with the value 1000 compiles with reflection; without, it is the compile failure of the same name without `.compiles` |
| `test_core_names_without_reflection`, `test_core_detection_without_reflection` | the same | the second builds of `test_core_names` and of `test_core_detection_test` for the other frontend: there the first build is that already |
| in `test_functoid_extraction`: `a_free_function_given_as_a_reflection_is_the_same_functoid` | the same | `functoid<^^f>()` |
| in `test_core_axis_declaration_test`: `the_declaration_comes_before_the_annotations`; in `test_functoid_injection`: `the_alias_comes_before_the_annotations` | the same | annotations; the second has `without_reflection_the_alias_names_a_call_and_not_a_declaration` in its place |
| `frontend.choice.*` (eleven tests) and `probe.annotation_without_reflection.accepted`, `.deleted` and `.undeclared` | the five presets of Clang | they are about a compiler that has reflection behind a flag and accepts an annotation without it. Clang has `probe.annotation_without_reflection.syntax` instead: an annotation is a syntax error |
| the ten probes of static reflection (`probe.basic_reflection`, `function_parameters`, `constructors`, `annotations`, `parameter_annotations`, `expansion_statements`, `static_storage`, `static_assert_message` and its `.text`, `static_addresses`) | the five presets of Clang | the compiler has none. They run under `no-reflection`: a probe is about the compiler |
| `probe.constant_evaluation` | the five presets of Clang | exceptions during constant evaluation (P3068) |
| the probes of defects of GCC 16.2 (`probe.asan_source_location.*`, `probe.const_aggregate_string.*`, `probe.constant_text_length.*`: seven tests) | the five presets of Clang | they are asked of GCC only |

`probe.constexpr_steps.default` and `.raised` and `probe.feature_macros.flag` exist under the
presets of Clang only: the limit and the unused flag that they show are Clang's.

And what it does not run with every standard library:

| Test or case | Absent under | Why |
| --- | --- | --- |
| `example.quickstart.output`, `example.shop.output`, `.production`, `.unknown_choice` and `.open_decision` | `clang-libstdcxx13` | the two programs print with `std::println`, and the standard library of GCC 13 has no `<print>`; a rule in `examples/CMakeLists.txt` leaves them out. The launcher of the shop and the tests of the shop are built |
| the cases `..._as_the_standard_one_does` of `test_core_move_only_function_test` | `clang-libcxx`, `clang-libcxx-sanitize` | they run a case once more with `std::move_only_function`, which that standard library does not have |
| the cases `..._as_the_standard_one_does` of `test_roles_whole_write` | the same | they run a case once more through `std::osyncstream`, which the library does not use with that standard library |

`probe.standard_library.experimental` and `test_roles_whole_write_experimental` exist under
`clang-libcxx` and `clang-libcxx-sanitize` only: they are built with `-fexperimental-library`,
which is how that standard library has a `std::osyncstream`. `probe.constant_string_of_characters`
expects under `clang-libstdcxx13` that its file does not compile, and that it does elsewhere.

Every other test runs under all eleven presets. Where a fixture names a component, a constructor
or an axis by an annotation, the annotated declaration stands under `#if DICXX_REFLECTION` and the
same thing said with `dicxx_inject`, `dicxx_axis` or `annotate_arg` beside it. A fixture that says
nothing about its constructor stays as it is: the suite is built with
`DICXX_CONSTRUCTOR_DETECTION`, and such classes are what tests the detection
(`cmake/DicxxTesting.cmake`). What a user has without the macro is tested by what is built without
it, under every preset: `test_core_without_detection_test`, an application whose classes all say
how they are constructed; `test_core_portable_test`, the code that api.md and the README show;
`test_core_detection_not_asked_for` and `core.detection.not_asked_for.*`, in which the classes that
the detection would read are refused; `functoid.readers.misuse.constructor_not_declared` and
`functoid.readers.misuse.control_without_detection`; and the examples. Where the compilers
print different words, the test has both: the name of a closure and of an integer type
(`tests/functoid/type_name_test.cpp` has the list), the beginning of a failed assertion ("static
assertion failed due to requirement 'wiring.ok': " in Clang), and the output of the shop
(`examples/shop/output.clang.txt`). Where the standard libraries give a type different names, the
same: `SPELLED_WITH` in that test, and `examples/shop/output.clang-libcxx.txt`. The tests of the
second frontend itself
(`test_functoid_readers`, `test_functoid_reader_decisions`, `test_core_enumerators_test` and its
second build, `test_core_no_reflection_test`, `test_core_without_detection_test`,
`test_core_detection_without_reflection`, `test_core_detection_not_asked_for`,
`test_core_static_capacity_test`, `test_core_names_without_reflection`, and the compile failures
`functoid.readers.misuse.*`, `core.detection.not_asked_for.*` and `core.static_capacity.*`) are
compiled with `DICXX_NO_REFLECTION` under every preset, so the five configurations of GCC with
reflection run them too, two of them under GCC's sanitizers.

What the suite needed for Clang, beside the frontend:

- `-fconstexpr-steps` for four programs, of which two need it (below);
- `-fno-color-diagnostics -fno-caret-diagnostics -ferror-limit=0` where GCC has
  `-fdiagnostics-plain-output`, for the tests that read what the compiler prints;
- `-fmacro-prefix-map=<source directory>/=`: Clang names a closure by its file, with the
  directory as it was given to the compiler;
- declarations for two functions of AddressSanitizer: the Clang 23 of nixpkgs links with the
  sanitizer and does not have `<sanitizer/asan_interface.h>` in its search path
  (`dicxx/detail/sanitizer.hpp` declares them when the header is absent);
- in `tests/solver/constexpr_test.cpp`, the definition of two `constexpr` function templates
  before their first use (`probes/constexpr_template_definition.cpp`).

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

The frontend without reflection costs GCC about as much. On the chain of the table, measured in
the same way on 8 December 2026 (20 and 40 components, the difference divided by 20), GCC with
`DICXX_NO_REFLECTION` took 42,000 operations per component to build the module, 127,000 to build
and plan, 113,000 to build and verify and 169,000 to build and `plan_static`; with reflection the
same files took 55,000, 139,000, 127,000 and 169,000.

### Clang

Clang bounds a constant evaluation in another unit, and much lower:

| Limit | Default in Clang 23.1.5 | What reaches it | Flag |
| --- | --- | --- | --- |
| steps of one constant evaluation | 1,048,576 | the size of a module | `-fconstexpr-steps=` |
| depth of nested calls | 512 | not reached: the walks of the solver are iterative | `-fconstexpr-depth=` |

A step is not an operation of GCC: the same evaluation takes about a tenth as many steps as
operations. Measured with Clang 23.1.5 and the standard library of GCC 16 on 8 December 2026, on
the same chain of components (the smallest `-fconstexpr-steps` with which the translation unit
compiles, to 2 %, at 20 and at 40 components; the difference divided by 20):

| Step, during constant evaluation | Steps per component | At 20 | At 40 |
| --- | ---: | ---: | ---: |
| building the module, `make<K>().from(closure)` | about 3,500 | 72,704 | 143,360 |
| building and planning | about 12,500 | 266,240 | 516,096 |
| building and verifying | about 10,900 | 241,664 | 458,752 |
| building and `verify_static`, which also keeps the report | about 10,900 | 249,856 | 466,944 |
| building and `plan_static`, which also keeps the plan and the shape of the module | about 16,600 | 356,352 | 688,128 |

With the default limit, a chain of about 90 components is built and verified in one
`static_assert`: two chains that were written for this stopped after 92 and after 91, and neither
is in the repository. Clang allows a module of about two fifths of the size that GCC allows
before a flag is needed. When the limit is reached the compiler says "constexpr evaluation hit
maximum step limit; possible infinite loop?" and nothing is verified in part
(`probes/constexpr_steps.cpp`).

What the examples and the tests need: the smallest limit with which a translation unit compiles,
which is what its largest constant evaluation takes. It was found for every translation unit of
the configuration `clang`; those above 200,000 are listed, and the quickstart:

| Translation unit | What the compiler does in it | Steps |
| --- | --- | ---: |
| `tests/solver/constexpr_test.cpp` | the cases of the upstream injector test in one evaluation | 2,818,048 |
| `tests/core/static_verify_test.cpp` | verifies a module of sixty layers with four axes | 1,769,472 |
| `examples/shop/launcher.cpp`, `launcher_test.cpp` | checks every role of the shop under its eight assemblies | 950,272 |
| `tests/roles/check_test.cpp` | checks of a role application | 475,136 |
| `tests/core/static_plan_shape_test.cpp` | plans by the compiler | 458,752 |
| `tests/core/without_detection_test.cpp` | a verification and a plan | 442,368 |
| `examples/shop/main.cpp`, `shop_test.cpp` | verifies the eight assemblies of the shop | 393,216 |
| `tests/roles/docs_test.cpp`, `doc/program.cpp`, `fail/unassemblable_role.cpp` | the check of the application of roles.md | 376,832 |
| `tests/core/api_tour_test.cpp` | a verification and a plan | 253,952 |
| `tests/core/planner_test.cpp` | plans in static assertions | 249,856 |
| `tests/core/no_reflection_test.cpp` | verifications in static assertions | 237,568 |
| `tests/core/static_plan_test.cpp` | plans by the compiler | 233,472 |
| `examples/quickstart/main.cpp` | two verifications | 116,736 |

The first two exceed the default, and their targets are built with `-fconstexpr-steps=4194304`.
The check of the launcher of the shop takes nine tenths of the default; its two programs get the
same flag, so that a small change of the application does not stop its build
(`dicxx_constexpr_steps` in `cmake/DicxxTesting.cmake`). Everything else compiles with the default.

How many steps an evaluation takes depends on the standard library too: the same text and the
same list are other code in each. The table above is the standard library of GCC 16. Seven of its
translation units were measured in the same way with the two other standard libraries of the
presets, on 8 December 2026:

| Translation unit | Standard library of LLVM 23 | of GCC 13 |
| --- | ---: | ---: |
| `tests/solver/constexpr_test.cpp` | 3,604,480 | 2,490,368 |
| `tests/core/static_verify_test.cpp` | 2,457,600 | 1,474,560 |
| `examples/shop/launcher.cpp` | 1,277,952 | 802,816 |
| `tests/roles/check_test.cpp` | 630,784 | 405,504 |
| `tests/core/static_plan_shape_test.cpp` | 696,320 | 385,024 |
| `examples/shop/main.cpp` | 565,248 | not built |
| `examples/quickstart/main.cpp` | 155,648 | not built |

The seven were measured once more with the standard library of GCC 16 on that day: six gave the
number of the table above, and the launcher of the shop 933,888, within the 2 % of the search.

With the standard library of LLVM an evaluation took 1.3 to 1.5 times as many steps as with that
of GCC 16, and with that of GCC 13 about a seventh fewer. The check of the launcher of the shop
exceeds the default with the standard library of LLVM, and is built with the flag that it has for
every library; the same four programs have the flag under every preset, and everything else
compiles with the default under each. The chain above was not measured again: by these figures a
module reaches the default with the standard library of LLVM at about seven tenths of the size
at which it does with that of GCC 16.

## Time

A translation unit that includes `dicxx/dicxx.hpp` and nothing else takes 2.0 s to parse; one that
includes the same standard headers and not the library takes 0.76 s (GCC 16.2.0, `-fsyntax-only`,
the best of five runs on one machine, 7 December 2026). The library itself is therefore about
1.2 s of every translation unit that includes all of it.

With the frontend without reflection the same translation unit takes 1.8 s with GCC
(`-DDICXX_NO_REFLECTION`) and 2.1 s with Clang 23.1.5, where the standard headers alone take
0.69 s and 0.83 s (the best of three runs on 8 December 2026, on a machine that was busy with
other work; GCC with reflection took 2.0 s in the same minutes). What the second frontend adds to
a translation unit beyond that depends on what it is asked to read: about 0.15 s for every
enumeration that serves as an axis, which is the scan of 256 values, and, where the detection is
asked for, about 0.01 s for every class whose constructor is looked for (reflection.md has the
measurements).

`benchmarks/README.md` has the programs that measure compile time and run time, and what they
gave on that machine. It measured the same pair again: 2.11 s against 0.74 s. A program
of 100 components that builds its module with the library compiled in 27.8 s with `-O2` and in
14.0 s without optimisation, about 0.2 s and 0.1 s per component; the same application wired by
hand compiled in 0.4 s.
