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
at run time. A module of another shape is refused: the plan keeps what planning reads from every
binding, as numbers, names and types, and the types are compared as types. What planning does not
read is no part of the shape: what the providers do, and where a definition stands in its file. So
a plan made by the compiler is the plan of every module with these bindings, also one that tests
build with other providers.

**Addresses of static objects are not compared during constant evaluation.** With
`-fsanitize=undefined` GCC does not accept such comparisons as constant expressions, not even with
`nullptr`, for objects that the linker merges (`probes/static_addresses.cpp`). The identity of a
type is therefore an address at run time, and during constant evaluation it is decided by the
language itself: every type has a function that throws a tag of the type, and a type recognises
its own tag by catching it (exceptions during constant evaluation, P3068). Both are exact.

Rejected, after a review found what it costs: an identity text, made of the printed name of the
type and the positions of the declarations in it. Two types can print alike without any position
to tell them apart (`template <class T, class Tag = decltype([] {})> struct Strong`, used twice),
and a `static_assert` then passed a module that lacked a binding. And the position of a class is
another one in a translation unit that sees only its forward declaration, so two units computed
two descriptions of one type, which is a violation of the one-definition rule with visible
consequences. A descriptor now holds the printed name, a hash of it, and two functions. The
functions and the address of the descriptor are the same in every unit. The name is not: GCC
prints a specialisation the way a unit first wrote it, with or without an argument that has a
default, and each unit may have its own text folded into its code. The check of the first
correction found exactly that, with a component that one unit made and another did not find. So
nothing but messages depends on the name in a running program: the hash of a type is made of the
address of its descriptor there, and of the name only during constant evaluation, which happens
within one unit. The price is that the library needs exceptions: it cannot be built with
`-fno-exceptions`, which it could not before either, because provisioning catches what
constructors throw.

Rejected: the address during constant evaluation where the compiler accepts it, and the text
otherwise. A program would then mean one thing in an ordinary build and another under the
sanitizer that is supposed to check it.

**The cost of constant evaluation is designed for.** GCC counts every operation of a constant
evaluation, also inside `std::string` and `std::vector`, and stops at a limit. A definition passes
through several values on its way into a module; they share their texts and lists instead of
copying them: a provider is a counted reference to its description, the name of a key is a shared
text and holds nothing when it is empty. That took the cost of a binding from about 150,000 counted
operations to about 50,000 ([compiler-support.md](compiler-support.md) has the measurements and
what they mean for the size of a module).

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

**A member function is refused, and a generic closure needs its signature.** A provider is called
without an object. A call operator template has no parameters to read:
`functoid<long(const Config&, int)>(callable)` declares them. The same form selects one of several
call operators, and `constructor_with<T, Ps...>()` names a constructor by its parameter types when
the rule does not choose one. [reflection.md](reflection.md) has the cases.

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

An enumerator converts to its choice, so that `tagged(Repo::prod)` reads as it should;
`dicxx::Axis<Repo>` gives the explicit spelling `repo.is(Repo::prod)` for code that prefers it, and
both are the same choice. Not every enumerator has to be a choice: `[[=dicxx::no_choice]]` keeps a
counter or a sentinel out of the axis, and out of what is verified. A value that is no enumerator,
and an enumerator that is no choice, are definition errors where they are used. Two enumerators
with one value that are both choices make the enumeration unusable as an axis (a compile error):
what is printed and read by name would be ambiguous. An alias is written by keeping its name out:
`last [[=dicxx::no_choice]] = high` is the value of the choice `high` under another identifier,
and using it means `high`, because a choice is a value of the enumeration.

`parse_activation<Repo, World>(text)` reads `"repo:prod, world:mock"`, the form in which
activations are printed: the activation of a program comes from its command line or its
environment, and the names of axes and choices are the stable, external ones.

Rejected: predicates as conditions. A condition that is a function cannot be enumerated, so the
space could not be verified.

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

**Exact verification, with budgets.** The verdict is that of planning under every permitted
complete activation, found without enumerating them. A module on which the number of partial
activations explodes exhausts the budget and gives an incomplete report, which is not a success;
the search for an activation that the exclusions permit has a budget of its own. During constant
evaluation the compiler's own limit (`-fconstexpr-ops-limit`) applies as well, and exceeding it
stops the compilation.

**Nothing left to verify is not a success.** Exclusions that forbid every activation make the
report vacuous, and `ok()` false. Gore passes such a verification; this is one of the three places
where the port differs from it ([activation-semantics.md](activation-semantics.md), "Differences
from Gore").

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

From Gore: `Annotated` values on bindings; the context of a provisioning call, cleanup timeouts
and cancellation between steps. Roles, the command-line parser and the launcher are ported
(`dicxx/roles/roles.hpp`, `dicxx/cli/cli.hpp`, [roles.md](roles.md)); without annotations on
bindings a role is declared beside the module, not on a binding.

Not written: execution specialised for a static plan. `plan_static` computes a plan inside the
compiler, and at run time it is joined with the module and executed by the ordinary executor, with
its table of components and its indirect calls. Generating the construction code of one plan as
one function would remove both; nothing in the design prevents it, and nothing was measured that
would show what it gains.

From Scala distage, as in Gore: weak references in sets, auto-sets, `Roots.Everything`, locator
privacy, integration checks, by-name parameters, automatic implementations of interfaces, effect
types, configuration binding, plugins and the testkit. Cycle proxies will not be ported.

## Known limits

- One compiler: GCC 16.2 with `-std=c++26 -freflection`. The solver alone also compiles as C++23
  with GCC 13.3. [compiler-support.md](compiler-support.md) has the matrix.
- Compile time. Including the library costs about 1.2 s per translation unit beyond the standard
  headers it needs. Verifying a module in a `static_assert` costs constant evaluation: about
  130,000 counted operations per component of a simple module, which under GCC's default limit
  bounds a module at some 240 components per `static_assert`.
- Type identity during constant evaluation is a text (see above).
- The same type in two shared libraries built with hidden visibility may get two identities at run
  time. This was not tried; identity across shared libraries is not a goal.
- Provisioning is sequential.
- The memory of a locator is returned when the locator is destroyed, not when it is closed.
- Verification can need a number of partial activations that is exponential in the number of axes
  on adversarial modules; the budget makes that visible and does not solve it. Measured: axes side
  by side cost 3n + 1 pairs of a key and a partial activation for n axes, 73 pairs for 24 axes and
  16,777,216 activations; axes in a chain, where both bindings of a key need the next key under
  their own choice, cost 3 * 2^n - 2, and 16 of them took 2.5 s, twice as long as planning under
  every activation. Gore's verifier reads the same (`benchmarks/README.md`).
- The library costs time where hand-written wiring costs none. Per component, measured on one
  machine: about 0.4 to 1.2 us to build the module, 0.9 us to plan, 0.12 to 0.25 us to produce;
  constructing the same component by hand takes 1 to 3 ns. An assembly of 100 components takes
  0.18 ms when it is planned as the program starts, and 0.10 ms with a plan made by the compiler.
  This is paid once per assembly, not per use: a component is reached through a reference, and a
  call through a functoid costs about 2 ns.
- Lifetimes that the library cannot check are listed in [ownership.md](ownership.md).
