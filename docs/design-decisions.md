# Design decisions

What was decided, what was rejected and why. Which binding is selected under an activation is
specified in [activation-semantics.md](activation-semantics.md); this file gives the decisions that
concern C++, and the limits of the port.

The reference is Gore, the Go port of distage (`docs/upstream-reference.md` has the revisions).
Where this library decides differently from Gore, the section says so.

## One description for the compiler and for the program

**A module is a value that a `constexpr` function builds.** The function is ordinary C++:

```cpp
constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(make<Repository>().tagged(Repo::prod).from<Postgres>(),
                  make<Repository>().tagged(Repo::dummy).from<InMemory>(),
                  make<Service>());
}
```

At run time the program calls it and plans from the result. In a `static_assert` the compiler calls
it and runs the same planner and the same verifier on the result. Nothing is described twice, and
there is no second, template-level implementation of resolution that could disagree with the first.

Rejected: encoding modules in types (a module as a template instantiation, bindings as template
arguments). It makes compile-time resolution natural, and it is how most compile-time dependency
injection libraries for C++ work. It also makes the activation a compile-time constant: the
configuration space is then verified by instantiating every assembly, and a program that selects
among assemblies at startup needs them all instantiated. Here the activation is a run-time value,
the space is verified by one walk of the solver, and a module can also be built from data that is
known only at run time.

**Everything except provisioning is `constexpr`.** A provider is described by data (keys of its
parameters, its result type, its name, its position) and carries a pointer to a function that
calls the constructor. The data is all that planning and verification read. The parts that must
run during constant evaluation therefore avoid what cannot: `std::map`, `std::unordered_map`,
`std::function`, `std::format`, `std::shared_ptr`. `detail/` has the replacements: a hash table,
a reference count that is atomic only at run time, and text helpers.

**What leaves constant evaluation is text and tables.** A value that owns heap memory cannot
outlive the evaluation that made it. `verify_static` therefore returns the verdict and the rendered
report (promoted to static storage with `std::define_static_string`), and `plan_static` returns the
plan as static tables of keys and binding ordinals, which `StaticPlan::thaw` joins with the module
at run time. A module of another shape is refused by a hash of what planning reads from every
binding.

**Addresses of static objects are not compared during constant evaluation.** With
`-fsanitize=undefined` GCC does not accept such comparisons as constant expressions, not even with
`nullptr`, for objects that the linker merges (`probes/static_addresses.cpp`). The identity of a
type is therefore a text during constant evaluation and an address at run time. The cost: two types
that print alike and are declared at the same line and column are one type to a `static_assert`.
Macros that declare several types on one line can produce that.

## Reflection

**Dependencies are read from declarations.** P2996 with P3096 gives the parameters of a function
and of a constructor; P3394 gives their annotations. A constructor needs no macro, no base class
and no registration:

```cpp
class Postgres : public Repository {
  public:
    Postgres(const Config& config, [[=dicxx::named("primary")]] const std::string& dsn);
};
```

**Which constructor.** The one annotated `[[=dicxx::inject]]`; without an annotation, the only
public constructor that is neither a copy nor a move constructor nor a template. A class with
several candidates and no annotation does not compile, and the message lists what to do. An
aggregate is initialised member by member, one component per data member, also when members have
default initialisers.

**Every parameter is a dependency.** A parameter with a default argument is still looked up: the
default cannot be used through a pointer to the function, and for a constructor using it would make
the meaning of a binding depend on what else the module binds.

**Names from inside or from outside.** `[[=dicxx::named("x")]]` on a parameter or a data member
names the component it receives. Code that must not include the library is named on the binding:
`annotate_arg(0, "x")`, or `annotate_type<std::string>("x")`, which refuses a type that occurs more
than once among the parameters. `examples/shop/shop.hpp` does not include the library.

**A pointer to a function is not a declaration.** `functoid(&f)` knows the types of the parameters
and nothing else. `functoid<&f>()` and `make<T>().from<&f>()` take the function as a constant, read
its declaration, and render it by its name in plans and reports.

**Member functions and generic closures are refused.** A provider is called without an object, and
a call operator template has no parameters to read. Both fail to compile with a message.

## Components and ownership

**The locator owns the components; parameters say how they are accessed.** `T&`, `const T&`, `T*`
and `const T*` all mean the component of key `T`; `T` means a copy. There is one key for a type
however it is accessed. Gore distinguishes `T` and `*T` as different keys, because in Go they are
different things to bind; in C++ the difference between a reference and a pointer is one of
notation.

Rejected: `std::shared_ptr<T>` as the form of every component. It moves the question of lifetime
to run time, costs an allocation and a count per component, and lets a component outlive the
locator that is supposed to end it. A component that an application wants to share by
`std::shared_ptr` can be bound as a component of that type.

**Components are constructed in place.** A provider that returns a value constructs it in storage
of the locator, through guaranteed copy elision. A type that can be neither copied nor moved can
therefore be a component, and every component has one address for its whole life.

**Reverse order of construction.** A locator destroys its components in the reverse order of their
construction: when it is closed, when it is destroyed, and when provisioning fails halfway. A
component may therefore use its dependencies in its destructor.

**RAII first, release functions second.** A class that releases in its destructor needs nothing
from the library; that is the counterpart of Gore's `FromResource` and of distage's `Lifecycle`.
`dicxx::Resource<T>` and `from_resource(acquire, release)` exist for handles of C libraries and for
registrations elsewhere.

**The binding adapts the result to the key.** `make<Repository>().from<Postgres>()` constructs a
`Postgres` and registers the address of its `Repository` subobject. The conversion is a pointer
conversion in generated code, applied to the object that was constructed, so it is correct under
multiple and virtual inheritance, where the two addresses differ. What does not convert does not
compile; Gore has to check the same thing when the binding is built.

**`T&&` parameters are refused.** A component is shared by everything that depends on it; moving
from it would leave the others with a husk.

## Definitions

**What C++ can check is a compile error; the rest is collected.** A constructor of the wrong shape,
a result that does not fit its key and a parameter that cannot receive a component do not compile.
Mistakes that depend on values are collected as in Gore: a faulty definition is a binding with
defects and the position of its definition, and `Module::validate`, `plan` and `verify` report all
of them at once.

**A binding is identified by its definition.** Two definitions that look alike are two bindings;
one definition that reaches a module along several ways is one. As in Gore, and for the same
reason: two closures cannot be compared.

**Axes are enumerations.** `enum class Repo { prod, dummy };` declares an axis and its choices; an
enumerator is a choice. The list of choices is closed and known to the verifier, the choices of one
axis cannot be taken for those of another, and a misspelt choice does not compile. The name of an
axis is the identifier of the enumeration, or its `[[=dicxx::named("...")]]`. Two enumerations with
one axis name are a definition error.

**Overrides are by key**, as in Gore and upstream: `overridden_by` replaces every binding of a key,
whatever its tags; elements and modifications accumulate.

## Errors

**Errors are values.** Planning returns `std::expected<Plan, PlanningError>`, provisioning
`std::expected<Locator, ProvisioningError>`. A provider may return `std::expected<T, E>`; its error
is a failure of provisioning.

**An exception of a constructor is an error of `produce`.** By the time it is returned, everything
constructed so far has been destroyed. An exception of the function given to `run` or to
`Subcontext::run` is not converted: that function is the application. The components are destroyed
and the exception goes on.

**`Locator::get` throws.** Asking a locator for a key it does not have is a mistake of the program,
not a condition to handle; `find` returns a null pointer for those who want to ask.

## Planning and verification

**The solver is Gore's, transcribed.** `dicxx::solver` follows `internal/solver` of Gore function by
function: the same intermediate representation on integers, the same order of visits, the same
reports. It is the one place where the semantics live, and it is `constexpr`. Recorded answers of
Gore and of Scala distage are replayed against it (`activation-semantics.md`, "Conformance").

**The recursion of the reference is iterative here.** Constant evaluation has a depth limit
(`-fconstexpr-depth`), and a long chain of dependencies would hit it. The walks use explicit
stacks.

**An unbound key is a planning error**, unless a parent locator has it or the caller declares it
provided. **Cycles are errors.** Both as in Gore.

**Exact verification, with a budget.** The verdict is that of planning under every permitted
complete activation, found without enumerating them. A module on which the number of partial
activations explodes exhausts the budget and gives an incomplete report, which is not a success.
During constant evaluation the compiler's own limits (`-fconstexpr-ops-limit`,
`-fconstexpr-loop-limit`) apply as well.

## Subcontexts and factories

**A subcontext is a scope of the same plan**, as in Gore: its module is compiled into the same
problem, a key it does not bind falls back to the enclosing module, and verification covers it
without special cases. A run constructs its components in a locator of its own and destroys them
when the function returns.

**Assisted injection is a `std::function`.** `factory<Letter(std::string)>(&write)` is the functoid
of a `std::function<Letter(std::string)>`. The parameters of the signature come from the caller;
the other parameters of the constructor are dependencies of the factory, resolved once. Parameters
are matched by type, or by `dicxx::assisted_at<...>` when a type repeats. What a factory makes
belongs to its caller.

## Not ported

From Gore: roles, the command-line parser and the launcher; `Annotated` values on bindings; the
context of a provisioning call, cleanup timeouts and cancellation between steps.

From Scala distage, as in Gore: weak references in sets, auto-sets, `Roots.Everything`, locator
privacy, integration checks, by-name parameters, automatic implementations of interfaces, effect
types, configuration binding, plugins and the testkit. Cycle proxies will not be ported.

## Known limits

- One compiler: GCC 16.2 with `-std=c++26 -freflection`. No other compiler was tried.
- Compile time. A translation unit that includes the library costs about 2 s more than one that
  includes the same standard headers; the shop example, whose eight assemblies are verified in a
  `static_assert`, compiles its module header in about 5 s. Single measurements on one machine.
- Type identity during constant evaluation is a text (see above).
- The same type in two shared libraries built with hidden visibility may get two identities at run
  time. This was not tried.
- Provisioning is sequential.
- The arena of a locator does not return memory before the locator ends.
- Verification can need a number of partial activations that is exponential in the number of axes
  on adversarial modules; the budget makes that visible and does not solve it.
