# The public interface

A tour of what an application uses, in the order in which it uses it. Every name is in the
namespace `dicxx` and comes with `#include "dicxx/dicxx.hpp"`; the comments in the headers are the
reference. The code below is one application, `tests/core/api_tour_test.cpp`, which is compiled
and run with the tests.

## The application

Ordinary classes. Nothing here includes the library, except the two types that an application
receives from it: a set and a subcontext. They are written for static reflection, which reads the
one constructor of a class. Without static reflection no constructor is read that its class does
not declare: there each of these classes that is no aggregate has one line more, the member alias
`dicxx_inject`, as "One source for both frontends" below shows. The test of this tour is built with
`DICXX_CONSTRUCTOR_DETECTION`, which lets the library look for the constructors instead.

```cpp
struct Config { std::string dsn; int pool = 4; };

struct Repository { virtual ~Repository() = default; virtual std::string describe() const = 0; };
struct Postgres : Repository { explicit Postgres(const Config& config); /* ... */ };
struct InMemory : Repository { /* ... */ };

struct Check { virtual ~Check() = default; virtual std::string name() const = 0; };
struct RepositoryCheck : Check { explicit RepositoryCheck(Repository& repository); /* ... */ };
struct DiskCheck : Check { /* ... */ };

struct Handler { Handler(const Request& request, Repository& repository, const Logger& logger); /* ... */ };

Invoice make_invoice(Repository& repository, std::string customer, int amount);

struct Service {
    Service(Repository& repository, const dicxx::Set<Check>& checks, dicxx::Subcontext<Handler>& handlers,
            std::function<Invoice(std::string, int)> invoices);
};
```

## Axes

An axis is an enumeration and its choices are the enumerators. Names come from the identifiers, or
from `dicxx::named`.

```cpp
enum class [[=dicxx::named("repo")]] Repo { prod, dummy };
enum class Mode { test, live };
```

An annotation needs static reflection. A function `dicxx_axis` beside the enumeration says the
same for every compiler, see "One source for both frontends" below:

```cpp
enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }
```

| | |
| --- | --- |
| `Repo::prod` | converts to a `Choice` wherever one is expected |
| `Axis<Repo>().is(Repo::prod)` | the same choice, spelt out; `Axis<E>` also has `name()`, `choices()`, `parse(text)` |
| `Activation{Repo::prod, Mode::test}` | a choice on some or all axes; `.with(choice)`, `.to_string()` |
| `parse_activation<Repo, Mode>("repo:dummy Mode:live")` | an activation read from text: `std::expected<Activation, std::string>` |
| `[[=dicxx::no_choice]]` on an enumerator | the enumerator is not a choice of the axis |
| `AxisDeclaration<E>().named("n").choice(e, "n").no_choice(e)`, returned by `dicxx_axis(E)` | the same without annotations: the name of the axis, the name of a choice, an enumerator that is no choice |

## Definitions and modules

A module is built by a `constexpr` function, so that the compiler can evaluate it too.

```cpp
constexpr dicxx::Module requests() {
    using namespace dicxx;
    return module(make<Handler>());
}

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(
        // a key, two implementations, chosen by the axis
        make<Repository>().tagged(Repo::prod).from<Postgres>(),
        make<Repository>().tagged(Repo::dummy).from<InMemory>(),
        // a value, a closure, a modification
        make<Config>().from_value(Config{"db.internal/app", 8}),
        make<Logger>().from([] { return Logger{"["}; }),
        modify<Logger>().by([](Logger& logger, const Config& config) { logger.prefix += config.dsn + "] "; }),
        // a set: one element always, one only when live
        many<Check>().add<RepositoryCheck>().add<DiskCheck>().tagged(Mode::live),
        // what lives for one request, with the request supplied by the caller
        make_subcontext<Handler>(requests()).local<Request>(),
        // assisted injection: the caller gives the customer and the amount
        make<std::function<Invoice(std::string, int)>>().from(factory<Invoice(std::string, int)>(&make_invoice)),
        make<Service>());
}
```

| Definition | Meaning |
| --- | --- |
| `make<T>()` | the component `T`, made by `T`'s own constructor |
| `.from<Impl>()` | by the constructor of `Impl`, which is `T` or derived from it |
| `.from<&f>()` | by a free function whose declaration is read, with its `dicxx::named` annotations |
| `.from(callable)` | by a closure, a function object, a pointer to a function, or a functoid |
| `.from_value(v)`, `.from_reference(object)` | a copy per locator; an object that lives elsewhere |
| `.use<Other>()` | the component of another key serves as this one |
| `.from_resource(acquire, release)` | a value with a function that releases it |
| `.named("n")` | the key gets a name: `key_of<T>("n")` |
| `.tagged(choices...)` | the binding applies only under these choices |
| `.aliased<Base>()` | the same component under a second key |
| `.annotate_arg(i, "n")`, `.annotate_type<P>("n")`, `.annotate_all<P>("n")` | a parameter depends on a named component: the one at a position, the only one of a type, or every unnamed one of a type |
| `.add_dependency<U>()` | `U` is made first, without being passed |
| `many<T>().add<Impl>().add(callable).add_value(v).use<U>()` | elements of the set; the component is `Set<T>`; `.tagged(...)` after an element makes that element conditional |
| `modify<T>().by(f)` | runs after `T` was made; returns nothing (changed in place) or a replacement |
| `make_subcontext<T>(module).local<L>().extract_with(f)` | the component `Subcontext<T>`: a `T` per run, with `L` supplied by the caller |
| `module(defs_and_modules...)`, `a.overridden_by(b)` | composition; `b` replaces the bindings of the keys it binds |

`Module::validate()` lists the mistakes that are not compile errors; `plan` and `verify` report
them too. `Module::to_string()`, `bindings()` and `axes()` show what a module holds.

## Verification

```cpp
constexpr dicxx::StaticReport wiring = dicxx::verify_static(app, dicxx::Verification().roots<Service>());
static_assert(wiring.ok, wiring.message);
```

The compiler evaluates `app()` and runs the verifier on it: every permitted activation gives a
plan for the roots, or the program does not compile and the message is the report. At run time
the same function is `verify(module, verification)` and returns a `Report`.

`StaticReport::message` is a `std::string_view` with static reflection. Without it the report
keeps its text in itself, and the message is that text: it converts to a `std::string_view`, so
`std::string_view(wiring.message)` is what both compile where the message is printed or searched.

| `Verification()` | |
| --- | --- |
| `.roots<A, B>()`, `.root(key)` | what the application asks for |
| `.exclude(choices...)` | a combination of choices that is never activated together |
| `.provided<P>()`, `.provided(key)` | a key that the surroundings supply |
| `.budget(pairs)`, `.search_budget(steps)` | bounds of the work; exhausting one gives an incomplete report |
| `.allow_unused()` | bindings that are never selected do not fail the report |

`Report::ok()` is true only for a verification that ran to its end, verified something and found
nothing: `failures` (each with `under`, a `counterexample` and the `issue`), `unused`,
`incomplete`, `vacuous`, `to_string()`.

## Planning and provisioning

```cpp
dicxx::Injector injector;
auto plan = injector.plan(app(), Activation{Repo::dummy, Mode::test}, roots<Service>());
if (!plan) { /* plan.error().to_string(): every issue, with the path from a root */ }

auto locator = injector.produce(*plan);
if (!locator) { /* locator.error().to_string(); what had been made is destroyed already */ }

Service& service = locator->get<Service>();
```

| | |
| --- | --- |
| `plan(module, activation, roots)`, `Injector::plan` | `std::expected<Plan, PlanningError>`; nothing is constructed |
| `Plan` | `steps()`, `step(key)`, `imports()`, `to_string()`, `dot()`; a plan can be produced many times |
| `Injector::produce(plan)` | `std::expected<Locator, ProvisioningError>`: the components, in a new locator |
| `Injector(parent_locator)` | keys that the module does not bind come from the parent |
| `Locator` | `get<T>()`, `get<T>("n")` (throw `LookupError`), `find<T>()` (null when absent), `has(key)`, `keys()`, `close()` |
| `Injector::run(module, activation, function)` | plans for the parameters of the function, produces, calls, destroys: `std::expected<R, RunError>` |
| `plan_static(app, activation, roots)` | a `StaticPlan` made by the compiler: `ok()`, and `message()` with the planning error when there is one; `.thaw(module)` gives the `Plan` at run time, without solving, and its `to_string()` the text |

```cpp
auto described = Injector().run(app(), Activation{Repo::prod, Mode::live},
                                [](Repository& repository, const Set<Check>& checks) {
                                    return repository.describe() + ", " + std::to_string(checks.size()) + " checks";
                                });
```

[ownership.md](ownership.md) says what a parameter receives, what a provider may return, and when
components end.

## Subcontexts and factories

```cpp
Request request{"/orders"};
auto answer = service.handlers->run([](Handler& handler) { return handler.answer; }, dicxx::local(request));
// std::expected<std::string, dicxx::RunError>: the Handler lived for the call

Invoice invoice = service.invoices("alice", 100);   // the Repository comes from the locator
```

`factory<R(Args...)>(callable)` and `factory_of<R(Args...), T>()` make the functoid of a
`std::function<R(Args...)>`: the parameters of the signature come from the caller, the others are
dependencies. `dicxx::assisted_at<...>` says which parameter is which when a type repeats.

## Functoids

A `Functoid<X>` is a function with the list of what it needs. Definitions take functoids
everywhere they take functions.

| | |
| --- | --- |
| `functoid<&f>()`, `functoid<^^f>()` | from a function, with its declaration; the second form needs static reflection |
| `functoid(callable)` | from a closure, a function object or a pointer to a function |
| `functoid<R(Ps...)>(callable)` | from a generic or overloaded callable, the signature declared |
| `constructor<T>()`, `constructor_with<T, Ps...>()` | from a class: by its `dicxx_inject`, its data members or, with static reflection, its one constructor; by the constructor that takes `Ps` |
| `pure(value)`, `reference(object)`, `identity<T>()` | a constant, a borrowed object, the component itself |
| `.map(f)`, `.map2(other, f)`, `.zip(other)`, `.ap(other)`, `.flat_ap(other)` | composition; the result needs what both need |
| `.add_dependency<T>()`, `.annotate_arg(i, "n")`, `.annotate_type<P>("n")`, `.annotate_all<P>("n")` | changes of what is needed |
| `.provider()` | the description: `params()`, `result()`, `name()`, `to_string()` |

## One source for both frontends

The library reads the declarations of an application with static reflection where the compiler has
it (GCC 16), and with a second frontend where it has none (Clang 23).
[reflection.md](reflection.md) says how each of them reads. What the second does not read, an
application says in a form that both read: the name of an axis, the name of a component, and which
constructor of a class receives components. An application that keeps to the forms of this section
compiles with both and means the same to both: the same keys, the same names, the same order of
choices, the same plans. The code is that of `tests/core/portable_test.cpp`, which every build
compiles, with whichever frontend it has and without `DICXX_CONSTRUCTOR_DETECTION`, and holds to
one set of expectations.

Axes:

```cpp
// An axis is an enumeration. Its choices are the enumerators in the order of their values, which
// is the order of their declaration unless the values say otherwise: the values of a portable
// axis go up, and lie between -128 and 127.
enum class Mode { test, live };

// dicxx_axis, a function beside the enumeration, says what an annotation would say: another name
// for the axis, another name for a choice, and an enumerator that is no choice.
enum class Repo { prod, dummy, count };
constexpr auto dicxx_axis(Repo) {
    return dicxx::AxisDeclaration<Repo>().named("repo").choice(Repo::dummy, "memory").no_choice(Repo::count);
}
```

Classes:

```cpp
// A class says which constructor receives components: the member alias dicxx_inject is a function
// type with exactly the parameter types of that constructor. Static reflection would read the one
// constructor of this class without the alias; without static reflection no constructor is read
// that its class does not declare.
struct Postgres : Repository {
    using dicxx_inject = void(const Config&, Logger&);

    Postgres(const Config& config, Logger& log) : text(log.prefix + " postgres at " + config.url) {}
    std::string describe() const override { return text; }
    std::string text;
};

// A class that takes no component says that too, unless it is an aggregate. This one has a virtual
// function, and so is none.
struct InMemory : Repository {
    using dicxx_inject = void();

    std::string describe() const override { return "memory"; }
};

// The alias chooses among several constructors, has every parameter of a constructor with a
// default argument, and names a component: dicxx::NamedParameter<P, "name"> stands for a
// parameter P that receives the component "name".
struct Mailer {
    using dicxx_inject = void(Logger&, dicxx::NamedParameter<const std::string&, "sender">, int);

    Mailer(Logger& log, const std::string& sender, int retries = 3)
        : text(log.prefix + " mail from " + sender + ", " + std::to_string(retries) + " tries") {}
    explicit Mailer(std::string text) : text(std::move(text)) {}

    std::string text;
};

// An aggregate is made from one component per data member, in their order, and needs no alias.
// When it has one, the alias repeats the types of the members, and its use is to name components.
struct Limits {
    using dicxx_inject = void(dicxx::NamedParameter<int, "retries">, const Config&);

    int retries;
    const Config& config;
};
```

The module, and its verification by the compiler:

```cpp
// The parameters of a function have no names that both frontends read: the binding names them.
inline std::string sender_of(const Config& config, const std::string& host) { return host + "@" + config.url; }

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(
        make<Config>().from_value(Config{}),
        make<Logger>().from_value(Logger{}),
        make<Repository>().tagged(Repo::prod).from<Postgres>(),
        make<Repository>().tagged(Repo::dummy).from<InMemory>(),
        make<std::string>().named("host").from_value(std::string("shop")),
        make<std::string>().named("sender").from<&sender_of>().annotate_arg(1, "host"),
        make<int>().named("retries").tagged(Mode::test).from_value(1),
        make<int>().named("retries").tagged(Mode::live).from_value(5),
        make<int>().from_value(2),
        make<Mailer>(),
        make<Limits>(),
        make<Service>());
}

// Every assembly is verified by the compiler. The report is a constexpr variable; where its text
// is needed as a std::string_view, it is converted to one.
constexpr dicxx::StaticReport wiring = dicxx::verify_static(app, dicxx::Verification().roots<Service>());
static_assert(wiring.ok, wiring.message);
static_assert(std::string_view(wiring.message).starts_with("verification passed"));
```

A function that is run with components:

```cpp
// A closure names its parameters with annotate_arg, also where it is run with components.
auto described = dicxx::Injector().run(app(), dicxx::Activation{Repo::dummy, Mode::live},
                                       dicxx::functoid([](Service& service, int retries) {
                                           return service.describe() + ", " + std::to_string(retries) + " retries";
                                       }).annotate_arg(1, "retries"));
```

The rules, in one place:

| Where | Write | Why: without static reflection |
| --- | --- | --- |
| an axis | enumerators whose values go up in the order of their declaration, each value once, all from -128 to 127 | the choices are found by their values and stand in that order; a value outside the range is not found (`DICXX_ENUMERATOR_MIN` and `DICXX_ENUMERATOR_MAX` move the range, for every translation unit alike); of two enumerators with one value one is seen |
| the name of an axis or of a choice, an enumerator that is no choice | `dicxx_axis`, and no `[[=dicxx::named]]` or `[[=dicxx::no_choice]]` | an annotation is no syntax that Clang 23 knows; GCC knows it, and the three annotations of the library do not compile in this frontend |
| a class that is made from components and is no aggregate | `using dicxx_inject = void(...);` with exactly the parameter types of one public constructor that the class declares itself and that is no template, `void()` for a class that takes none; for a class that cannot be changed, a binding with `constructor_with<T, Ps...>()` or with a function | no constructor is read that its class does not declare, and a class without the alias does not compile as a component; static reflection reads the one public constructor of a class without it |
| `DICXX_CONSTRUCTOR_DETECTION` | not defined | the macro lets the second frontend look for the constructor of a class that declares none, and what it finds is not always the constructor that static reflection reads: [reflection.md](reflection.md), "What the detection cannot see" |
| a component with a name | `dicxx::NamedParameter<P, "name">` in `dicxx_inject`; `.annotate_arg(i, "name")` or `.annotate_type<P>("name")` on a binding or a functoid | the parameters of a function, a closure and a constructor carry no annotation |
| a function | `functoid<&f>()`, `.from<&f>()` | `functoid<^^f>()` is reflection |
| a function object | one call operator that is `const` and no template, and no other member of that name | a call operator beside a template is not read; none and several of a `final` class are not told apart |
| the report of `verify_static` or `roles::check_static` | `constexpr auto wiring = ...; static_assert(wiring.ok, wiring.message);`, and `std::string_view(wiring.message)` where the message is printed or searched | the message is a text in the report, of at most `DICXX_STATIC_REPORT_CAPACITY` characters (4096); a longer report is cut and says so |
| a plan by the compiler | `plan_static`, as with reflection | the plan keeps its tables in itself; one that needs more than `DICXX_STATIC_PLAN_CAPACITY` entries (4096) is not made and says what it needs |
| a text that a test expects | no name of a closure, of an integer type other than `int`, or of a type that is local to a function | the compilers spell these differently, with either frontend |
| the build | one frontend for every translation unit of a program: GCC with `-freflection`, or with `DICXX_NO_REFLECTION` for the frontend that Clang gets, and the library does not compile with neither; for Clang `-fconstexpr-steps` where the compiler verifies a large module | [compiler-support.md](compiler-support.md) has the flags and the numbers |

What such a program does not use is what only reflection has: `[[=dicxx::named]]`,
`[[=dicxx::inject]]`, `[[=dicxx::no_choice]]`, `functoid<^^f>()`, and a class that is made by a
constructor which it does not declare. Everything else of this document is the same for both
frontends.

## For those who know distage or Gore

| distage (Scala) | Gore | dicxx |
| --- | --- | --- |
| `make[T].from[Impl]` | `Make[T]().From(f)` | `make<T>().from<Impl>()`, `.from(f)`, `.from<&f>()` |
| `.named("n")`, `.tagged(Repo.Prod)`, `.aliased[B]` | `.Named`, `.Tagged`, `.Aliased` | `.named("n")`, `.tagged(Repo::prod)`, `.aliased<B>()` |
| `.annotateParameter[P]("n")`, `.addDependency[B]` | `.AnnotateArg`, `.AnnotateType`, `.AddDependency` | `.annotate_type<P>("n")`, `.annotate_arg(i, "n")`, `.add_dependency<B>()` |
| `many[T].add[Impl]` | `Many[T]().Add(f)` | `many<T>().add<Impl>()`; the component is `Set<T>` |
| `modify[T].by(...)` | `Modify[T]().By(f)` | `modify<T>().by(f)` |
| `makeSubcontext[T]`, `.localDependency[L]`, `.extractWith` | `MakeSubcontext[T](m).LocalDependency(k)` | `make_subcontext<T>(m).local<L>().extract_with(f)` |
| `Activation(Repo -> Repo.Prod)` | `Activate(Repo.Is("prod"))` | `Activation{Repo::prod}` |
| `Injector().plan`, `.produce`, `.produceRun` | `Plan`, `Produce`, `Run` | `plan`, `produce`, `run` |
| `PlanVerifier`, `Injector().verify` | `Verify(m, Roots(...), Exclude(...))` | `verify(m, Verification().roots<...>().exclude(...))`, `verify_static` |
| `Lifecycle` | `FromResource` | a destructor; `Resource<T>`, `from_resource` |
| `Functoid` | `Functoid`, `Of`, `Fn1`... | `Functoid<X>`, `functoid(...)` |
| `Locator` | `Locator` | `Locator` |
