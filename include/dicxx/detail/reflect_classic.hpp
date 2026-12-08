// What the library reads from declarations without static reflection. It stands in for
// detail/reflect.hpp when DICXX_REFLECTION is 0, and reads less:
//
//   - the enumerators of an enumeration: those whose values lie in a range, by what the compiler
//     prints for each value;
//   - the call operator of a closure or a function object: by the type of its address, when there
//     is exactly one and it is no template;
//   - the data members of an aggregate: by a structured binding that introduces a pack (P1061);
//   - the parameters of the one constructor of a class: by passing arguments that convert to
//     anything and noting what each was converted to.
//
// It reads no names of parameters: there are no annotations. A class says them, and which
// constructor to use, with the member alias dicxx_inject (dicxx/annotations.hpp).
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

#include "dicxx/detail/printed.hpp"

// DICXX_ENUMERATOR_MIN and DICXX_ENUMERATOR_MAX bound the values among which the enumerators of
// an enumeration are looked for. Every value of the range costs the compiler one instantiation
// per enumeration.
#if !defined(DICXX_ENUMERATOR_MIN)
#define DICXX_ENUMERATOR_MIN -128
#endif
#if !defined(DICXX_ENUMERATOR_MAX)
#define DICXX_ENUMERATOR_MAX 127
#endif

// DICXX_CONSTRUCTOR_PARAMETERS_MAX is the largest number of parameters with which the one
// constructor of a class is looked for.
#if !defined(DICXX_CONSTRUCTOR_PARAMETERS_MAX)
#define DICXX_CONSTRUCTOR_PARAMETERS_MAX 16
#endif

namespace dicxx::detail {

// TypeList carries a pack of types as one type, so that a list that was read from a declaration
// can be matched by an ordinary partial specialisation.
template <class... Ts> struct TypeList {
    static constexpr std::size_t size = sizeof...(Ts);
};

// ---- names ----

// unnamed has N times the name of a parameter that has none: the empty text, never a null
// pointer.
template <std::size_t N> consteval std::array<const char*, N> empty_names() {
    std::array<const char*, N> names{};
    for (const char*& name : names) {
        name = "";
    }
    return names;
}
template <std::size_t N> inline constexpr std::array<const char*, N> unnamed = empty_names<N>();

// no_names is the list of names of a signature whose parameters cannot be annotated.
template <std::size_t N> consteval std::span<const char* const> no_names() { return std::span<const char* const>(unnamed<N>); }

// ---- enumerations ----

inline constexpr long long enumerator_min = DICXX_ENUMERATOR_MIN;
inline constexpr long long enumerator_max = DICXX_ENUMERATOR_MAX;
static_assert(enumerator_min <= enumerator_max, "dicxx: DICXX_ENUMERATOR_MIN must not be greater than DICXX_ENUMERATOR_MAX");
inline constexpr std::size_t enumerator_range = static_cast<std::size_t>(enumerator_max - enumerator_min) + 1;

// representable reports whether an integer type has a value.
template <class Integer> constexpr bool representable(long long value) noexcept {
    if constexpr (std::is_signed_v<Integer>) {
        return value >= static_cast<long long>(std::numeric_limits<Integer>::min()) &&
               value <= static_cast<long long>(std::numeric_limits<Integer>::max());
    } else {
        return value >= 0 && static_cast<unsigned long long>(value) <= static_cast<unsigned long long>(std::numeric_limits<Integer>::max());
    }
}

// enumerators_instantiated is true, and asking for it looks a name up in the enumeration. A
// scoped enumeration that is a member of a class template has its enumerators instantiated only
// when something looks into it: until then Clang 23 prints a value of it as a number, "(app::
// Feature<int>::Switch)1", and no enumerator would be found. The name is one that no enumerator
// has.
template <class E>
inline constexpr bool enumerators_instantiated = requires { E::dicxx_looks_into_the_enumeration; } || true;

// enumeration_value holds for a number that is a value of the enumeration: its underlying type
// has it, and the conversion is a constant expression. Clang refuses the conversion of a number
// outside the range of an enumeration that has no fixed underlying type. The enumeration is looked
// into before anything is printed for one of its values.
template <class E, long long Value>
concept enumeration_value = enumerators_instantiated<E> && representable<std::underlying_type_t<E>>(Value) &&
                            requires { typename std::integral_constant<E, static_cast<E>(Value)>; };

// names_enumerator tells what the compiler printed for a value of an enumeration: the name of an
// enumerator, "app::Mode::prod", or a conversion, "(app::Mode)7". An enumerator of an enumeration
// in a namespace without a name starts with a parenthesis too: "(anonymous namespace)::Mode::prod".
constexpr bool names_enumerator(std::string_view printed) noexcept {
    if (printed.empty() || printed[0] != '(') {
        return !printed.empty();
    }
    std::size_t depth = 0;
    for (std::size_t at = 0; at < printed.size(); ++at) {
        if (printed[at] == '(') {
            ++depth;
        } else if (printed[at] == ')' && --depth == 0) {
            return at + 1 < printed.size() && printed[at + 1] == ':';
        }
    }
    return false;
}

// value_names_enumerator reports whether a number is the value of an enumerator.
template <class E, long long Value> constexpr bool value_names_enumerator() noexcept {
    if constexpr (enumeration_value<E, Value>) {
        return names_enumerator(printed_value<static_cast<E>(Value)>());
    } else {
        return false;
    }
}

// identifier_of returns the identifier of the enumerator with a value, as a text in static
// storage that ends with a null character, or the empty text when the value is that of none.
template <class E, long long Value> constexpr const char* identifier_of() noexcept {
    if constexpr (value_names_enumerator<E, Value>()) {
        return value_identifier<static_cast<E>(Value)>();
    } else {
        return "";
    }
}

template <class E, std::size_t... Offsets> constexpr std::size_t count_enumerators(std::index_sequence<Offsets...>) noexcept {
    return (std::size_t{0} + ... + (identifier_of<E, enumerator_min + static_cast<long long>(Offsets)>()[0] != '\0' ? 1 : 0));
}
template <class E> inline constexpr std::size_t enumerator_count = count_enumerators<E>(std::make_index_sequence<enumerator_range>{});

// EnumeratorTable holds the enumerators that were found, in the order of their values.
template <class E, std::size_t N> struct EnumeratorTable {
    std::array<E, N> values{};
    std::array<const char*, N> names{};
};

template <class E, std::size_t N, std::size_t... Offsets>
constexpr EnumeratorTable<E, N> find_enumerators(std::index_sequence<Offsets...>) noexcept {
    EnumeratorTable<E, N> table;
    std::size_t at = 0;
    // unused when the enumeration has no enumerator in the range
    [[maybe_unused]] const auto add = [&](long long value, const char* identifier) {
        if (identifier[0] != '\0') {
            table.values[at] = static_cast<E>(value);
            table.names[at] = identifier;
            ++at;
        }
    };
    (add(enumerator_min + static_cast<long long>(Offsets), identifier_of<E, enumerator_min + static_cast<long long>(Offsets)>()), ...);
    return table;
}
// The number of enumerators is an argument of the table and is not computed from the enumeration
// in its type: what is found follows what the compiler prints, and nothing has a size that a
// translation unit decides for the others (see detail/printed.hpp).
template <class E, std::size_t N>
inline constexpr EnumeratorTable<E, N> enumerator_table = find_enumerators<E, N>(std::make_index_sequence<enumerator_range>{});

// Enumerators lists the enumerators of an enumeration: their values and their identifiers.
//
// Without static reflection it has those with a value from DICXX_ENUMERATOR_MIN to
// DICXX_ENUMERATOR_MAX, in the order of their values, and of several enumerators with one value
// the one that the compiler prints.
template <class E> struct Enumerators {
    std::span<const E> values;
    std::span<const char* const> names;
};

template <class E>
inline constexpr Enumerators<E> enumerators{std::span<const E>(enumerator_table<E, enumerator_count<E>>.values),
                                            std::span<const char* const>(enumerator_table<E, enumerator_count<E>>.names)};

// enumerator_name returns the identifier of the enumerator that has the value, or the empty text
// when the value is that of none that was found.
template <class E> constexpr std::string_view enumerator_name(E value) {
    const Enumerators<E>& all = enumerators<E>;
    for (std::size_t i = 0; i < all.values.size(); ++i) {
        if (all.values[i] == value) {
            return std::string_view(all.names[i]);
        }
    }
    return std::string_view();
}

// ---- call operators ----

// MemberFunctionTraits reads the type of a pointer to a member function, or of a pointer to a
// function for a call operator that is static.
template <class F> struct MemberFunctionTraits {
    static constexpr bool known = false;
};
#define DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(QUALIFIERS, CALLABLE_WHEN_CONST)                              \
    template <class R, class C, class... Ps> struct MemberFunctionTraits<R (C::*)(Ps...) QUALIFIERS> {   \
        static constexpr bool known = true;                                                               \
        static constexpr bool is_const = CALLABLE_WHEN_CONST;                                             \
        using Result = R;                                                                                 \
        using Params = TypeList<Ps...>;                                                                   \
    };
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(, false)
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(noexcept, false)
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(&, false)
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(& noexcept, false)
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(&&, false)
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(&& noexcept, false)
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(const, true)
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(const noexcept, true)
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(const&, true)
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(const& noexcept, true)
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(const&&, true)
DICXX_DETAIL_MEMBER_FUNCTION_TRAITS(const&& noexcept, true)
#undef DICXX_DETAIL_MEMBER_FUNCTION_TRAITS
template <class R, class... Ps> struct MemberFunctionTraits<R (*)(Ps...)> {
    static constexpr bool known = true;
    static constexpr bool is_const = true;
    using Result = R;
    using Params = TypeList<Ps...>;
};
template <class R, class... Ps> struct MemberFunctionTraits<R (*)(Ps...) noexcept> : MemberFunctionTraits<R (*)(Ps...)> {};

// CallOperatorKind is what can be told about the call operator of a class.
enum class CallOperatorKind : std::uint8_t {
    // exactly one, no template, that can be called on a const object
    readable,
    // exactly one, no template, that cannot be called on a const object
    not_const,
    // exactly one, no template, of a form that is not read: with an ellipsis, or volatile
    unreadable,
    // a template that takes types, as a generic lambda has
    a_template,
    // none; also what is no class has none
    none,
    // several, or a template that takes something else than types, or one with constraints
    several,
    // none or several of a class that is final, of which no more can be told
    not_told,
};

template <class Callable>
concept one_call_operator = requires { &Callable::operator(); };

// CallOperatorProbe is the type that a call operator template is instantiated with to see that it
// is one.
struct CallOperatorProbe {};
// call_template_arguments_max is the number of template arguments up to which a call operator
// template is recognised.
inline constexpr std::size_t call_template_arguments_max = 8;

template <std::size_t> using CallOperatorProbeAt = CallOperatorProbe;

template <class Callable, class Indices> inline constexpr bool call_template_takes = false;
template <class Callable, std::size_t... Is>
inline constexpr bool call_template_takes<Callable, std::index_sequence<Is...>> =
    requires { &Callable::template operator()<CallOperatorProbeAt<Is>...>; };

template <class Callable, std::size_t... Counts> constexpr bool has_call_template(std::index_sequence<Counts...>) noexcept {
    return (call_template_takes<Callable, std::make_index_sequence<Counts + 1>> || ...);
}

// CallOperatorFallback gives a class that is derived from it and from another class two members
// of the name operator() exactly when the other class has one: the name is then ambiguous.
struct CallOperatorFallback {
    void operator()();
};
template <class Callable> struct CallOperatorLookup : Callable, CallOperatorFallback {};
template <class Callable>
concept names_call_operator = !requires { &CallOperatorLookup<Callable>::operator(); };

template <class Callable> consteval CallOperatorKind call_operator_kind() {
    if constexpr (!std::is_class_v<Callable>) {
        return CallOperatorKind::none;
    } else if constexpr (one_call_operator<Callable>) {
        using Traits = MemberFunctionTraits<decltype(&Callable::operator())>;
        if constexpr (!Traits::known) {
            return CallOperatorKind::unreadable;
        } else {
            return Traits::is_const ? CallOperatorKind::readable : CallOperatorKind::not_const;
        }
    } else if constexpr (has_call_template<Callable>(std::make_index_sequence<call_template_arguments_max>{})) {
        return CallOperatorKind::a_template;
    } else if constexpr (std::is_final_v<Callable>) {
        return CallOperatorKind::not_told;
    } else if constexpr (names_call_operator<Callable>) {
        return CallOperatorKind::several;
    } else {
        return CallOperatorKind::none;
    }
}

// call_operator_t is the type of the address of the one call operator of a class.
template <class Callable> using call_operator_t = MemberFunctionTraits<decltype(&Callable::operator())>;

// ---- aggregates ----

// members_of declares what the data members of an aggregate are, as the list of their types in
// the order of their declaration. It is never called.
//
// The binding reads the data members of a base class as well, when the class has none of its
// own, and does not compile when both have some: whether an aggregate has a base class is asked
// first, see aggregate_with_bases.
template <class T> constexpr auto members_of(T& object) noexcept {
    auto& [... members] = object;
    return TypeList<decltype(members)...>{};
}
template <class T> using members_t = decltype(members_of(std::declval<T&>()));

// BaseOf<T> converts to every base class of T, and to nothing else: an aggregate that can be
// initialised with it in the first place has a base class.
template <class T> struct BaseOf {
    BaseOf() = default;
    BaseOf(const BaseOf&) = delete;
    template <class Base>
        requires std::is_base_of_v<Base, T> && (!std::same_as<std::remove_cv_t<Base>, T>)
    operator Base() const noexcept;
};
template <class T, std::size_t> using BaseOfAt = BaseOf<T>;

// aggregate_bases_max is the number of base classes up to which an aggregate is seen to have any.
inline constexpr std::size_t aggregate_bases_max = 4;

// NoBase converts to nothing: what can be initialised with it takes an argument of any type.
struct NoBase {
    NoBase() = default;
    NoBase(const NoBase&) = delete;
};
template <std::size_t> using NoBaseAt = NoBase;

// initialised_by_bases holds for an aggregate that can be initialised with as many base classes
// as there are indices, and with nothing after them: its data members, if it has any of its own,
// are left to their default initialisers. That says nothing when the aggregate can as well be
// initialised with as many arguments that convert to nothing: its first data members then take
// anything, and are no base classes.
//
// This needs no list of the data members. It is how a base class is seen whose data members are
// the only ones, which a structured binding reads as if they were those of the class, and one
// that has data members beside those of the class, which a structured binding refuses.
//
// Limit: when the base class has data members and one of the class itself needs an initialiser, a
// reference, the class cannot be initialised with its bases alone, and the structured binding is
// reached: the compiler says that the class cannot be decomposed, and not the library.
template <class T, class Bases> inline constexpr bool initialised_by_bases = false;
template <class T, std::size_t... Bs>
inline constexpr bool initialised_by_bases<T, std::index_sequence<Bs...>> =
    requires { T{BaseOfAt<T, Bs>{}...}; } && !requires { T{NoBaseAt<Bs>{}...}; };

// starts_with_bases holds for an aggregate that can be initialised with as many base classes as
// there are indices, followed by its data members: for one whose data members need an
// initialiser, a reference among them.
template <class T, class Bases, class Members> inline constexpr bool starts_with_bases = false;
template <class T, std::size_t... Bs, class... Ms>
inline constexpr bool starts_with_bases<T, std::index_sequence<Bs...>, TypeList<Ms...>> =
    requires { T{BaseOfAt<T, Bs>{}..., std::declval<Ms>()...}; };

template <class T, std::size_t... Counts> consteval bool has_bases(std::index_sequence<Counts...>) {
    if constexpr ((initialised_by_bases<T, std::make_index_sequence<Counts + 1>> || ...)) {
        return true;
    } else {
        // the data members are read only here
        return (starts_with_bases<T, std::make_index_sequence<Counts + 1>, members_t<T>> || ...);
    }
}
// aggregate_with_bases reports whether an aggregate has a base class.
template <class T> inline constexpr bool aggregate_with_bases = has_bases<T>(std::make_index_sequence<aggregate_bases_max>{});

// ---- constructors ----

inline constexpr std::size_t constructor_parameters_max = DICXX_CONSTRUCTOR_PARAMETERS_MAX;

// The parameters of a constructor are read by constructing the class from arguments that convert
// to a reference to anything. Such a construction is well-formed for the numbers of parameters
// that the class has a constructor for, and the conversion that the compiler chooses for an
// argument tells the type of the parameter: for "const Config&" it is the conversion to "const
// Config&", for "Logger&" the one to "Logger&", for "Text&&" the one to "Text&&".
//
// What cannot be told: a parameter that takes a T by value reads as "T&", the conversion that is
// chosen for it. Two constructors with the same number of parameters are ambiguous, a private
// constructor cannot be called from here, and a T that cannot be copied is not made from an
// lvalue: none of them is found.
//
// A constructor template takes an argument as it is, without a conversion. One that takes any
// argument is chosen before a constructor with as many parameters, and the class is then known
// to be constructed by a template and by nothing that can be read. One with a constraint that
// asks what its argument converts to does not take these arguments: they convert for nobody but
// the reader, see ConstructorProbe. The constructor beside it is read, as the rule of the frontend
// with reflection reads it, and a class that has such a template alone has no constructor here.

// ConstructorProbe is the one place where a class is constructed from the arguments that follow.
// Their conversion functions are private and it is their friend: a conversion is accessible in the
// expressions below, where it initialises a parameter of the constructor that is called, and
// nowhere else. A constraint of a constructor template, a type trait, a default template argument
// or the constructor of a parameter type cannot convert such an argument, and so cannot accept it
// for what it converts to.
struct ConstructorProbe;

// AnyArgument converts to a reference to anything but the class under construction itself, so
// that its copy and move constructors are no candidates. The conversions are for an rvalue only
// and not const: a constructor template of a parameter type that takes anything then competes
// with them on equal terms, which makes the construction ambiguous instead of choosing the
// template silently. Of the two, the compiler prefers the lvalue reference wherever both fit.
template <class T> class AnyArgument {
    friend struct ConstructorProbe;
    template <class U>
        requires(!std::same_as<std::remove_cv_t<U>, T>)
    operator U&() && noexcept;
    template <class U>
        requires(!std::same_as<std::remove_cv_t<U>, T>)
    operator U&&() && noexcept;
};
template <class T, std::size_t> using AnyArgumentAt = AnyArgument<T>;

// What an argument was converted to is noted in a function that a class template defines as a
// friend when it is instantiated ("friend injection"): ConversionNote<T, Arity, Index, Turn>
// declares the function, and the instantiation of NotedConversion defines it with the type as
// its result.
//
// The instantiation is asked for by the exception specification of the conversion function, which
// the compiler looks at for a function that overload resolution chose, and not for the candidates
// that it considered. That is not only the conversion into the parameter: a compiler may look at
// the exception specification of a conversion that a constraint tried before it finds the
// conversion inaccessible there (Clang 23 does). So every different type gets a turn of its own,
// the notes are no more than the candidates for the type of the parameter, and which of them it is
// is asked separately, see ConversionOfParameter.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
// GCC wants a friend that is no template to be said so; this one is meant to be none
#pragma GCC diagnostic ignored "-Wnon-template-friend"
// GCC 16 warns that a function was looked for before it was defined, which is how a free turn is
// found
#pragma GCC diagnostic ignored "-Wsfinae-incomplete"
// the function of a turn that was looked for and found free stays without a definition; for a
// class of a namespace without a name GCC says so
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
template <class T, std::size_t Arity, std::size_t Index, std::size_t Turn> struct ConversionNote {
    friend auto noted_conversion(ConversionNote);
};
template <class T, std::size_t Arity, std::size_t Index, std::size_t Turn, class P> struct NotedConversion {
    friend auto noted_conversion(ConversionNote<T, Arity, Index, Turn>) { return std::type_identity<P>{}; }
    static constexpr bool done = true;
};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

// note_conversion notes that the argument at a position was converted to P: in the first turn
// that is free, unless an earlier turn has the same type already.
template <class T, std::size_t Arity, std::size_t Index, class P, std::size_t Turn = 0> constexpr bool note_conversion() noexcept {
    if constexpr (!requires { noted_conversion(ConversionNote<T, Arity, Index, Turn>{}); }) {
        return NotedConversion<T, Arity, Index, Turn, P>::done;
    } else if constexpr (std::same_as<decltype(noted_conversion(ConversionNote<T, Arity, Index, Turn>{})), std::type_identity<P>>) {
        return true;
    } else {
        return note_conversion<T, Arity, Index, P, Turn + 1>();
    }
}

// NotedArgument is an AnyArgument that notes what it is converted to.
template <class T, std::size_t Arity, std::size_t Index> class NotedArgument {
    friend struct ConstructorProbe;
    template <class U>
        requires(!std::same_as<std::remove_cv_t<U>, T>)
    operator U&() && noexcept(note_conversion<T, Arity, Index, U&>());
    template <class U>
        requires(!std::same_as<std::remove_cv_t<U>, T>)
    operator U&&() && noexcept(note_conversion<T, Arity, Index, U&&>());
};

// ArgumentWithout<T, P> is an AnyArgument whose conversion to P, and to P alone, is deleted. A
// constructor that needs that conversion for its parameter cannot be called with it. Every other
// constructor is chosen as with an AnyArgument: the two convert to the same types.
template <class T, class P> class ArgumentWithout {
    friend struct ConstructorProbe;
    template <class U>
        requires(!std::same_as<std::remove_cv_t<U>, T> && !std::same_as<U&, P>)
    operator U&() && noexcept;
    template <class U>
        requires std::same_as<U&, P>
    operator U&() && = delete;
    template <class U>
        requires(!std::same_as<std::remove_cv_t<U>, T> && !std::same_as<U&&, P>)
    operator U&&() && noexcept;
    template <class U>
        requires std::same_as<U&&, P>
    operator U&&() && = delete;
};
// ArgumentWithoutAt is the argument at the position Index when the one at the position At is to
// do without its conversion to P.
template <class T, class P, std::size_t At, std::size_t Index>
using ArgumentWithoutAt = std::conditional_t<Index == At, ArgumentWithout<T, P>, AnyArgument<T>>;

struct ConstructorProbe {
    // from_any: the class can be constructed from as many arguments as there are indices
    template <class T, class Indices> static constexpr bool from_any = false;
    template <class T, std::size_t... Is>
    static constexpr bool from_any<T, std::index_sequence<Is...>> = requires { T(AnyArgumentAt<T, Is>{}...); };

    // from_noted: the same, with arguments that note what they are converted to
    template <class T, class Indices> static constexpr bool from_noted = false;
    template <class T, std::size_t... Is>
    static constexpr bool from_noted<T, std::index_sequence<Is...>> = requires { T(NotedArgument<T, sizeof...(Is), Is>{}...); };

    // without: the same, when the argument at the position At does not convert to P
    template <class T, class P, std::size_t At, class Indices> static constexpr bool without = false;
    template <class T, class P, std::size_t At, std::size_t... Is>
    static constexpr bool without<T, P, At, std::index_sequence<Is...>> = requires { T(ArgumentWithoutAt<T, P, At, Is>{}...); };
};

template <class T, class Indices> inline constexpr bool constructible_from_any = ConstructorProbe::from_any<T, Indices>;
template <class T, class Indices> inline constexpr bool constructible_from_noted = ConstructorProbe::from_noted<T, Indices>;

// noted_t is the type that was noted for an argument in a turn.
template <class T, std::size_t Arity, std::size_t Index, std::size_t Turn>
using noted_t = typename decltype(noted_conversion(ConversionNote<T, Arity, Index, Turn>{}))::type;

// ConversionOfParameter finds, among the conversions that were noted for the argument at a
// position, the one that initialises the parameter of the constructor: the one without which the
// class cannot be constructed from that many arguments. There is at most one, because the
// constructor that is called converts an argument once. There is none when the constructor takes
// the argument as it is, whatever was noted on the way.
//
// It looks at the turns from Turn on; Noted says whether that turn has a note. The notes must all
// have been made before this is named for the first time: ConstructorParameters sees to that.
template <class T, std::size_t Arity, std::size_t Index, std::size_t Turn = 0,
          bool Noted = requires { noted_conversion(ConversionNote<T, Arity, Index, Turn>{}); }>
struct ConversionOfParameter {
    static constexpr bool found = false;
};
template <class Candidate, bool Needed, class Others> struct ConversionAmong : Others {};
template <class Candidate, class Others> struct ConversionAmong<Candidate, true, Others> {
    static constexpr bool found = true;
    using type = Candidate;
};
template <class T, std::size_t Arity, std::size_t Index, std::size_t Turn>
struct ConversionOfParameter<T, Arity, Index, Turn, true>
    : ConversionAmong<noted_t<T, Arity, Index, Turn>,
                      !ConstructorProbe::without<T, noted_t<T, Arity, Index, Turn>, Index, std::make_index_sequence<Arity>>,
                      ConversionOfParameter<T, Arity, Index, Turn + 1>> {};

// ReadParameter is the type of a parameter as it is read from the conversion that initialises it.
//
// For a pointer it matters whether the parameter is the pointer or a reference to one: "Logger*"
// is the component Logger, taken by its address, and "Logger* const&" is the component that is
// the pointer itself, a handle. A pointer that is taken by value causes the conversion to a
// reference to a pointer that is not const, "Logger*&", and that conversion is read as the
// pointer. Every other is read as it is, so the reference to a const pointer stays one.
//
// What is lost is the parameter "Logger*&" itself, which causes the same conversion as the pointer
// by value: construction_classic.hpp sees that the class cannot be constructed from what was read,
// and finds no constructor.
template <class P> struct ReadParameter {
    using type = P;
};
template <class U>
    requires std::is_pointer_v<U> && std::same_as<U, std::remove_cv_t<U>>
struct ReadParameter<U&> {
    using type = U;
};

// ConstructorParameters reads the parameters of the constructor of T that takes as many as there
// are indices. The construction from noting arguments is asked for by the default argument,
// before the notes are looked at.
template <class T, class Indices, bool Constructed = constructible_from_noted<T, Indices>> struct ConstructorParameters {
    static_assert(Constructed, "dicxx: a class that is constructible from arguments that convert to anything must be "
                               "constructible from arguments that also note what they are converted to");
};
template <class T, std::size_t... Is> struct ConstructorParameters<T, std::index_sequence<Is...>, true> {
    // all_converted: every argument is converted into its parameter, and none is taken as it is
    static constexpr bool all_converted = (ConversionOfParameter<T, sizeof...(Is), Is>::found && ...);
};

// ReadParameters is the list of the parameter types of the constructor that takes as many as
// there are indices; it exists when every argument is converted.
template <class T, class Indices> struct ReadParameters;
template <class T, std::size_t... Is> struct ReadParameters<T, std::index_sequence<Is...>> {
    using type = TypeList<typename ReadParameter<typename ConversionOfParameter<T, sizeof...(Is), Is>::type>::type...>;
};

// ConstructorSearch is what trying every number of arguments tells about the constructors of a
// class.
struct ConstructorSearch {
    // readable counts the numbers of arguments that a constructor takes which is no template
    std::size_t readable = 0;
    // parameters is the one such number when readable is 1
    std::size_t parameters = 0;
    // templates counts the numbers of arguments of which one is taken as it is, by a constructor
    // template that takes any type or through an ellipsis
    std::size_t templates = 0;
};

template <class T, std::size_t Count> constexpr void try_arguments(ConstructorSearch& search) noexcept {
    if constexpr (constructible_from_any<T, std::make_index_sequence<Count>>) {
        if (!ConstructorParameters<T, std::make_index_sequence<Count>>::all_converted) {
            ++search.templates;
            return;
        }
        ++search.readable;
        search.parameters = Count;
    }
}

template <class T, std::size_t... Counts> constexpr ConstructorSearch search_constructors(std::index_sequence<Counts...>) noexcept {
    ConstructorSearch search;
    (try_arguments<T, Counts>(search), ...);
    return search;
}
template <class T>
inline constexpr ConstructorSearch constructor_search = search_constructors<T>(std::make_index_sequence<constructor_parameters_max + 1>{});

}  // namespace dicxx::detail
