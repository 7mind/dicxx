// How an object of a class is made from components, decided without static reflection. It stands
// in for choose_construction of detail/reflect.hpp when DICXX_REFLECTION is 0.
//
// The rule, in this order:
//
//   1. what the class declares with the member alias dicxx_inject (dicxx/annotations.hpp): the
//      constructor to use, or for an aggregate the names of its data members;
//   2. for an aggregate, one component per data member, in declaration order; an aggregate with
//      base classes does not compile;
//   3. only where DICXX_CONSTRUCTOR_DETECTION is defined: the one constructor that is found by
//      trying. The class can be constructed from exactly one number of arguments between 0 and
//      DICXX_CONSTRUCTOR_PARAMETERS_MAX, a constructor template apart, and every argument is
//      converted into its parameter.
//
// By default there is no step 3: a class that is no aggregate and declares nothing does not
// compile as a component, and the message names the explicit forms, dicxx_inject,
// constructor_with<T, Ps...>() and a function, and the macro last. A library that wires an
// application must not do it in another way than its user wrote, and step 3 can: it learns how
// many converted arguments make the class, and not which declaration takes them. So it is asked
// for, by a user who has read what it cannot see (docs/reflection.md). The macro is defined
// before the first header of the library in every translation unit of a program, as
// DICXX_NO_REFLECTION is; with static reflection it changes nothing.
//
// Where step 3 finds no constructor the class does not compile either, and the message names
// the explicit forms.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

#include "dicxx/detail/injection.hpp"
#include "dicxx/detail/text.hpp"
#include "dicxx/provider.hpp"

namespace dicxx::detail {

// Construction says how an object of a class type is made from components.
enum class Construction : std::uint8_t {
    // by the constructor that the class declares with dicxx_inject; an aggregate that declares
    // the types of its data members is made by aggregate initialisation
    declared,
    // by aggregate initialisation, one component per data member
    aggregate,
    // by the one constructor that was found
    constructor,
    // the following are the reasons why there is no way
    abstract_type,
    not_a_class,
    aggregate_with_bases,
    // dicxx_inject is no function type
    declaration_not_a_signature,
    // the class cannot be constructed from what dicxx_inject says
    declared_constructor_missing,
    // the parameter types of dicxx_inject are not the types of the data members of the aggregate
    declared_members_differ,
    // the class cannot be constructed from any number of arguments
    no_public_constructor,
    // the class can be constructed from several numbers of arguments
    several_constructors,
    // The class has a constructor that takes an argument as it is, a constructor template or one
    // with an ellipsis. It is chosen before a constructor with as many parameters, and it may take
    // fewer arguments as well and is then not told from a constructor: none is read.
    constructor_template,
    // The class declares nothing, and DICXX_CONSTRUCTOR_DETECTION is not defined: no constructor
    // is looked for.
    constructor_not_declared,
};

// constructs reports whether a Construction is a way to construct, and no reason why there is
// none.
constexpr bool constructs(Construction how) noexcept {
    return how == Construction::declared || how == Construction::aggregate || how == Construction::constructor;
}

// acceptable_list reports whether every parameter of a list can receive a component.
template <class Params> inline constexpr bool acceptable_list = false;
template <class... Ps> inline constexpr bool acceptable_list<TypeList<Ps...>> = (acceptable_parameter<Ps>() && ...);

template <class T, class Params> inline constexpr bool constructible_from_parameters = false;
template <class T, class... Ps>
inline constexpr bool constructible_from_parameters<T, TypeList<Ps...>> = requires(void* component) { T(pass_argument<Ps>(component)...); };

template <class T> using parameter_indices_t = std::make_index_sequence<constructor_search<T>.parameters>;
// read_parameters_t is the list of the parameter types of the one constructor that was found.
template <class T> using read_parameters_t = typename ReadParameters<T, parameter_indices_t<T>>::type;

template <class T> consteval Construction choose_construction() {
    if constexpr (!std::is_class_v<T>) {
        return Construction::not_a_class;
    } else if constexpr (std::is_abstract_v<T>) {
        return Construction::abstract_type;
    } else if constexpr (declares_injection<T>) {
        using Declared = DeclaredSignature<typename T::dicxx_inject>;
        if constexpr (!Declared::is_signature) {
            return Construction::declaration_not_a_signature;
        } else if constexpr (std::is_aggregate_v<T>) {
            if constexpr (aggregate_with_bases<T>) {
                return Construction::aggregate_with_bases;
            } else {
                return names_the_members<typename Declared::Params, members_t<T>> ? Construction::declared
                                                                                   : Construction::declared_members_differ;
            }
        } else if constexpr (!acceptable_list<typename Declared::Params>) {
            // check_parameters says which parameter cannot receive a component, and why
            return Construction::declared;
        } else if constexpr (!constructible_from_parameters<T, typename Declared::Params>) {
            return Construction::declared_constructor_missing;
        } else {
            return Construction::declared;
        }
    } else if constexpr (std::is_aggregate_v<T>) {
        return aggregate_with_bases<T> ? Construction::aggregate_with_bases : Construction::aggregate;
    } else {
#if !defined(DICXX_CONSTRUCTOR_DETECTION)
        return Construction::constructor_not_declared;
#else
        if constexpr (constructor_search<T>.readable > 1) {
            return Construction::several_constructors;
        } else if constexpr (constructor_search<T>.readable == 0) {
            return constructor_search<T>.templates > 0 ? Construction::constructor_template : Construction::no_public_constructor;
        } else if constexpr (constructor_search<T>.templates > 0) {
            // What takes an argument as it is, a constructor template or an ellipsis, may take
            // fewer arguments as well: with an empty pack, with a default argument, with nothing
            // for the ellipsis. The one number of arguments that converts every argument may be
            // that, and no constructor: nothing is read beside it.
            return Construction::constructor_template;
        } else if constexpr (!acceptable_list<read_parameters_t<T>>) {
            // check_parameters says which parameter cannot receive a component, and why
            return Construction::constructor;
        } else if constexpr (!constructible_from_parameters<T, read_parameters_t<T>>) {
            // A parameter is not what it was read as: a reference to a pointer that is not const
            // reads as the pointer by value.
            return Construction::no_public_constructor;
        } else {
            return Construction::constructor;
        }
#endif
    }
}

template <class T> inline constexpr Construction construction_of = choose_construction<T>();

// ConstructionParameters says what is passed to construct a T: the types of the parameters of
// its constructor, or of its data members, and the names of the components they receive.
template <class T, Construction How = construction_of<T>> struct ConstructionParameters;
template <class T> struct ConstructionParameters<T, Construction::declared> {
    using Params = typename DeclaredSignature<typename T::dicxx_inject>::Params;
    static consteval std::span<const char* const> names() {
        return std::span<const char* const>(DeclaredSignature<typename T::dicxx_inject>::names);
    }
};
template <class T> struct ConstructionParameters<T, Construction::aggregate> {
    using Params = members_t<T>;
    static consteval std::span<const char* const> names() { return no_names<Params::size>(); }
};
template <class T> struct ConstructionParameters<T, Construction::constructor> {
    using Params = read_parameters_t<T>;
    static consteval std::span<const char* const> names() { return no_names<Params::size>(); }
};

// explicit_forms is what every message about a constructor that cannot be read ends with.
inline constexpr std::string_view explicit_forms =
    ": declare the constructor to use in the class, 'using dicxx_inject = void(Config&, Logger&);' with its own "
    "parameter types, or bind the type with constructor_with<T, Parameters...>() or with a function";

// detection_form is the last way on for a class that declares nothing: the search for its
// constructor, which is asked for because of what it cannot see.
inline constexpr std::string_view detection_form =
    ". DICXX_CONSTRUCTOR_DETECTION, defined before the first header of the library in every translation unit, lets the "
    "library look for the constructor instead: docs/reflection.md, \"What the detection cannot see\", says what it does "
    "not find";

template <class T> consteval Diagnostic construction_defect() {
    switch (construction_of<T>) {
    case Construction::abstract_type:
        return diagnostic(type_name<T>(), " is abstract and cannot be constructed: bind an implementation of it");
    case Construction::not_a_class:
        return diagnostic(type_name<T>(), " is not a class: bind it with a value or with a function");
    case Construction::aggregate_with_bases:
        return diagnostic(type_name<T>(), " is an aggregate with base classes: give it a constructor, or bind it with a "
                                          "function");
    case Construction::declaration_not_a_signature:
        return diagnostic(type_name<T>(), " declares dicxx_inject, which must be a function type with the parameter types of "
                                          "the constructor to use: 'using dicxx_inject = void(Config&, Logger&);'");
    case Construction::declared_constructor_missing:
        return diagnostic(type_name<T>(), " declares with dicxx_inject a constructor that it does not have: it cannot be "
                                          "constructed from components with a call of the parameter types that the alias "
                                          "names");
    case Construction::declared_members_differ:
        return diagnostic(type_name<T>(), " is an aggregate, and the parameter types of its dicxx_inject are not the types "
                                          "of its data members in the order of their declaration");
    case Construction::no_public_constructor:
        return diagnostic(type_name<T>(), " has no public constructor that components could be passed to and that is found "
                                          "without static reflection, which is the one that takes up to ",
                          decimal(constructor_parameters_max), " components by reference, by pointer or as copies",
                          explicit_forms);
    case Construction::several_constructors:
        return diagnostic(type_name<T>(), " has several constructors, or one with default arguments, and without static "
                                          "reflection nothing says which to use",
                          explicit_forms);
    case Construction::constructor_template:
        return diagnostic(type_name<T>(), " has a constructor that takes an argument of any type, a constructor template or "
                                          "one with an ellipsis, and without static reflection the constructors of such a "
                                          "class are not read",
                          explicit_forms);
    case Construction::constructor_not_declared:
        return diagnostic(type_name<T>(), " does not say how it is constructed, and without static reflection the library "
                                          "reads no constructor that is not declared to it",
                          explicit_forms, detection_form);
    case Construction::declared:
    case Construction::aggregate:
    case Construction::constructor:
        break;
    }
    return diagnostic(type_name<T>(), " can be constructed");
}

// constructible_from_components reports whether constructor<T>() compiles: there is a way to
// construct a T, and every parameter can receive a component.
template <class T> consteval bool constructible_from_components() {
    if constexpr (constructs(construction_of<T>)) {
        return acceptable_list<typename ConstructionParameters<T>::Params>;
    } else {
        return false;
    }
}

}  // namespace dicxx::detail
