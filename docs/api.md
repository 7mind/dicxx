# The public interface

A tour of what an application uses, in the order in which it uses it. Every name is in the
namespace `dicxx` and comes with `#include "dicxx/dicxx.hpp"`; the comments in the headers are the
reference. The code below is one application, `tests/core/api_tour_test.cpp`, which is compiled
and run with the tests.

## The application

Ordinary classes. Nothing here includes the library, except the two types that an application
receives from it: a set and a subcontext.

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

| | |
| --- | --- |
| `Repo::prod` | converts to a `Choice` wherever one is expected |
| `Axis<Repo>().is(Repo::prod)` | the same choice, spelt out; `Axis<E>` also has `name()`, `choices()`, `parse(text)` |
| `Activation{Repo::prod, Mode::test}` | a choice on some or all axes; `.with(choice)`, `.to_string()` |
| `parse_activation<Repo, Mode>("repo:dummy Mode:live")` | an activation read from text: `std::expected<Activation, std::string>` |
| `[[=dicxx::no_choice]]` on an enumerator | the enumerator is not a choice of the axis |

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
| `functoid<&f>()`, `functoid<^^f>()` | from a function, with its declaration |
| `functoid(callable)` | from a closure, a function object or a pointer to a function |
| `functoid<R(Ps...)>(callable)` | from a generic or overloaded callable, the signature declared |
| `constructor<T>()`, `constructor_with<T, Ps...>()` | from a class |
| `pure(value)`, `reference(object)`, `identity<T>()` | a constant, a borrowed object, the component itself |
| `.map(f)`, `.map2(other, f)`, `.zip(other)`, `.ap(other)`, `.flat_ap(other)` | composition; the result needs what both need |
| `.add_dependency<T>()`, `.annotate_arg(i, "n")`, `.annotate_type<P>("n")`, `.annotate_all<P>("n")` | changes of what is needed |
| `.provider()` | the description: `params()`, `result()`, `name()`, `to_string()` |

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
