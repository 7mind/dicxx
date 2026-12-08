# Ownership and lifetimes

The rule of the library, in one sentence: **a locator owns the components it made, and components
borrow each other.** This file says what follows from it: what a parameter receives, what a
provider may return, when a component is constructed and destroyed, and what the library does not
guarantee. C++ has no borrow checker; the last section lists what a program can still get wrong.

## Parameters: how a component is accessed

A parameter of a constructor or of a provider names a component by its type and says how the
component is accessed. There is one key for a type however it is accessed.

| Parameter | Receives | Key |
| --- | --- | --- |
| `T&` | the component, for modification | `T` |
| `const T&` | the component, for reading | `T` |
| `T*`, `const T*` | the address of the component, never null | `T` |
| `T` | a copy of the component; `T` must be copy-constructible | `T` |
| `T&&` | refused at compile time | |
| `std::shared_ptr<T>`, `std::unique_ptr<T>&` and other class types | the component of that very type | the type as written |

A component is shared by everything that depends on it, so nothing may move from it: that is why
`T&&` does not compile. A parameter of type `std::shared_ptr<T>` does not mean "the `T`, shared":
it means the component whose type is `std::shared_ptr<T>`, which a module must bind as such. The
library never wraps a component in a smart pointer by itself.

`const` is the application's: a component is handed out for modification to whoever asks for `T&`.
A provider must therefore not return a `const T&` (compile error).

## Results: what a provider may return

| A provider returns | What the locator keeps | The component |
| --- | --- | --- |
| a value `X` | the `X`, constructed in place in the locator's memory | the `X`, or its base subobject `K` |
| `std::unique_ptr<X>`, `std::shared_ptr<X>` | the smart pointer | what it points to; a null pointer is a failure of provisioning |
| `X&`, `X*` | nothing | the object, which lives elsewhere and must outlive the locator; a null pointer is a failure |
| `dicxx::Resource<X>` | the value and its release function | the value; the release function runs before the value is destroyed |
| `std::expected<R, E>` with `R` one of the above | as for `R` | as for `R`; an error is a failure of provisioning |
| something a `K` is implicitly constructed from | the `K` constructed from it | the `K` |

A value is constructed directly in its final place, through guaranteed copy elision: a type that
can be neither copied nor moved can be a component, and no component is ever relocated. The
address of a component is the same from its construction to its destruction, also when the
`Locator` object itself is moved.

The binding adapts what was produced to the key. `make<Repository>().from<Postgres>()` constructs
a `Postgres` and registers the address of its `Repository` subobject. The conversion is an
ordinary pointer conversion in generated code, applied to the object that was constructed, before
any type is erased: it is correct under multiple and virtual inheritance, where the two addresses
differ (`tests/core/ownership_test.cpp`, `tests/core/virtual_inheritance_test.cpp`). What does not
convert does not compile.

A reference or a pointer that a provider returns is borrowed: `make<std::ostream>().from_reference(
std::cout)` makes the stream a component that the locator does not own and does not destroy.

## The life of a component

- **Construction.** `Injector::produce(plan)` executes the plan step by step. A step constructs
  one component, after the components it depends on. Nothing is constructed lazily and nothing is
  constructed twice: one binding, one object per locator.
- **Order of destruction.** A locator destroys what it made in the reverse order of construction.
  A component may use its dependencies in its destructor.
- **When.** When `Locator::close()` is called, or when the `Locator` is destroyed; whichever comes
  first. `close()` returns what destructors and release functions threw, one `ReleaseError` per
  failure, and every one of them runs whatever the others throw. That holds for a component that
  is kept as a value and for one kept through a `std::unique_ptr`; a `std::shared_ptr` ends its
  pointee in a destructor that must not throw, so a pointee that throws there ends the program,
  as the standard library says. For a `std::unique_ptr` the library calls the deleter of the
  pointer itself, outside the destructor of the pointer. One standard library, that of LLVM,
  declares that `std::default_delete` does not throw either: with it the library calls `delete`,
  or `delete[]` for an array, in the place of that deleter when the destructor of the class may
  throw, which is what `std::default_delete` is specified to do, and every other deleter is
  called (`tests/core/ownership_test.cpp`, `the_deleter_of_a_unique_ptr_ends_its_pointee` and
  `a_unique_ptr_to_an_array_may_have_an_element_that_throws_at_its_end`). The destructor of the
  locator closes too and drops what is thrown. Closing twice does nothing.
- **Failure halfway.** When a provider throws, returns an error or returns a null pointer,
  `produce` destroys what was constructed so far, in reverse order, and returns the error. Nothing
  is left behind (`tests/core/produce_test.cpp` makes every provider call of a plan fail in turn).
- **Sets.** A `Set<T>` holds references to its elements; the elements are components of the same
  locator, constructed before the set and destroyed after it.
- **Modifications.** `modify<T>().by(...)` runs after the construction of the component and
  before anything that depends on it receives it. A function that returns nothing changes the
  component in place. A function that returns a value replaces it: the new object becomes the
  component, and the earlier one stays alive until the locator ends, because the new one may refer
  to it, as a decorator does. No reference to the earlier object was handed out before, so none is
  invalidated.
- **Resources.** `from_resource(acquire, release)` is for a value whose release is not its
  destructor: a handle of a C library, a registration elsewhere. The release function runs when
  the locator closes, at the value's place in the reverse order. Every locator keeps a copy of
  the function; if that copy cannot be made, what was just acquired is released at once and
  provisioning fails. A class that releases in its own destructor needs none of this.
- **Another key for the same component.** `aliased<A>()` and `use<Other>()` never make an object:
  the component of one key is handed out under another, as the same object, and the address is
  adjusted to the base class. A type that is merely constructible from the component is refused
  at compile time, because that would be a second object.

### After close

A closed locator answers `find` with a null pointer and `get` with a `LookupError`. A reference to
a component that was taken before the close is dangling afterwards, as a reference to any
destroyed object is. Under AddressSanitizer the library marks the bytes of every component when
its turn comes, whether it has a destructor or not, so that such a use is reported although the
memory still belongs to the locator (`tests/core/fail/use_after_close.cpp`,
`tests/core/sanitizer_test.cpp`). The one exception is the `Subcontext` handle that the library
makes for `make_subcontext`, which stays readable until the locator is destroyed, so that a run
through a handle that was kept can be refused. (A copy of a handle that a provider of the
application returns as a component of its own is marked like any other component.)

### Moving a locator

A `Locator` can be moved and cannot be copied. Moving it moves the ownership and nothing else: the
components stay where they are. A locator that was moved from is empty: it has no keys, finds
nothing, and closing it does nothing.

## Scopes that depend on each other

- **A parent locator.** `Injector(parent).produce(plan)` makes a locator whose components may
  depend on components of `parent`. The child borrows them; **the child must end before the
  parent**, and the library does not check it.
- **A subcontext.** A `Subcontext<T>` is a component of the application's locator. Each `run`
  constructs the components of the subcontext's own module in a locator of its own, calls the
  function with them, and destroys them before `run` returns. What the subcontext's module does
  not bind is borrowed from the application's locator: it is looked up once, when the subcontext
  is made, and the plan orders it before the subcontext.

  A subcontext may be run from the moment it exists to the moment its life ends, in its turn
  among the components of its locator. So a component that depends on it may run it in its
  constructor, on a thread that it starts there (while the rest of the application is still
  being produced), and in its destructor. After that a run is refused with an error and touches
  no destroyed component (`tests/core/subcontext_lifetime_test.cpp`,
  `tests/core/subcontext_test.cpp`).

  What `extract_with` makes is for the function of the run. The components of the run keep what
  they have under the key of `T`, and so does a subcontext inside this one.

  A key that is declared `local` and that the module of the subcontext also binds under the
  current activation is made by the binding; what the caller gives for it is not used. This is
  the rule for every key that the surroundings can supply, and Gore's.
- **A run.** `Injector::run(module, activation, function)` and `Subcontext::run` destroy the
  components when the function returns, also when it throws. The function may return nothing or a
  value that can be moved; a reference is refused at compile time, because what it refers to would
  be gone. If the function returns a value that holds a pointer into a component, that pointer
  dangles; the library cannot see inside the value.
- **A factory.** `factory<Letter(std::string)>(...)` is a `std::function` that is itself a
  component. It borrows the dependencies it was made with, so it must not be called after its
  locator was closed, and a copy of it must not outlive the locator. What a factory returns
  belongs to its caller. The parameters of the constructor that are components follow the table
  at the top (a `T&&` is refused); what the caller supplies may have any type.

## Threads

- A `Module`, a `Plan`, a `Functoid` and a `Verification` are immutable values. They can be
  copied and used from several threads at once; their shared parts are counted atomically.
- Planning and verification read and do not write: several threads may plan from one module.
- `produce` is sequential: one thread constructs the components of one locator, in plan order.
- A locator does not change after `produce` returned it. Its components may be looked up from
  several threads at once; what the components themselves tolerate is the application's matter.
- A `Subcontext` may be run from several threads at once; every run has its own components. A
  run reads nothing of the application's locator that `produce` still writes, so runs on other
  threads may begin before `produce` has returned.
- `close()` must not run concurrently with anything else on the same locator: an application
  stops the threads that run its subcontexts before it closes, or lets the component that owns
  such a thread join it in its destructor.

`tests/core/produce_test.cpp` and `tests/core/subcontext_test.cpp` have tests with sixteen
threads, and `tests/core/subcontext_lifetime_test.cpp` has servers that handle requests on their
own threads while the application is being produced; the `tsan` configuration runs the whole
suite under ThreadSanitizer.

## What the library does not guarantee

- A component that stores a reference to a dependency and is then used after the locator ended
  is the program's mistake. Under AddressSanitizer it is reported; in other builds it is undefined
  behaviour.
- A parent locator that ends before its child, a copy of a factory that outlives its locator, and
  an object borrowed by `from_reference` that ends before the locator, are not detected.
- A component bound as `std::shared_ptr<T>` can outlive the locator, by design of that type. If
  the `T` holds references to other components, they dangle then. The library does not introduce
  shared ownership anywhere by itself.
- Exceptions that escape a destructor during `close()` are collected, except for a component kept
  through a `std::shared_ptr`; exceptions that escape a destructor during stack unwinding
  terminate the program, as always in C++.
- A pointer to a function that is null is found when the program runs, as a defect of the
  definition: during constant evaluation the compiler does not let the library compare such a
  pointer, so `verify_static` cannot see it.
- The memory of a locator is returned when the locator is destroyed, not when it is closed.
