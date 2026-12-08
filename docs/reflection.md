# The reflection frontend

What the library reads from the declarations of an application with C++26 static reflection, what
it generates from what it read, and where reflection ends and an explicit form takes over.
[compiler-support.md](compiler-support.md) lists the language facilities and their state in the
compiler; the probes in `probes/` exercise each of them alone.

A compiler without static reflection gets a second frontend, which reads less and has the
application say the rest. The last part of this file, "Without static reflection", is about it.

## What is read

| From | With | What |
| --- | --- | --- |
| a function, `functoid<&f>()` or `functoid<^^f>()` | P2996, P3096 | the types of its parameters, its return type, its qualified name |
| the parameters of that function | P3394 | `[[=dicxx::named("...")]]`: the name of the component a parameter receives |
| a closure or a function object, `functoid(callable)` | P2996, P3096 | its one call operator: parameters, annotations, return type |
| a class, `constructor<T>()` or `make<T>()` | P2996 | its constructors; which of them carries `[[=dicxx::inject]]`; whether it is an aggregate or abstract |
| the chosen constructor | P3096, P3394 | the types and the names of its parameters |
| an aggregate | P2996, P3394 | its data members in declaration order, and their `dicxx::named` |
| an enumeration used as an axis | P2996, P3394 | its enumerators, their values and identifiers, `dicxx::named` on the enumeration and on enumerators, `dicxx::no_choice`, the position of its declaration |
| every type | P2996 | its printed name and the position of its declaration, for the identity of types during constant evaluation |
| the error of a `std::expected` result | P2996 | the enumerator of an enumeration, to describe a failure |

Reflection is used to extract metadata, once, during constant evaluation. Nothing of type
`std::meta::info` exists in the running program: a parameter becomes a `Key` (a type identity and
a name), a function becomes a `Provider` (a list of such keys, a result type, a name, a position
and a pointer to generated code), an enumeration becomes a table of names. Those are ordinary
values, and they are what planning and verification read.

## What is generated

For every provider one function is generated, by ordinary templates, from the list of parameter
types that reflection produced (`std::meta::substitute` into a type list, then a pack expansion):

```cpp
// in essence, for a constructor Postgres(const Config&, Logger&):
::new (storage) Postgres(*static_cast<const Config*>(arguments[0]), *static_cast<Logger*>(arguments[1]));
```

The call is direct. There is no interpretation of signatures at run time, no arity-specific family
of adapters, and no intermediate object: the result is constructed in its final place.

Arguments are evaluated in a pack expansion inside a call, so their order is unspecified, as for
any call in C++. It hardly matters: every argument is a conversion of an address that the plan
already holds, and the components themselves were constructed by earlier steps, in the order of
the plan. Only the copies that parameters taken by value ask for are made at that point, in an
unspecified order.

## Which constructor

`constructor<T>()`, and `make<T>()` without an implementation, choose by this rule:

1. the constructor annotated `[[=dicxx::inject]]`; two annotated constructors do not compile;
2. else, for an aggregate, no constructor: one component per data member, in declaration order,
   also when members have default initialisers; an aggregate with base classes does not compile;
3. else the only constructor that is public, not deleted, neither a copy nor a move constructor,
   and not a template;
4. else the class does not compile as a component, and the message says what to do: no public
   constructor, several candidates, an abstract class, not a class.

**The generated call and the chosen constructor.** A reflection of a constructor cannot be called
or turned into a pointer. The library therefore writes the expression `T(a1, ..., an)`, where each
argument has exactly the type and value category of the corresponding parameter of the chosen
constructor, and C++ resolves the overload again. That reaches the chosen constructor: it is
viable with identity conversions on every argument, so another constructor can only be as good,
never better, and "as good" is an ambiguity that stops the compilation. The one case where that
happens: the chosen constructor takes a component by value and another takes the same component
by reference. `tests/functoid/explicit_signature_test.cpp` holds the choice among constructors of
one arity, and a compile-failure test holds the ambiguity. The library never constructs with a
constructor other than the one the rule names.

**Explicitly.** When the rule does not fit, the constructor is named by its parameter types, or a
function is given:

```cpp
make<Server>().from(constructor_with<Server, const Config&, Logger&>())   // Server(const Config&, Logger&)
make<Server>().from<&make_server>()                                       // a factory function
make<Server>().from([](const Config& c) { return Server(c, 8080); })      // a closure
```

`constructor_with` reads the parameter names of the constructor that is declared with exactly
those types; if there is none, the call still goes where overload resolution sends it, without
names. "Exactly" is meant as in the type of a function: a parameter declared `const int` is one of
type `int`; a reference is part of the type.

A definition by the class's own constructor takes the same refinements as any other:
`make<Postgres>().aliased<Repository>()`, `make<T>().annotate_arg(...)`,
`make<T>().add_dependency<U>()`.

`tests/core/docs_examples_test.cpp` compiles and runs what this file and
[ownership.md](ownership.md) show.

## Names of dependencies

A name tells apart several components of one type. It is never taken from the identifier of a
parameter: renaming a parameter must not change the wiring.

```cpp
Replication(Database& primary, [[=dicxx::named("replica")]] Database& replica);   // on the declaration

make<Replication>().annotate_arg(1, "replica")                                    // from outside, by position
make<Summary>().annotate_type<std::string>("title")                               // from outside, by type
```

`annotate_type` refuses a type that occurs more than once among the parameters; that is a
definition error with the position of the binding, not a guess. `annotate_all<T>("name")` is the
explicit request to name every unnamed parameter of the type. A class that is annotated from
outside does not include the library: `examples/shop/shop.hpp` does not.

## Where reflection ends

| Case | What happens | What to write |
| --- | --- | --- |
| a pointer to a function as a value, `functoid(&f)` | the types of the parameters are known, no names: a pointer is not a declaration | `functoid<&f>()`, which reads the declaration |
| an overloaded function | a name alone does not select one | a cast: `functoid<static_cast<int (*)(int)>(&f)>()` |
| a generic lambda, a function object with several call operators | does not compile: there are no parameters to read | `functoid<R(Ps...)>(callable)`, the signature declared |
| a member function | does not compile: a provider is called without an object | a closure that calls it |
| a closure whose call operator is not `const` (`mutable`) | does not compile: a provider may run many times, from several threads | a `const` call operator |
| a parameter with a default argument | it is a dependency like any other; the default is not used | bind the component, or wrap the call in a closure |
| a constructor template | not a candidate for the rule above | `constructor_with`, or a function |
| a class with a private or protected constructor only | does not compile | a factory function that is a friend, bound with `from<&f>()` |

## Without static reflection

Clang 23 has no static reflection, and GCC 16 can be told to do without (`DICXX_NO_REFLECTION`).
`dicxx/detail/config.hpp` chooses the frontend, and only the frontend differs: keys, providers,
modules, planning, verification and provisioning are the same code for both. What follows is how
the second frontend reads a declaration, and what it cannot read. [api.md](api.md), "One source for
both frontends", says what an application writes so that both frontends read the same.

No compiler gets this frontend by an oversight. GCC 16 has reflection only with `-freflection`,
and it accepts an annotation without the flag, looks at its expression and keeps nothing of it
(`probes/annotation_without_reflection.cpp`): an application that names a component with
`[[=dicxx::named("replica")]]` would compile and be wired without the name. So the library stops
with an `#error` when such a compiler was not given the flag, unless `DICXX_NO_REFLECTION` asks for
this frontend; and in this frontend `dicxx::named`, `dicxx::inject` and `dicxx::no_choice` are
deleted functions, so that an annotation that names one does not compile, and the message says
what to write instead (the tests `frontend.choice.*`). Clang 23 calls an annotation a syntax
error.

### What is read, and how

| From | How | What |
| --- | --- | --- |
| a function, `functoid<&f>()` | the type of the pointer, by template argument deduction; the name from what the compiler prints for the pointer | the types of its parameters, its return type, its qualified name. No names of parameters; `functoid<^^f>()` does not exist |
| a closure or a function object, `functoid(callable)` | the type of `&T::operator()`, which is an expression only when the class has one call operator that is no template | parameters, return type, and whether it is called on a const object |
| an aggregate | a structured binding that introduces a pack (P1061), `auto& [... members] = object;` | the types of its data members in declaration order. Whether it has a base class is asked first, by initialising it with what converts to a base class and to nothing else: a binding reads the data members of a base class as those of a class that has none of its own, and refuses a class whose base class and which itself have some (`readers_test.cpp`, `WithBaseAndNoMember` and `WithMembersInBoth`) |
| a class with the member alias `dicxx_inject` | the function type that the alias names | the parameter types of the constructor to use, and the names of the components |
| any other class | not at all. Where `DICXX_CONSTRUCTOR_DETECTION` asks for it: constructing the class from arguments that convert to anything, see below | nothing: the class is no component by its type alone, and its binding says how it is made. With the macro, the parameter types of its one constructor |
| an enumeration used as an axis | what the compiler prints for every value from -128 to 127 as a template argument | its enumerators: values and identifiers |
| every type | `__PRETTY_FUNCTION__` of a function template that has the type as its argument | its printed name |

`tests/functoid/readers_test.cpp` and `tests/core/enumerators_test.cpp` hold every row, and every
limit below. They are compiled with `DICXX_NO_REFLECTION` by every compiler, so GCC and Clang both
run them, and with `DICXX_CONSTRUCTOR_DETECTION`, as the suite is: what the macro switches on is
the subject of most of `readers_test.cpp`. `probes/constructor_parameters.cpp` and
`probes/declaration_readers.cpp` show the techniques without the library.

### Which constructor

1. what the class declares with the member alias `dicxx_inject`: a function type with the
   parameter types of the constructor to use, and for an aggregate the types of its data members;
2. else, for an aggregate, one component per data member, in declaration order; an aggregate with
   base classes does not compile;
3. else the class does not compile as a component. No constructor is read that its class does not
   declare, and the message names the ways out in this order: `dicxx_inject`,
   `constructor_with<T, Ps...>()`, a function, and last `DICXX_CONSTRUCTOR_DETECTION`, which lets
   the library look for the constructor.

`functoid.readers.misuse.constructor_not_declared` has the whole message. A definition of a module
that needs the constructor gets the same one: `core.detection.not_asked_for.cached` is a
`make<T>()`, and `core.detection.not_asked_for.audited` a `from<T>()`.

What a class with a constructor writes is two lines, the alias and the constructor
(`tests/core/doc/portable_constructor.inc`, which `tests/core/portable_test.cpp` compiles):

```cpp
struct Postgres {
    using dicxx_inject = void(const Config&, Logger&);
    Postgres(const Config& config, Logger& log);
};
```

A class that takes no component and is no aggregate, for instance because it has a virtual
function, writes `using dicxx_inject = void();`. The alias is an ordinary member of the class: a
class that declares it need not include the library (`tests/core/detection_fixtures.hpp` has such
a class, `CachedAndDeclared`, and includes no header of the library). A name is said in the alias
as well:

```cpp
struct Server {
    using dicxx_inject = void(const Config&, dicxx::NamedParameter<Logger&, "audit">);

    Server(const Config& config, Logger& audit);
    explicit Server(int port);
};
```

The alias is read by both frontends and comes before everything else, also before
`[[=dicxx::inject]]`. `dicxx::NamedParameter<P, "name">` stands for a parameter of type `P` that
receives the component of that name: what `[[=dicxx::named("name")]]` says on the parameter itself.
With reflection a public constructor must be declared with exactly the parameter types of the
alias. Without it the class must be constructible from them, which is less: a default argument may
be left out of the alias, and a constructor that the class inherits counts. An alias that both
frontends accept therefore has every parameter of a constructor that the class declares itself
(`tests/functoid/injection_test.cpp`).

A class that cannot be changed declares nothing, and its binding says how it is made:
`constructor_with<T, Ps...>()` with the parameter types of the call, a function, a closure, a
value. `tests/core/without_detection_test.cpp` is an application that is written in these forms,
from its definition to the running components: the alias without and with a name, aggregates,
`constructor_with`, a function, a closure, a factory, a subcontext, and `verify_static` and
`plan_static` over the module. It is built without `DICXX_CONSTRUCTOR_DETECTION` under every
preset, and so is the application that [api.md](api.md) shows (`tests/core/portable_test.cpp`).

### The detection

`DICXX_CONSTRUCTOR_DETECTION` switches on a search for the constructor of a class that declares
none, which this file calls the detection. The macro is defined before the first header of the
library in every translation unit of a program, as `DICXX_NO_REFLECTION` must be; the CMake option
of the same name defines it on the target `dicxx::dicxx`. With static reflection it changes
nothing. Where it is defined, the third step of the rule above is these two:

3. else the one constructor that is found by trying: the class can be constructed from exactly one
   number of arguments between 0 and `DICXX_CONSTRUCTOR_PARAMETERS_MAX` (16) that each convert to
   a parameter, and from no number with an argument that is taken as it is, by a constructor
   template that takes any type or through an ellipsis;
4. else the class does not compile as a component, and the message names the forms that say what
   was not read: `dicxx_inject`, `constructor_with<T, Ps...>()`, a function.

The detection is asked for, and is not what a user gets, for one reason. It learns how many
converted arguments make a class, and not which declaration takes them. For a class with one
public constructor and no other way to be made, the two are the same: the detection reads that
constructor, or it refuses the class and says so. For some classes they are not the same: both
frontends then compile the class and construct it by different constructors, and neither says
anything. A library that wires an application must not wire it in another way than its user wrote.
Whoever defines the macro has the convenience, and needs to have read "What the detection cannot
see" below.

The tests of the library are built with the macro, but for those of the default that this file
names: their classes are those of the frontend with reflection and say nothing about their
constructors, and they are what tests the detection (`cmake/DicxxTesting.cmake`).

### How a constructor is found

With the detection, an argument that converts to a reference to anything fits every parameter:

```cpp
template <class T> struct AnyArgument {
    template <class U> operator U&() && noexcept;    // fits "const Config&" with U = const Config, "Logger&" with U = Logger
    template <class U> operator U&&() && noexcept;   // fits "Text&&"
};
```

`T(AnyArgument<T>{}, AnyArgument<T>{})` is then a valid expression exactly when `T` has a
constructor of two parameters, and the conversion that the compiler chooses for an argument is the
type of the parameter. To learn which it chose, the conversion functions have an exception
specification that the compiler evaluates for a function that overload resolution selected, and
evaluating it instantiates a class template that defines a friend function whose return type is
the type converted to. The reader then asks for the return type of that function. The technique
is known as friend injection (see "Friend injection" below).

Two things keep the reader from taking something else for a parameter:

- The conversion functions are private, and the one piece of code that constructs the class with
  such arguments is their friend (`ConstructorProbe`). An argument therefore converts where it
  initialises a parameter of the constructor that is called, and nowhere else. A constructor
  template whose constraint asks what its argument converts to, `template
  <std::convertible_to<int> N> Timeout(N&&)` beside `Timeout(Config&)`, would otherwise accept the
  argument, because it converts to anything, and be chosen before the constructor; so would the
  constructor templates of `std::optional` and `std::variant` when a parameter of such a type is
  taken by value. With private conversions no constraint, type trait or default template argument
  is met by converting the argument: the constructor is read, as reflection reads it
  (`a_constructor_is_read_beside_a_template_that_asks_what_its_argument_converts_to`), and a class
  with such a template alone has no constructor to read.
- A note is only a candidate. A compiler may evaluate the exception specification of a conversion
  that a constraint tried before it finds the conversion inaccessible there; Clang 23 does and
  GCC 16.2 does not (`probes/conversion_access.cpp`). So the reader asks, for every type that was
  noted for an argument, whether the class can still be constructed when that one conversion is
  deleted. The conversion without which it cannot is the one into the parameter. When the class
  can do without every one of them, the constructor takes the argument as it is: a constructor
  template or an ellipsis, which has no parameter to read.

### What the detection cannot see

The detection does not read declarations. It learns from how many arguments that convert to
anything a class can be constructed, and what each of them was converted to. For a class with one
public constructor and no other way to be made, that is the constructor: the detection reads it as
static reflection does (`tests/core/detection_test.cpp`,
`a_class_with_one_constructor_is_read_alike_by_static_reflection_and_by_the_detection`), or cannot
see it and refuses the class, for one of the reasons in the table at the end of this section. It
is otherwise for a class that has both of these:

- a constructor that static reflection reads and that cannot be called with the arguments of the
  detection;
- another way to be made from such arguments, which static reflection does not count as a
  constructor of the class.

The detection finds the other way, takes it for the constructor, and reports nothing. This is such
a class (`tests/core/doc/unseen_constructor.inc`):

```cpp
struct Cached : Repository {             // Repository(const Config&, Logger&)
    using Repository::Repository;
    explicit Cached(const Config&);
    explicit Cached(Config&&) = delete;
};
```

Static reflection constructs it by `Cached(const Config&)`: a deleted constructor and an inherited
one are no candidates of its rule. The detection constructs it by the inherited constructor, from a
`Config` and a `Logger`. Its argument converts to `const Config&` and to `Config&&` alike, so the
call with one argument is ambiguous and counts for nothing, and two arguments are the one number
that is left. Both frontends compile the program. The plan of the one says `Cached(Config)`, the
plan of the other `Cached(Config, Logger)`, and the component is made by another constructor
(`a_constructor_that_is_ambiguous_with_a_deleted_overload_beside_an_inherited_one`).

A review looked for such classes, and these are the kinds that it found. Each is a class of
`tests/core/detection_fixtures.hpp`, and `tests/core/detection_test.cpp` holds each to what the two
frontends do with it: the call that a plan shows, and the constructor that runs.

| Class | The constructor that the detection cannot see | Static reflection | The detection |
| --- | --- | --- | --- |
| `Cached` | `Cached(const Config&)`: the call is ambiguous with the deleted `Cached(Config&&)` | `Cached(Config)` | `Cached(Config, Logger)`, the inherited constructor |
| `BesideAPrivateOverload`, `BesideAProtectedOverload` | one beside an overload with as many parameters that is private, or protected: the compiler chooses among the overloads before it asks which of them may be called, and the call is ambiguous | the public constructor, `(Config)` | `(Config, Logger)`, the inherited constructor |
| `Audited` | `Audited(const Config&, Logger&, std::any)`: a parameter taken by value whose type has a constructor template that takes any argument | `Audited(Config, Logger, std::any)` | `Audited(Config, Logger)`, the inherited constructor: the `std::any` is not asked for |
| `BehindADeletedTemplate` | one behind a deleted constructor template that takes any argument, which is chosen before it | `(Config)` | `(Config, Logger)`, the inherited constructor |
| `WithSeventeenParameters` | one with more parameters than `DICXX_CONSTRUCTOR_PARAMETERS_MAX` | all seventeen | `(Config, Logger)`, the inherited constructor |
| `Cache` | `Cache(std::any)` | `Cache(std::any)` | `Cache(Config, Logger)`: a constructor template of which no parameter is deduced, so that every argument converts as for a constructor |
| `BesideAnEmptyPack` | `BesideAnEmptyPack(std::any)` | `(std::any)` | `()`: a constructor template with a pack of lvalue references, which takes no argument of the detection |
| `TwoOfWhichOneIsSeen` | `(Config&, std::any)`, beside `(Config&)` | refuses the class: several constructors | `(Config)` |
| `OnlyATemplate` | none: the class has a constructor template alone, of which no parameter is deduced | refuses the class: no constructor that is no template | `(Config)`, the template |

In the first seven rows both frontends compile the class and construct it by different
constructors. In the last two the detection reads a class that static reflection refuses: a
program that was written with the detection need not compile with static reflection. No further
condition of the detection closes the kind, because of what the detection learns: a number of
arguments, and no declaration.

Without the macro none of these classes is a component by its type alone. Each is refused with the
message of step 3 (`test_core_detection_not_asked_for`, which is `detection_test.cpp` built
without the macro, and `core.detection.not_asked_for.*` for the words). A class that declares the
constructor is made by it in every frontend (`CachedAndDeclared`,
`a_class_that_declares_its_constructor_is_made_by_it`), and so is a class whose binding names the
parameter types (`a_binding_that_names_the_parameter_types_makes_the_class_by_that_constructor`).

The limits of the detection one at a time, each with what happens to a class that has that one
alone:

| Declaration | Read as | Test |
| --- | --- | --- |
| a parameter taken by value, `Service(Config config)` | `Config&`: the conversion that is chosen is the one to an lvalue. The component is the same and it is copied all the same, by the constructor | `a_parameter_taken_by_value_is_read_as_a_reference_and_receives_a_copy` |
| a parameter taken by value whose type cannot be copied | no constructor is found; with reflection the library says that the type cannot be copied | `functoid.readers.misuse.value_that_cannot_be_copied` |
| a reference to a pointer that is not const, `Session(Handle& handle)` with `Handle` a pointer | the same conversion as the pointer by value, which is another dependency: the component that the pointer points to, and not the component that is the pointer. The class cannot be constructed from what was read, which is seen: no constructor is found. A reference to a const pointer, `Handle const&`, is read as it is | `a_reference_to_a_pointer_is_the_component_that_is_the_pointer`; `test_core_no_reflection_test`, `a_handle_that_is_taken_by_reference_is_the_component_that_is_the_pointer` |
| a parameter taken by value whose type has a constructor template that takes any argument (`std::any`) | no constructor is found: the argument becomes the parameter in two ways, by its own conversion and by that template. A `std::optional`, a `std::variant` and a `std::tuple` are read like any other value: their templates ask what the argument converts to | `readers_test.cpp`, `AnyByValue`, `ByOptionalAndVariant` and `ByTuple` |
| two constructors with the same number of parameters | no constructor is found: the construction is ambiguous | `functoid.readers.misuse.same_number_of_parameters` |
| two constructors with different numbers of parameters, or one with a default argument | "several constructors": the two cases are not told apart | `functoid.readers.misuse.default_argument` |
| a private or protected constructor | not seen | `functoid.readers.misuse.private_constructor` |
| a constructor template that takes an argument of any type, `T&&` or `const T&` | it has no parameters to read, and no constructor is read beside it: the class is refused where reflection leaves the template aside and reads the constructor. The template is chosen before a constructor with as many parameters; and with a pack that is empty or a default argument it takes fewer arguments too, and is then not told from a constructor, so a constructor with another number of parameters is not read either. A template whose constraint asks what its argument converts to is left aside, as reflection leaves it aside; one that takes `T&` is not seen | `functoid.readers.misuse.constructor_template`, `functoid.readers.misuse.template_beside_a_constructor`, `functoid.readers.misuse.pack_beside_a_constructor`; `readers_test.cpp`, `TemplateBesideAConstructor`, `PackAfterAParameter`, `DefaultedTemplateBesideAConstructor`, `BesideConvertibleToInt` and `OnlyAConvertibleTemplate` |
| a constructor with an ellipsis, `Service(Config&, ...)` | refused like a template that takes any argument: the ellipsis takes an argument as it is. Reflection reads the parameters before the ellipsis. Beside a second constructor reflection says "several constructors", and so does GCC here, which counts two numbers of arguments first; Clang 23 gives the refusal of the ellipsis | `readers_test.cpp`, `WithAnEllipsis` and `OverloadedOnAnEllipsis`; `functoid.readers.misuse.overloaded_on_an_ellipsis` |
| more than 16 parameters | not tried | `readers_test.cpp`, `Seventeen` |
| a constructor that the class inherits; a constructor template with a pack of lvalue references, `Ts&...`, which is empty and takes no argument of the reader | found, where reflection finds none | `readers_test.cpp`, `Inheriting`, `PackOfReferences` |

A class of these rows compiles in both frontends once it declares with `dicxx_inject` a public
constructor that it declares itself and that is no template, with one exception: a parameter that
is taken by value and whose type cannot be copied can receive no component, and the class stays
refused by both frontends, with the alias as without it
(`functoid.misuse.inject_a_value_that_cannot_be_copied`). The alias makes no constructor either: a
private one stays refused by both frontends (`functoid.misuse.inject_a_private_constructor`), and
one that is inherited, or a constructor template, is accepted without reflection only, where the
class must just be constructible from the declared types (`tests/functoid/injection_test.cpp`,
`DeclaresAnInheritedOne` and `DeclaresATemplate`).

### Friend injection

The reader defines a friend function in one instantiation of a template and looks for it from
another place. The committee has an open issue against such code, Core issue 2118, "Stateful
metaprogramming via friend injection" (opened by Richard Smith on 27 April 2015;
<https://cplusplus.github.io/CWG/issues/2118.html>, read on 8 December 2026 in revision 121b of the
issues list): "Defining a friend function in a template, then referencing that function later
provides a means of capturing and retrieving metaprogramming state. This technique is arcane and
should be made ill-formed." The notes of the meeting of May 2015 say: "CWG agreed that such
techniques should be ill-formed, although the mechanism for prohibiting them is as yet
undetermined." The issue is still open, and Clang 23 and GCC 16 both accept the code.

What follows from that for the library:

- Only the detection depends on it. Functions, closures, aggregates, enumerations and everything
  that `dicxx_inject` says are read without it.
- So the default does not depend on it. In a program that does not define
  `DICXX_CONSTRUCTOR_DETECTION` the reader is instantiated for no class:
  `detail/construction_classic.hpp` names it under the macro alone. Builds without the macro are
  part of the tests (`test_core_without_detection_test`, `test_core_portable_test`,
  `functoid.readers.misuse.control_without_detection` and
  `functoid.readers.misuse.constructor_not_declared`).
- What is read does not depend on the order in which anything is instantiated. For a class, a
  number of arguments and a position the notes are a set of types, and the type of the parameter
  is the one of them without which the class cannot be constructed: the same in every translation
  unit.
- GCC warns about a friend that is no template (`-Wnon-template-friend`) and about a function that
  is looked for before it is defined (`-Wsfinae-incomplete`); the header silences both for these
  declarations.

Static reflection is the facility that makes the technique unnecessary, and the frontend with
reflection does not use it.

### Functions and function objects

The parameters of a function have no names here, and neither have those of a closure: there is no
annotation to read. `annotate_arg`, `annotate_type` and `annotate_all` name them where the function
is bound, in both frontends.

| Call operator | What happens | Test |
| --- | --- | --- |
| one, `const` or static, also inherited | read | `a_function_object_is_read_from_its_call_operator` |
| one that is not `const`, or for rvalues only | refused in the words of the other frontend | `functoid.misuse.mutable_lambda` |
| a template (a generic lambda) | refused in the words of the other frontend | `functoid.misuse.generic_lambda` |
| several; a template that takes a value | refused: "several call operators, or a call operator template that is not recognised as one" | `functoid.readers.misuse.several_call_operators` |
| one beside a template | refused as a template; reflection reads the one | `functoid.readers.misuse.function_beside_a_template` |
| `volatile`, or with an ellipsis | refused: "of a form that is not read" | `functoid.readers.misuse.volatile_call_operator` |
| none or several of a `final` class | refused with one message for both: nothing can be derived from the class to tell them apart | `functoid.readers.misuse.call_operators_of_a_final_class` |

`functoid<R(Ps...)>(callable)` declares the signature in every refused case, as it does with
reflection.

### Enumerations

The enumerators of an enumeration `E` are found by instantiating a function template with every
value of a range as its argument and reading what the compiler calls the instantiation: for the
value of an enumerator it writes the enumerator, `Mode::prod`, and for any other value a cast,
`(Mode)7`. A scoped enumeration that is a member of a class template has its enumerators
instantiated only when something looks into it, and until then Clang 23 writes a cast for every
value; the reader looks a name up in the enumeration before it asks
(`an_enumeration_that_is_a_member_of_a_class_template`, `probes/declaration_readers.cpp`).

| | With reflection | Without |
| --- | --- | --- |
| which enumerators | all | those with a value from `DICXX_ENUMERATOR_MIN` to `DICXX_ENUMERATOR_MAX`, -128 to 127 unless the macros say otherwise; an enumerator outside is no choice |
| the order of the choices | of the declaration | of the values |
| two enumerators with one value | refused as an axis | one choice, with the name that the compiler prints: the first |
| another name for the axis or a choice; an enumerator that is no choice | `[[=dicxx::named("...")]]`, `[[=dicxx::no_choice]]`, or an `AxisDeclaration` | an `AxisDeclaration` |
| where the axis is declared, for messages | the enumeration | its `AxisDeclaration`, or nowhere |
| cost for the compiler | about 0.07 s per enumeration | about 0.15 s per enumeration with the default range: one instantiation per value |

```cpp
enum class Repo { prod, dummy, count };
constexpr auto dicxx_axis(Repo) {
    return dicxx::AxisDeclaration<Repo>().named("repo").choice(Repo::dummy, "memory").no_choice(Repo::count);
}
```

`dicxx_axis` is found by argument-dependent lookup: it stands in the namespace of the enumeration,
or is a friend of the class that the enumeration is a member of, and must be declared before the
enumeration is first used as an axis. Both frontends read it, and with reflection it comes before
the annotations (`tests/core/axis_declaration_test.cpp`). The two costs were measured on 20
enumerations of three enumerators in one translation unit, each used as an axis (Clang 23.1.5:
5.1 s against 2.0 s without them; GCC 16.2 with `DICXX_NO_REFLECTION`: 5.0 s against 1.7 s; with
reflection 3.4 s against 2.1 s; the best of three runs on a shared machine, 8 December 2026). The
detection, where it is asked for, costs about 0.01 s per class whose constructor is looked for (20
classes: 2.3 s against 2.1 s with Clang).

### Names and identity of types

The name of a type is what the compiler prints for it in `__PRETTY_FUNCTION__`
(`detail/printed.hpp`). GCC prints there what `std::meta::display_string_of` gives for the types
of `test_type_name`, which has one expectation for both frontends of GCC. Both follow what the
translation unit wrote: a template argument that is a default is printed when the unit wrote it
out before the name was asked for, and left out when it did not
(`a_default_template_argument_is_printed_by_gcc_when_the_unit_wrote_it_out_before`; the comment of
that case has the type of the standard library that showed it). A name with such an argument can
therefore differ between two translation units, and between the two frontends of GCC, whose
headers do not write the same types. Clang never prints such an argument. Clang spells differently; its names are brought to those of
GCC where that costs little (`const Server&` for `const Server &`, `{anonymous}` for `(anonymous
namespace)`, `int(Server&)` for `int (Server &)`, `std::string`), and stay different for closures
(`(lambda at file.cpp:3:9)` against `<lambda(int)>`), the integer types (`unsigned long` against
`long unsigned int`), arrays, pointers that are const, and types that are local to a function.
`tests/functoid/type_name_test.cpp` has the list, with both spellings. A name is for people and
never an identity, in either frontend.

Which standard library Clang uses changes some names too. The standard library of LLVM tells the
compiler by which name a specialisation of one of its templates goes, and Clang writes that name:
`std::ostream`, `std::wstring`, where with the standard library of GCC it writes
`std::basic_ostream<char>` and `std::basic_string<wchar_t>`, as GCC does. Those names stay as the
compiler gives them; only the two that every program writes, `std::string` and
`std::string_view`, are the same everywhere. The same test has both spellings of these as well,
and the shop a recorded output for each (`examples/shop/output.clang-libcxx.txt`).

One type can have two names in one program. GCC prints a specialisation the way a translation unit
first wrote it, with or without an argument that has a default, and Clang names a closure by its
file, as the file was given to the compiler, so that a header included by two paths gives two
names. With reflection each name is a text in static storage with its own length. Without, a name
gets its storage as a template argument (`kept_text` in `detail/printed.hpp`): the compiler keeps
one object for every value that a template is given, so two names are two texts, and the
descriptor of a type has the address and the length of the same one. What a name must not be is a
variable per type, of as many characters as the type prints with: the linker makes the variables
of two units one, and a unit would read the text of the other with its own length. Nothing in the
frontend has a type or a size that follows what a unit prints, the tables of enumerators and of
choices included, whose number of entries is a template argument of its own
(`tests/core/tu/names_test.cpp`, a program of two translation units).

The identity of a type is the address of one static object per type when the program runs, as with
reflection. During constant evaluation GCC tells types apart by throwing and catching (P3068), in
both frontends. Clang 23 has no exceptions during constant evaluation and compares the addresses
there too, which it accepts with and without the sanitizers (`probes/classic_identity.cpp`).

### What the compiler keeps

`verify_static`, `roles::check_static` and `plan_static` return what the compiler computed, and
with reflection it lives in static storage that `std::define_static_string` and
`std::define_static_array` make (P3491). Without them it lives in the value that is returned:

- a `StaticReport` has its message in itself, a text of at most `DICXX_STATIC_REPORT_CAPACITY`
  characters (4096). It has `data()` and `size()`, which is what `static_assert` asks of a message,
  converts to a `std::string_view` and compares with one. A report that is longer is cut, and its
  last line says how long it was (`tests/core/static_capacity_test.cpp`,
  `core.static_capacity.report_cut`);
- a `StaticPlan` has its tables in itself: `DICXX_STATIC_PLAN_CAPACITY` numbers, types and
  characters of names (4096 of each; five components took 114 numbers and 33 types). A plan that
  needs more is not made: it is not `ok()`, and its message says what it needs
  (`core.static_capacity.plan`).

The message is no `std::string_view` into the report, although Clang would accept that: GCC does
not let a constant be read that a function returned and that points into itself
(`probes/self_reference.cpp`).

## What the compiler taught

Things that were found by trying and that shape the code; each has a probe or a test.

- An annotation value must be of a structural type and must not hold a pointer to a string
  literal. `dicxx::named` promotes its text with `std::define_static_string` in a `consteval`
  constructor (`probes/annotations.cpp`).
- The annotation of an enumerator follows its name: `prod [[=dicxx::named("production")]]`.
- `^^std::string` reflects the alias. Comparisons of reflected types need `std::meta::dealias`
  (`probes/constructors.cpp`).
- A redeclaration keeps the annotations of the first declaration of a function
  (`probes/parameter_annotations.cpp`).
- Observed with `constructor_with`: a `constexpr` function template whose body calls a `consteval`
  function in a way that is not a constant expression (reading the parameters of a null
  reflection in one arm of a conditional expression) became an immediate function itself (P2564),
  and its call at run time was refused. The extraction functions keep every reflection in a
  `static constexpr` variable and branch on it with `if constexpr`.
- Observed in the first probe: an expression of the type `std::meta::info` in a function that
  also runs at run time is refused ("consteval-only expressions are only allowed in a
  constant-evaluated context"). The reflection code is in `consteval` functions that return
  ordinary data (`detail/reflect.hpp`).
- Under `-fsanitize=undefined` the addresses of static objects cannot be compared during constant
  evaluation. See "Type identity" in [design-decisions.md](design-decisions.md) and
  `probes/static_addresses.cpp`.

And without reflection:

- GCC leaves the namespace of the function itself out of the names that it writes in
  `__PRETTY_FUNCTION__`: asked in `dicxx::detail`, it calls `dicxx::detail::StateOf<int>`
  `StateOf<int>`. The functions that are asked have a namespace to themselves
  (`probes/classic_identity.cpp`).
- Clang instantiates a `constexpr` function template where it is first used, with the definition
  that it has seen by then, and calls the function undefined in a constant expression when the
  definition came later. GCC instantiates it when the constant expression needs it
  (`probes/constexpr_template_definition.cpp`).
- GCC 16.2 warns that a text has no end when its length is taken from the middle of an array of
  characters that a constant evaluation filled (`-Wstringop-overread`, with optimisation). The
  array ends with a null character and the length that the program computes is right. An
  identifier is copied out of the name it stands in for that reason
  (`probes/constant_text_length.cpp`).
- Clang names a closure by its file, with the directory as the compiler was given it. A build
  that compares such names takes the directory out with `-fmacro-prefix-map`
  (`cmake/DicxxTesting.cmake`). The same closure has two names in two translation units that
  include its header by two paths, as a specialisation has with GCC when one unit writes a default
  argument out and the other does not: a name is kept so that this does no harm
  (`tests/core/tu/names_test.cpp`).
- GCC 16 accepts an annotation without `-freflection`, and says nothing; it looks at the
  expression and keeps nothing of the annotation. Clang 23 calls it a syntax error
  (`probes/annotation_without_reflection.cpp`).
- A conversion function that is private converts in the expression of a friend and for nobody
  else, with both compilers. When a constraint tried such a conversion in vain, Clang 23 has looked
  at its exception specification all the same and GCC 16.2 has not; and where a constructor needs
  a conversion function that is deleted, GCC chooses it and refuses the call, while Clang leaves
  it aside for another constructor (`probes/conversion_access.cpp`).
- Clang 23 instantiates the enumerators of a scoped enumeration that is a member of a class
  template when something looks into the enumeration, and prints a value of it as a number until
  then; GCC prints the enumerator at once (`probes/declaration_readers.cpp`).
