# Upstream references

This file pins what the port was written against: the implementations it follows, the compiler it
is built with, and the revisions of the language proposals it relies on.

## Implementations

| Project | Revision | Date | Used for |
| --- | --- | --- | --- |
| [7mind/gore](https://github.com/7mind/gore), branch `main` | `742f5ddd085f180423e81632705de8c88a2724f4` | 2026-12-07 | the executable reference: solver, planner, provisioning, tests, recorded corpus |
| [7mind/izumi](https://github.com/7mind/izumi), branch `develop` | `27fc6cf79369bbf5250b7c84c34304b51b33a75a` | 2026-11-23 | the authority for names and architecture; read through Gore's notes and directly |
| 7mind/izumi, tag `v1.2.25` | `054d536d9d55e2c588ad33fb08d576b64adb3e46` | 2026-04-05 | the released `distage-core` that Gore's conformance corpus was recorded against |
| [PlayQ/dics](https://github.com/PlayQ/dics) | `1968461fbf87cfd5c0b5cf6616cbf68e3f9705fe` | 2026-11-11 | precedent only |

Gore is unreleased at that revision. Where Gore deliberately differs from Scala distage, this port
follows Gore; Gore's `docs/activation-semantics.md` lists those differences.

izumi is distributed under the BSD 2-Clause licence and Gore under the MIT licence; dicxx is under
the MIT licence too. `NOTICE.md` has the texts and says what was adapted.

## Toolchain

| Tool | Version | Source |
| --- | --- | --- |
| GCC | 16.2.0 | `gcc16Stdenv` of nixpkgs `9166c1c574e359658c018c4a8a852ded7e553a18` (2026-12-03), pinned in `flake.lock` |
| Clang | 23.1.5, with the standard library of GCC 16.2.0 | `llvmPackages_23.stdenv` of the same nixpkgs revision; `nix build .#clang`, and `clang++` in the development shell |
| The standard library of LLVM (libc++) | 23.1.5 | `llvmPackages_23.libcxxClang` of the same revision, the same Clang with that library; `nix build .#clang-libcxx`, and `clang++-libcxx` in the development shell |
| The standard library of GCC 13 (libstdc++) | 13.5.0 | `gcc13` of the same revision, given to the wrapper of that Clang as `gccForLibs`; `nix build .#clang-libstdcxx13`, and `clang++-libstdcxx13` in the development shell |
| The standard libraries of GCC 14 and 15 | 14.4.0, 15.3.0 | `gcc14` and `gcc15` of the same revision, in the same way; built by hand, not part of the flake |
| CMake | 4.5.0 in the development shell; 3.28 is the minimum | the same nixpkgs revision |
| Ninja | 1.13.2 | the same nixpkgs revision |

With GCC the library needs `-std=c++26 -freflection`. `-std=c++26` alone does not enable reflection
in GCC 16: without `-freflection` the header `<meta>` is empty and `^^` is not an operator, and the
library stops with an `#error` unless `DICXX_NO_REFLECTION` asks for its frontend without
reflection. With Clang it needs `-std=c++26`, and gets that frontend.

[compiler-support.md](compiler-support.md) says which compilers were tried with which part of the
library, and what the limits of constant evaluation mean for the size of a module.

## Language facilities

The status column is what [C++ Standards Support in GCC](https://gcc.gnu.org/projects/cxx-status.html)
said on 2026-12-07 (the page was last modified on 2026-12-03). The macro column is what GCC 16.2.0
defines with the flags above. Each facility has a probe under `probes/` that is built and run with
the tests; the probe, not the table, is the evidence that the facility works here.

| Facility | Paper | GCC | Macro in 16.2.0 | Used for | Probe |
| --- | --- | --- | --- | --- | --- |
| Reflection | [P2996R13](https://wg21.link/P2996R13) | 16, with `-freflection` | `__cpp_impl_reflection` 202603 | type names and identity, constructors, data members, enumerators | `basic_reflection.cpp`, `constructors.cpp` |
| Function parameter reflection | [P3096R12](https://wg21.link/P3096R12) | 16 | part of the above | the dependencies of a provider: arity, parameter types and names | `function_parameters.cpp` |
| Annotations for reflection | [P3394R4](https://wg21.link/P3394R4) | 16 | part of the above | named dependencies, the choice of a constructor, names of axes and choices, enumerators that are no choices | `annotations.cpp`, `parameter_annotations.cpp` |
| Expansion statements | [P1306R5](https://wg21.link/P1306R5) | 16 | `__cpp_expansion_statements` 202506 | nothing in the library: the call of a provider is a pack expansion over a list of types that `std::meta::substitute` makes. The probe shows that the facility works, for code that prefers it | `expansion_statements.cpp` |
| `define_static_string`, `define_static_array` | [P3491R3](https://wg21.link/P3491R3) | 16 | `__cpp_lib_define_static` 202506 | names and tables that leave constant evaluation | `static_storage.cpp` |
| Miscellaneous reflection cleanup | [P3795R2](https://wg21.link/P3795R2) | 16 without `apply_result`, `is_applicable_type`, `is_nothrow_applicable_type`; complete in 17 | `__cpp_impl_reflection` 202603 | nothing that 16 lacks | none |
| User-generated `static_assert` messages | [P2741R3](https://wg21.link/P2741R3) | 14 | `__cpp_static_assert` 202306 | the report of a failed compile-time verification | `static_assert_message.cpp` |
| `constexpr` exceptions | [P3068R5](https://wg21.link/P3068R5) | 16 | `__cpp_constexpr_exceptions` 202411 | the identity of a type during constant evaluation: a type throws a tag and recognises its own by catching it. Also: a metafunction that fails, or an annotation that is refused, stops the compilation with its message | `constant_evaluation.cpp`, `static_addresses.cpp` |
| `constexpr` cast from `void*` | [P2738R1](https://wg21.link/P2738R1) | 14 | `__cpp_constexpr` 202406 | nothing during constant evaluation: components are erased only at run time. The probe shows that the facility works | `constant_evaluation.cpp` |
| `if consteval` | [P1938R3](https://wg21.link/P1938R3) | 12 | `__cpp_if_consteval` 202106 | one reference count and one type identity for run time and for constant evaluation | `constant_evaluation.cpp`, `static_addresses.cpp` |

The standard library facilities that must work during constant evaluation (`std::vector`,
`std::string`, `std::unique_ptr`, `std::expected`, `std::optional`, the algorithms,
`std::source_location`, virtual functions and `new`) are exercised by `constant_evaluation.cpp`.

The frontend without static reflection uses none of the first six rows. What it needs instead,
with what GCC 16.2.0 and Clang 23.1.5 both announce (`probes/feature_macros.cpp` prints the macros
of the compiler of the build, and the build checks them):

| Facility | Paper | Macro in both | Used for | Probe |
| --- | --- | --- | --- | --- |
| Structured bindings that introduce a pack | [P1061R10](https://wg21.link/P1061R10) | `__cpp_structured_bindings` 202411 | the data members of an aggregate | `declaration_readers.cpp` |
| `__PRETTY_FUNCTION__`, an extension of GCC that Clang has too | none | none | the names of types and functions, the enumerators of an enumeration | `classic_identity.cpp`, `declaration_readers.cpp` |
| A friend function that a class template defines when it is instantiated, looked up from elsewhere ("friend injection") | none: [CWG 2118](https://cplusplus.github.io/CWG/issues/2118.html) is open against it | none | the parameter types of a constructor that its class does not declare, and only where `DICXX_CONSTRUCTOR_DETECTION` asks for the search | `constructor_parameters.cpp`, `conversion_access.cpp` |
| Values of class type as template arguments | [P0732R2](https://wg21.link/P0732R2), [P1907R1](https://wg21.link/P1907R1) | `__cpp_nontype_template_args`: 201911 in GCC; Clang announces 201411 and has what is used | where a name stays: one object for every text; `NamedParameter<P, "name">` | `text_as_template_argument.cpp` |
| User-generated `static_assert` messages | [P2741R3](https://wg21.link/P2741R3) | `__cpp_static_assert` 202306 | the diagnostics of the library and the report of a verification, as values with `data()` and `size()` | `static_assert_text.cpp` |
| A deleted function with a reason | [P2573R2](https://wg21.link/P2573R2) | `__cpp_deleted_function` 202403 | the annotations of the library, which must not go unread in this frontend | `annotation_without_reflection.cpp` |
| `if consteval` | [P1938R3](https://wg21.link/P1938R3) | `__cpp_if_consteval` 202106 | one type identity for run time and for constant evaluation | `classic_identity.cpp` |

Clang 23.1.5 announces no `__cpp_impl_reflection`, no `__cpp_lib_define_static` and no
`__cpp_constexpr_exceptions`.

Two facilities of the standard library that the library uses are not in every standard library
that Clang 23 is used with. Where one is absent, the library has what stands in; the status
column is what each library announces (`probes/standard_library.cpp` prints it, and the build
checks it):

| Facility | Paper | Macro | GCC 13.5 to 16.2 | LLVM 23.1.5 | Used for | What stands in |
| --- | --- | --- | --- | --- | --- | --- |
| `std::move_only_function` | [P0288R9](https://wg21.link/P0288R9) | `__cpp_lib_move_only_function` | 202110 | not announced | the release function of a `Resource`, what stops a service | `dicxx/detail/move_only_function.hpp` |
| `std::osyncstream` | [P0053R7](https://wg21.link/P0053R7) | `__cpp_lib_syncbuf` | 201803 | not announced; 201803 with `-fexperimental-library` | the log of the launcher and the output of the roles, written whole by several threads | `dicxx/detail/whole_write.hpp`, also with the flag (below) |

The tests and the examples use two more that the library does not: `std::format` of a range
([P2286R8](https://wg21.link/P2286R8), `__cpp_lib_format_ranges`: announced by the standard
libraries of GCC 15 and 16 and of LLVM 23, not by those of GCC 13 and 14) in the messages of the
ported tests of the solver, and `std::println` ([P2093R14](https://wg21.link/P2093R14),
`__cpp_lib_print`: not announced by the standard library of GCC 13) in the quickstart and the
shop.

## What the probes showed about GCC 16.2.0

These are observations of one compiler release, each made by compiling a probe or an experiment
during the work on this port.

- `^^std::string` reflects the alias `std::string`, not the type it names; `type_of` of a
  parameter declared with that alias gives the type. Comparisons need `std::meta::dealias`.
- An annotation must be a value of a structural type, and a pointer to a string literal is not a
  permitted value: `[[=named{"x"}]]` with a `const char*` member is rejected. A `consteval`
  constructor that passes the text through `std::define_static_string` makes it one.
- `std::define_static_array` needs a structural element type. `std::string_view` is not one;
  `const char*` into static strings is.
- The annotation of an enumerator follows its name: `prod [[=named("production")]]`.
- A function given as a constant pointer leads back to its declaration, with the annotations of its
  parameters, through `std::meta::reflect_function`.
- `std::map` and `std::unordered_map` are not usable during constant evaluation in libstdc++ 16.2.
- A function that builds a description with heap-allocated, polymorphic parts can be evaluated
  during constant evaluation, as long as nothing allocated survives the evaluation, and called
  again at run time. The library is built on that.
- With `-fsanitize=undefined`, which implies `-fno-delete-null-pointer-checks`, a comparison of
  the addresses of two static objects that the linker merges is not a constant expression, and
  neither is the comparison of such an address with `nullptr`. That concerns inline variables,
  instances of variable templates, the results of `std::define_static_string` and
  `std::define_static_array`, and the objects behind `typeid`: `typeid(A) != typeid(B)` is refused
  in a `static_assert`. `-fsanitize=address` alone changes nothing. The constructors of
  `std::string` from a pointer and `std::string_view::find` make such comparisons and fail on a
  text from `std::define_static_string`; construction from a range of iterators works. The
  library therefore compares what static objects contain, never their addresses, in everything
  that runs during constant evaluation (`probes/static_addresses.cpp` prints which mode the
  compiler is in, and the build checks it). Two types are told apart there by throwing a tag of
  one and catching it as the tag of the other (P3068), which the same probe shows.
- `std::meta::display_string_of` is no identity of a type, in two ways. Distinct types can print
  alike (two uses of a template whose default argument is a closure type; `Number<1>` and
  `Number<1u>`). And one type can print in two ways: GCC prints a specialisation the way a
  translation unit first wrote it, `Cache<User>` or `Cache<User, Lru>`, so two units of a program
  have two texts for one type (`tests/core/tu/spelling_test.cpp`).
- `std::meta::source_location_of` gives the declaration that the translation unit sees: the
  forward declaration in a unit that has only that.
- With `-fsanitize=address`, a `std::source_location` inside an inline variable template does not
  link in two translation units: "defined in discarded section" (`probes/asan_source_location`
  shows it without the library, and that plain data links).
- A `const` local variable of an aggregate type that holds a short `std::string` is refused
  during constant evaluation: "modifying a const object". Without the `const`, or with the value
  returned from a function, the same code is accepted (`probes/const_aggregate_string.cpp`).
- At `-O3`, assigning one `std::move_only_function` to another draws `-Wmaybe-uninitialized` from
  inside the standard library; constructing instead of assigning does not. The release
  configuration and the nix build compile at `-O3` with warnings as errors.

## What the probes showed about Clang 23.1.5

Observations of one compiler release with the standard library of GCC 16.2.0, each with the probe
that the build runs.

- `-freflection` is accepted with a warning that the argument is unused, and nothing is behind it:
  no `__cpp_impl_reflection`, and `^^` is no operator (`feature_macros.cpp`, the test
  `probe.feature_macros.flag`). An annotation, `[[=expression]]`, is a syntax error
  (`annotation_without_reflection.cpp`). GCC 16.2 without `-freflection` accepts the annotation,
  looks at its expression and keeps nothing of it, which the same probe shows.
- There are no exceptions during constant evaluation (P3068). The addresses of two static objects
  are compared there instead, and Clang accepts that with and without `-fsanitize=undefined`, where
  GCC refuses it with the sanitizer (`classic_identity.cpp`).
- `__PRETTY_FUNCTION__` spells a type otherwise than GCC does: `const probe::Server &`,
  `(anonymous namespace)`, `int (probe::Server &)`, `unsigned long`, and a closure as `(lambda at
  file.cpp:3:9)`, by its file as the file was given to the compiler. GCC leaves the namespace of
  the function itself out of the names that it writes there; Clang does not (`classic_identity.cpp`;
  `tests/functoid/type_name_test.cpp` has the names of both).
- A scoped enumeration that is a member of a class template has its enumerators only after
  something looked into it: until then a value of it is printed as a cast, `(probe::Feature<int>::
  Switch)1`, where GCC prints the enumerator (`declaration_readers.cpp`).
- A `constexpr` function template that is defined after its first use is undefined in a constant
  expression that calls it; GCC accepts the call (`constexpr_template_definition.cpp`).
- A constant evaluation is stopped after 1,048,576 steps unless `-fconstexpr-steps` says otherwise:
  "constexpr evaluation hit maximum step limit; possible infinite loop?" (`constexpr_steps.cpp`).
- A failed static assertion begins with "static assertion failed due to requirement '...': ",
  where GCC writes "static assertion failed: " (`static_assert_text.cpp`).
- A constant that a function returned and that points into itself can be read; GCC 16.2 refuses it
  as "used in its own initializer" (`self_reference.cpp`).
- A conversion function that is private converts for a friend and for nobody else, as with GCC.
  When a constraint tried such a conversion in vain, Clang has evaluated its exception
  specification all the same, and GCC 16.2 has not; and a constructor whose parameter needs a
  deleted conversion function is left aside by Clang for another constructor that fits, where GCC
  chooses it and refuses the call (`conversion_access.cpp`).
- The parameter types of a constructor are read by friend injection where the library is asked to
  look for a constructor (`DICXX_CONSTRUCTOR_DETECTION`), and what the probe prints is read in the
  same way by both compilers: a parameter that is taken by value as a reference, a pointer as a
  reference to a pointer that is not const, a reference to a const pointer as that
  (`constructor_parameters.cpp`). They do not count alike where a class has two constructors of
  which one ends with an ellipsis, for the reason of the point before; the library refuses the
  class with both, in two wordings (`tests/functoid/readers_test.cpp`, `OverloadedOnAnEllipsis`).

## What the probes showed about the standard libraries

Observations of Clang 23.1.5 with the standard library of LLVM 23.1.5 and with those of GCC 13.5.0
to 16.2.0, each with the probe that the build runs. [compiler-support.md](compiler-support.md),
"Standard libraries", says what the library does about each.

The standard library of LLVM 23.1.5:

- It has no `std::move_only_function` and announces none (`standard_library.cpp`).
- It announces `std::osyncstream` only when the compiler is given `-fexperimental-library`
  (`standard_library.cpp`, the test `probe.standard_library.experimental`). That
  `std::osyncstream` hands its text to the buffer of the stream in one piece, and does not flush
  the stream when the request came before: after `std::osyncstream(stream) << text <<
  std::flush;` the buffer has the text and was not asked to hand it on (`synced_flush.cpp`). The
  standard says that the request is recorded and carried out when the text is handed over
  ([syncstream.syncbuf.virtuals], [syncstream.syncbuf.members]), and the standard library of GCC
  does that. In the header of LLVM 23.1.5, `sync` does nothing unless `emit_on_sync` is set.
- The call of `std::default_delete` is declared `noexcept` (`standard_library.cpp`). The standard
  declares it without and lets a library add it; the standard libraries of GCC 13 to 16 do not.
  With it, an exception from the destructor of an object that a `std::unique_ptr` deletes ends the
  program, also when the deleter is called by hand and not by the destructor of the pointer.
- It tells Clang by which name a specialisation of its templates goes, and Clang writes that name
  in `__PRETTY_FUNCTION__`: `std::ostream`, `std::wstring`, `std::wstring_view`, where it writes
  `std::basic_ostream<char>`, `std::basic_string<wchar_t>`, `std::basic_string_view<wchar_t>`
  with the standard library of GCC, as GCC itself does (`standard_library.cpp`;
  `tests/functoid/type_name_test.cpp` has both spellings). The inline namespace of the library
  is not written.

The standard libraries of GCC before 16, with Clang 23.1.5:

- With that of GCC 13.5.0, the constructor `std::string(n, c)` is no constant expression:
  "undefined function '_M_construct' cannot be used in a constant expression". `to_string`, a
  function of the same header, uses the constructor before the header defines what the
  constructor calls, and Clang goes by the definitions it has seen where a function is first used
  (`constant_string_of_characters.cpp`, `constexpr_template_definition.cpp`). The same characters
  appended to an empty text, `append(n, c)`, are evaluated. With the standard libraries of
  GCC 14.4.0 to 16.2.0 and of LLVM 23.1.5 the constructor is evaluated too.
- That of GCC 13.5.0 has no `<print>`, and those of GCC 13.5.0 and 14.4.0 do not format a range
  with `std::format` (`standard_library.cpp`). Both have `std::move_only_function` and
  `std::osyncstream`.
