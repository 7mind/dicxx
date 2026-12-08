// Probe: the parameter types of a constructor without static reflection.
//
// A class is constructed from arguments that convert to a reference to anything. The conversion
// that the compiler chooses for an argument tells the type of the parameter, and it is noted in a
// function that a class template defines as a friend when it is instantiated ("friend
// injection"): the instantiation is asked for by the exception specification of the conversion
// function, which the compiler needs only for the conversion it chose.
//
// Clang 23 and GCC 16 read the same, and the program prints it:
//   - a reference is read as it is, a pointer as a reference to the pointer. A reference to a
//     const pointer is read as that, so it is told from the pointer; a reference to a pointer that
//     is not const reads like the pointer;
//   - a parameter that is taken by value is read as a reference: the conversion that is chosen
//     for it is the one to an lvalue;
//   - a class is constructible from as many of these arguments as a constructor of it takes: two
//     constructors with different numbers of parameters are told apart from one, two with the
//     same number are ambiguous and are not seen at all.
//
// The committee has an open issue against the technique (CWG 2118): docs/reflection.md says what
// the library does with that.
#include <cstddef>
#include <cstdio>
#include <type_traits>
#include <utility>

namespace probe {

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnon-template-friend"
#endif
// Note<T, Arity, Index> declares the function that says what argument Index was converted to, and
// Noted<..., P> defines it.
template <class T, std::size_t Arity, std::size_t Index> struct Note {
    friend auto noted(Note);
};
template <class T, std::size_t Arity, std::size_t Index, class P> struct Noted {
    friend auto noted(Note<T, Arity, Index>) { return std::type_identity<P>{}; }
    static constexpr bool done = true;
};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

// Argument converts to a reference to anything but the class under construction, and notes to
// what.
template <class T, std::size_t Arity, std::size_t Index> struct Argument {
    template <class U>
        requires(!std::is_same_v<std::remove_cv_t<U>, T>)
    operator U&() && noexcept(Noted<T, Arity, Index, U&>::done);
    template <class U>
        requires(!std::is_same_v<std::remove_cv_t<U>, T>)
    operator U&&() && noexcept(Noted<T, Arity, Index, U&&>::done);
};

template <class T, class Indices> inline constexpr bool constructible = false;
template <class T, std::size_t... Is>
inline constexpr bool constructible<T, std::index_sequence<Is...>> = requires { T(Argument<T, sizeof...(Is), Is>{}...); };

// arities counts the numbers of arguments from 0 to 4 that the class can be constructed from.
template <class T> constexpr int arities() {
    int count = 0;
    count += constructible<T, std::make_index_sequence<0>> ? 1 : 0;
    count += constructible<T, std::make_index_sequence<1>> ? 1 : 0;
    count += constructible<T, std::make_index_sequence<2>> ? 1 : 0;
    count += constructible<T, std::make_index_sequence<3>> ? 1 : 0;
    count += constructible<T, std::make_index_sequence<4>> ? 1 : 0;
    return count;
}

// Parameter is what the argument at a position was converted to, once the construction was asked
// for.
template <class T, std::size_t Arity, std::size_t Index>
using Parameter = typename decltype(noted(Note<T, Arity, Index>{}))::type;

struct Config {};
struct Log {};

struct Database {
    Database(const Config&, Log&) {}
};
struct ByValue {
    explicit ByValue(Config) {}
};
struct ByPointer {
    explicit ByPointer(const Log*) {}
};
struct ByReferenceToAConstPointer {
    explicit ByReferenceToAConstPointer(Log* const&) {}
};
struct ByReferenceToAPointer {
    explicit ByReferenceToAPointer(Log*&) {}
};
struct ByPlainPointer {
    explicit ByPlainPointer(Log*) {}
};
struct TwoNumbers {
    explicit TwoNumbers(Config&) {}
    TwoNumbers(Config&, Log&) {}
};
struct SameNumber {
    explicit SameNumber(Config&) {}
    explicit SameNumber(Log&) {}
};

// the constructions are asked for here, before the notes are read
static_assert(constructible<Database, std::make_index_sequence<2>>);
static_assert(constructible<ByValue, std::make_index_sequence<1>>);
static_assert(constructible<ByPointer, std::make_index_sequence<1>>);
static_assert(constructible<ByReferenceToAConstPointer, std::make_index_sequence<1>>);
static_assert(constructible<ByReferenceToAPointer, std::make_index_sequence<1>>);
static_assert(constructible<ByPlainPointer, std::make_index_sequence<1>>);

}  // namespace probe

int main() {
    using namespace probe;
    const bool references = std::is_same_v<Parameter<Database, 2, 0>, const Config&> && std::is_same_v<Parameter<Database, 2, 1>, Log&>;
    const bool value_as_reference = std::is_same_v<Parameter<ByValue, 1, 0>, Config&>;
    const bool pointer_as_reference = std::is_same_v<Parameter<ByPointer, 1, 0>, const Log*&>;
    const bool const_pointer_told = std::is_same_v<Parameter<ByReferenceToAConstPointer, 1, 0>, Log* const&>;
    const bool pointer_not_told =
        std::is_same_v<Parameter<ByReferenceToAPointer, 1, 0>, Log*&> && std::is_same_v<Parameter<ByPlainPointer, 1, 0>, Log*&>;
    std::printf("Database(const Config&, Log&) is read as (const Config&, Log&): %s\n", references ? "yes" : "no");
    std::printf("a parameter taken by value is read as a reference: %s\n", value_as_reference ? "yes" : "no");
    std::printf("a pointer is read as a reference to the pointer: %s\n", pointer_as_reference ? "yes" : "no");
    std::printf("a reference to a const pointer is read as that: %s\n", const_pointer_told ? "yes" : "no");
    std::printf("a reference to a pointer that is not const reads like the pointer: %s\n", pointer_not_told ? "yes" : "no");
    std::printf("numbers of arguments that construct: one constructor %d, two with different numbers %d, two with the same number %d\n",
                arities<Database>(), arities<TwoNumbers>(), arities<SameNumber>());
    return references && value_as_reference && pointer_as_reference && const_pointer_told && pointer_not_told &&
                   arities<Database>() == 1 && arities<TwoNumbers>() == 2 &&
                   arities<SameNumber>() == 0
               ? 0
               : 1;
}
