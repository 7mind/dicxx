# dicxx: distage for C++26

A port of [distage](https://izumi.7mind.io/distage/), the dependency injection library of the Scala
project [Izumi](https://github.com/7mind/izumi), to C++26. It follows the Go port,
[Gore](https://github.com/7mind/gore), and adds what C++26 makes possible: the dependencies of a
constructor are read by static reflection, and the same planner and verifier that run in the
program run inside the compiler. A compiler that has no static reflection yet, Clang 23, gets a
second frontend: it reads what can be read without it, and a class says which constructor receives
its components.

A module describes not one object graph but a family of them. **Axes** name the ways in which an
application can be assembled (`repo: prod | dummy`), bindings say under which choices they apply,
and an **activation** picks the choices when the program starts. From the components asked for,
the **roots**, a planner selects the bindings that the activation leaves, in the order in which
they must be constructed, and constructs nothing else.

The point of the design: whether **every** activation gives a plan is a question about the module,
and it can be answered before anything runs. dicxx answers it in a `static_assert`.

```cpp
constexpr dicxx::StaticReport wiring = dicxx::verify_static(app, dicxx::Verification().roots<Service>());
static_assert(wiring.ok, wiring.message);
```

One executable still contains all assemblies and chooses among them at startup. What the compiler
has established is that none of them is broken.

## Quickstart

`examples/quickstart/main.cpp`, complete:

```cpp
// The idea of distage in one file: an application that can be assembled in two ways, a check of
// both by the compiler, and a run of each.
#include <print>
#include <string>
#include <string_view>

#include "dicxx/dicxx.hpp"

// The application. A class that the library constructs says with the member alias dicxx_inject
// which constructor receives components: without static reflection the library reads no
// constructor that is not declared to it. With static reflection the alias is optional.

struct Repository {
    virtual ~Repository() = default;
    virtual std::string describe() const = 0;
};

struct Config {
    std::string dsn;
};

// Postgres holds a connection for as long as it lives.
class Postgres : public Repository {
  public:
    using dicxx_inject = void(const Config&);

    explicit Postgres(const Config& config) : dsn_(config.dsn) { std::println("connect to {}", dsn_); }
    ~Postgres() override { std::println("disconnect from {}", dsn_); }
    std::string describe() const override { return "postgres at " + dsn_; }

  private:
    std::string dsn_;
};

class InMemory : public Repository {
  public:
    using dicxx_inject = void();

    std::string describe() const override { return "memory"; }
};

class Service {
  public:
    using dicxx_inject = void(Repository&);

    explicit Service(Repository& repository) : repository_(repository) {}
    void serve() const { std::println("serving from {}", repository_.describe()); }

  private:
    Repository& repository_;
};

// The ways to assemble it: one axis with two choices, and a binding of the repository for each.
// dicxx_axis names the axis for what is printed and read; where the compiler has static
// reflection, the annotation [[=dicxx::named("repo")]] on the enumeration says the same.

enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(
        make<Repository>().tagged(Repo::prod).from<Postgres>(),
        make<Repository>().tagged(Repo::dummy).from<InMemory>(),
        make<Service>());
}

// app has a mistake that shows only in production: nothing binds Config.
constexpr dicxx::Module fixed() {
    using namespace dicxx;
    return module(app(), make<Config>().from_value(Config{"db.internal/shop"}));
}

// Verification runs inside the compiler and constructs nothing. Were `mistake` asserted like
// `wiring`, the build would stop, with the report that main prints first as the message.
constexpr dicxx::StaticReport mistake = dicxx::verify_static(app, dicxx::Verification().roots<Service>());
static_assert(!mistake.ok);

constexpr dicxx::StaticReport wiring = dicxx::verify_static(fixed, dicxx::Verification().roots<Service>());
static_assert(wiring.ok, wiring.message);

int main() {
    using namespace dicxx;
    std::println("{}", std::string_view(mistake.message));

    // the same verification at run time, for a module that is known only then
    std::println("{}", verify(fixed(), Verification().roots<Service>()).to_string());

    // run plans what the function needs, constructs it, calls the function and destroys
    // everything. The in-memory assembly never touches Config or Postgres.
    Injector injector;
    for (Repo repo : {Repo::dummy, Repo::prod}) {
        auto served = injector.run(fixed(), Activation{repo}, [](Service& service) { service.serve(); });
        if (!served.has_value()) {
            std::println(stderr, "{}", served.error().to_string());
            return 1;
        }
    }
    return 0;
}
```

It prints (`examples/quickstart/output.txt`):

```text
verification failed: 1 failure, 0 unused bindings

missing binding: Config
    path: Service -> Repository -> Config
    needed by:
        make Repository {repo:prod} := Postgres(Config) -> Postgres (quickstart/main.cpp:63)
    under: repo:prod
    counterexample: repo:prod
verification passed: every permitted activation gives a plan (5 pairs of a key and a partial activation examined)
serving from memory
connect to db.internal/shop
serving from postgres at db.internal/shop
disconnect from db.internal/shop
```

The first report is that of the module with the mistake: only the production assembly lacks
`Config`, and the report says under which choice, by which path and for which binding. Asserted in
a `static_assert`, the same report is the compiler's error message, and the program is not built.

`examples/shop` is a larger application: three axes, sets, a modification, assisted injection, a
subcontext per request, and settings that its surroundings supply. Its eight assemblies are
verified by the compiler, its tests run three of them, and the program chooses one from its command
line when it starts:

```sh
example_shop                                        # the assembly of a unit test
example_shop "repo:prod world:real scene:managed"   # production, in a directory of its own
example_shop "repo:nope"                            # unknown choice "nope" of the axis "repo": its choices are prod, dummy
```

## What there is

- **Functoids.** `dicxx::Functoid<T>` is a function together with the list of what it needs. It is
  read by reflection from a free function, a closure, a constructor or an aggregate, of any arity,
  and calls it directly. Where there is nothing to read (a generic lambda, an overloaded call
  operator, a class with several constructors) the signature is declared. Functoids compose: `map`,
  `map2`, `zip`, `ap`, `flat_ap`.
- **Ordinary classes.** With static reflection a constructor needs no macro, no base class and no
  registration, and the code of an application need not include the library. A dependency is named
  with `[[=dicxx::named("primary")]]` on the parameter, or from outside on the binding. Without
  static reflection a class with a constructor has one line more, a member alias with the
  parameter types of that constructor.
- **Two frontends.** With static reflection the library reads a declaration as it is written.
  Without it, it reads a function, the data members of an aggregate, the call operator of a closure
  and the enumerators of an enumeration by other means, and it reads no constructor that its class
  does not declare. A class and an enumeration say the rest in forms that both frontends read: the
  member alias `dicxx_inject`, the function `dicxx_axis`.
- **Axes and activations.** An axis is an enumeration; a choice is an enumerator. Bindings are
  selected by strict inclusion of their tags, as in distage. An activation is a value of the
  running program, built from enumerators or read from text (`parse_activation`).
- **Modules.** `make<T>()`, sets with `many<T>()`, modifications with `modify<T>()`, overriding,
  composition. A module is an immutable value that a `constexpr` function builds.
- **Planning.** `plan(module, activation, roots)` gives an inspectable `Plan` or every reason why
  there is none, each with the path from a root.
- **Verification.** `verify` answers exactly whether planning succeeds under every permitted
  activation, with a counterexample for each failure and a list of bindings that can never be
  selected. It does not enumerate the activations, its work is bounded by budgets, and a
  verification that proved nothing (a budget exhausted, or nothing left to verify) is not a
  success.
- **The same inside the compiler.** `verify_static` and `plan_static` are those two functions
  evaluated during constant evaluation: one implementation, two times at which it runs.
- **Ownership by RAII.** A locator owns its components and destroys them in the reverse order of
  construction, also when provisioning fails halfway. A component is constructed in place, has one
  address for its whole life and need be neither copyable nor movable. A binding of an interface
  to an implementation adjusts the pointer.
- **Subcontexts** for what lives shorter than the application, and **factories** for assisted
  injection.
- **Errors as values.** `std::expected` throughout; an exception of a constructor becomes a
  provisioning error after everything made so far was destroyed.
- **Roles and a launcher.** Several entrypoints of one application, tasks and services, chosen on
  the command line (`shop -u repo:prod :migrate :api`), stopped by a signal, and checked for every
  role under every activation, also by the compiler. A port of Gore's `roles` and `cli`.

## Using it

The library is header-only and needs C++26: GCC 16 with `-std=c++26 -freflection`, or Clang 23
with `-std=c++26`. Clang does not need the standard library of GCC 16: the library was tried
with that of LLVM 23 (`-stdlib=libc++`) and with those of GCC 13 to 16, and where one of them
lacks what the library uses, the library has its own.
[docs/compiler-support.md](docs/compiler-support.md) says what was tried with which compiler and
which standard library, how, and what verification inside the compiler costs. The solver alone,
`dicxx/solver/`, is C++23 and needs no reflection.

```cmake
add_subdirectory(dicxx)
target_link_libraries(app PRIVATE dicxx::dicxx)
```

```cpp
#include "dicxx/dicxx.hpp"
```

The CMake target asks the compiler whether it has static reflection and passes `-freflection` only
then. `DICXX_NO_REFLECTION`, as a CMake option or as a macro, chooses the frontend without
reflection for a compiler that has it. GCC 16 with neither the flag nor the macro does not compile
the library: it would accept the annotations of an application and read none of them.
`DICXX_CONSTRUCTOR_DETECTION`, a CMake option and a macro as well, lets the frontend without
reflection look for the constructor of a class that declares none; the next section says why that
is asked for and is not the default.

## Without static reflection

Clang 23 knows no annotation and has no `^^`, and without static reflection the library reads no
constructor that its class does not declare. A class with a constructor says which one receives
components in a member alias, a function type with the parameter types of that constructor. That
is two lines, the alias and the constructor (`tests/core/doc/portable_constructor.inc`):

```cpp
struct Postgres {
    using dicxx_inject = void(const Config&, Logger&);
    Postgres(const Config& config, Logger& log);
};
```

Both frontends read the alias, and a class needs no header of the library for it. The quickstart
above has it in its classes and compiles with Clang as it is (it prints with `std::println`, so
the standard library must have `<print>`, which that of GCC 13 has not); so does every program
that says in these forms what the other frontend reads from annotations
(`tests/core/doc/portable_short.inc`, compiled and run by every build, without a macro):

```cpp
// An axis gets its name from a function beside the enumeration.
enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }

// A class says which constructor receives components, and which of them has a name.
struct Replication {
    using dicxx_inject = void(Database&, dicxx::NamedParameter<Database&, "replica">);

    Replication(Database& primary, Database& replica) : text(primary.url + " -> " + replica.url) {}
    explicit Replication(std::string text) : text(std::move(text)) {}

    std::string text;
};

// The parameters of a function are named where the function is bound.
inline std::string describe(const Replication& replication, const Database& replica) {
    return replication.text + " (" + replica.url + ")";
}

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(make<Database>().from_value(Database{"primary"}),
                  make<Database>().named("replica").tagged(Repo::prod).from_value(Database{"standby"}),
                  make<Database>().named("replica").tagged(Repo::dummy).from_value(Database{"memory"}),
                  make<Replication>(),
                  make<std::string>().from<&describe>().annotate_arg(1, "replica"));
}

constexpr dicxx::StaticReport wiring = dicxx::verify_static(app, dicxx::Verification().roots<std::string>());
static_assert(wiring.ok, wiring.message);
```

`verify_static` and `plan_static` work as with reflection; what they return keeps its text and its
tables in itself, up to a capacity that a macro sets. What the second frontend does not read is
short: a parameter of a function has no name, a constructor is read only where its class declares
it, an enumerator outside -128 to 127 is not found, and the choices of an axis stand in the order
of their values. A class that is no aggregate and declares no constructor does not compile as a
component, and the message names what to write (the test
`functoid.readers.misuse.constructor_not_declared` has its words). [docs/api.md](docs/api.md), "One
source for both frontends", has the rules for a program that both compile, and
[docs/reflection.md](docs/reflection.md) how the reading works and where it ends.

`DICXX_CONSTRUCTOR_DETECTION`, defined before the first header of the library in every translation
unit of a program, or switched on as the CMake option of that name, lets the library look for the
constructor of a class that declares none. The search does not read declarations: it learns how
many arguments make a class, and not which constructor takes them. For a class with one public
constructor and no other way to be made, it finds that constructor or refuses the class. It is not
the default because of other classes: one that has a constructor which the search cannot see, and
beside it an inherited constructor or a constructor template, is constructed in another way than
static reflection constructs it, and no diagnostic says so.
[docs/reflection.md](docs/reflection.md), "What the detection cannot see", has such classes, and
`tests/core/detection_test.cpp` holds each of them to what the two frontends do with it.

## Documentation

- [docs/api.md](docs/api.md): a tour of the public interface, with a table of names for those who
  know distage or Gore.
- [docs/activation-semantics.md](docs/activation-semantics.md): which binding is selected, what
  verification proves, and how the agreement with distage and with Gore is checked.
- [docs/architecture.md](docs/architecture.md): the phases, the headers, how a definition becomes a
  component.
- [docs/roles.md](docs/roles.md): roles, the launcher, its command line and its check.
- [docs/ownership.md](docs/ownership.md): what a parameter receives, what a provider may return,
  when a component is constructed and destroyed, and what the library does not guarantee.
- [docs/reflection.md](docs/reflection.md): what is read from declarations, how a constructor is
  chosen, where reflection ends, how the frontend without reflection reads, and what its detection
  of constructors cannot see.
- [docs/design-decisions.md](docs/design-decisions.md): what was decided and rejected, what is not
  ported, and the known limits.
- [docs/compiler-support.md](docs/compiler-support.md): compilers, flags, build configurations, the
  limits of constant evaluation, and what does not run without reflection.
- [docs/upstream-reference.md](docs/upstream-reference.md): the revisions of the references, the
  language proposals, and what the probes showed about the compiler.
- [docs/implementation-report.md](docs/implementation-report.md): what is done, what is not, and
  what is known to be weak.
- [benchmarks/README.md](benchmarks/README.md): what the library costs the compiler and the
  running program, measured against hand-written wiring.
- [tools/mutants/README.md](tools/mutants/README.md): a fixed list of deliberate defects, and
  which of them the tests notice.

## Licence

MIT, see [LICENSE](LICENSE). [NOTICE.md](NOTICE.md) has the notices of the projects that dicxx is
adapted from: Gore (MIT) and izumi (BSD 2-Clause).

## Development

`nix develop` provides GCC 16, CMake and Ninja, and Clang 23 three times: as `clang++` with the
standard library of GCC 16, as `clang++-libcxx` with that of LLVM 23, and as `clang++-libstdcxx13`
with that of GCC 13.

```sh
cmake --preset default && cmake --build --preset default && ctest --preset default
cmake --preset sanitize && cmake --build --preset sanitize && ctest --preset sanitize
cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan
cmake --preset clang && cmake --build --preset clang && ctest --preset clang
```

`default` is an optimised build; `sanitize` builds everything with AddressSanitizer and
UndefinedBehaviorSanitizer, `tsan` with ThreadSanitizer; `debug` and `release` exist too. `clang`
and `clang-sanitize` build with Clang 23, and `no-reflection` with GCC and the frontend that Clang
gets. `clang-libcxx`, `clang-libcxx-sanitize` and `clang-libstdcxx13` build with Clang and the
standard libraries of LLVM 23 and of GCC 13. The tests are built with
`DICXX_CONSTRUCTOR_DETECTION`, because their classes say nothing about their constructors; the
examples, and the tests of what a user has without the macro, are built without it. `nix build`
builds and tests the library the way a consumer of the flake gets it, and `nix build .#clang`,
`.#clang-libcxx` and `.#clang-libstdcxx13` do the same with Clang and each of the three standard
libraries.
