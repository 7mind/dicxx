# The reflection frontend

What the library reads from the declarations of an application with C++26 static reflection, what
it generates from what it read, and where reflection ends and an explicit form takes over.
[compiler-support.md](compiler-support.md) lists the language facilities and their state in the
compiler; the probes in `probes/` exercise each of them alone.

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
