// What the library reads from declarations by static reflection: the parameters of functions,
// call operators and constructors, the data members of aggregates, and annotations.
//
// Without static reflection (DICXX_REFLECTION is 0) detail/reflect_classic.hpp takes its place.
#pragma once

#include "dicxx/detail/config.hpp"

#if !DICXX_REFLECTION
#include "dicxx/detail/reflect_classic.hpp"
#else

#include <cstdint>
#include <meta>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dicxx/annotations.hpp"
#include "dicxx/detail/text.hpp"

namespace dicxx::detail {

// TypeList carries a pack of types as one type, so that a list computed by reflection can be
// matched by an ordinary partial specialisation.
template <class... Ts> struct TypeList {
    static constexpr std::size_t size = sizeof...(Ts);
};

// Enumerators lists the enumerators of an enumeration: their values and their identifiers.
template <class E> struct Enumerators {
    std::span<const E> values;
    std::span<const char* const> names;
};

template <class E> consteval Enumerators<E> describe_enumerators() {
    std::vector<E> values;
    std::vector<const char*> names;
    for (std::meta::info enumerator : std::meta::enumerators_of(^^E)) {
        values.push_back(std::meta::extract<E>(enumerator));
        names.push_back(std::define_static_string(std::meta::identifier_of(enumerator)));
    }
    return Enumerators<E>{std::define_static_array(values), std::define_static_array(names)};
}

template <class E> inline constexpr Enumerators<E> enumerators = describe_enumerators<E>();

// enumerator_name returns the identifier of the first enumerator that has the value, or the empty
// text when the value is that of none.
template <class E> constexpr std::string_view enumerator_name(E value) {
    const Enumerators<E>& all = enumerators<E>;
    for (std::size_t i = 0; i < all.values.size(); ++i) {
        if (all.values[i] == value) {
            return std::string_view(all.names[i]);
        }
    }
    return std::string_view();
}

// name_annotation returns the text of the dicxx::named annotation of an entity, or the empty text.
//
// The absence of a name is not a null pointer: code that runs during constant evaluation must not
// compare addresses of static objects, not even with nullptr (see TypeId).
consteval const char* name_annotation(std::meta::info entity) {
    for (std::meta::info annotation : std::meta::annotations_of_with_type(entity, ^^::dicxx::named)) {
        return std::meta::extract<::dicxx::named>(annotation).value;
    }
    return std::define_static_string(std::string_view());
}

consteval bool has_inject_annotation(std::meta::info entity) {
    return !std::meta::annotations_of_with_type(entity, ^^::dicxx::inject_t).empty();
}

// parameter_list_of reflects TypeList<P...> for the parameters of a function or constructor.
consteval std::meta::info parameter_list_of(std::meta::info function) {
    std::vector<std::meta::info> types;
    for (std::meta::info parameter : std::meta::parameters_of(function)) {
        types.push_back(std::meta::type_of(parameter));
    }
    return std::meta::substitute(^^TypeList, types);
}

// parameter_names_of lists the dicxx::named annotations of the parameters, the empty text where
// there is none.
consteval std::span<const char* const> parameter_names_of(std::meta::info function) {
    std::vector<const char*> names;
    for (std::meta::info parameter : std::meta::parameters_of(function)) {
        names.push_back(name_annotation(parameter));
    }
    return std::define_static_array(names);
}

consteval std::vector<std::meta::info> data_members_of(std::meta::info type) {
    return std::meta::nonstatic_data_members_of(type, std::meta::access_context::unchecked());
}

// member_list_of reflects TypeList<M...> for the data members of a class, in declaration order.
consteval std::meta::info member_list_of(std::meta::info type) {
    std::vector<std::meta::info> types;
    for (std::meta::info member : data_members_of(type)) {
        types.push_back(std::meta::type_of(member));
    }
    return std::meta::substitute(^^TypeList, types);
}

consteval std::span<const char* const> member_names_of(std::meta::info type) {
    std::vector<const char*> names;
    for (std::meta::info member : data_members_of(type)) {
        names.push_back(name_annotation(member));
    }
    return std::define_static_array(names);
}

// CallOperator is what a class type offers to be called with.
struct CallOperator {
    // function is the call operator when there is exactly one that is not a template.
    std::meta::info function;
    std::size_t functions;
    bool has_template;
};

consteval CallOperator call_operator_of(std::meta::info type) {
    CallOperator out{std::meta::info{}, 0, false};
    for (std::meta::info member : std::meta::members_of(type, std::meta::access_context::unchecked())) {
        if (std::meta::is_function(member) && std::meta::is_operator_function(member) &&
            std::meta::operator_of(member) == std::meta::operators::op_parentheses) {
            out.function = member;
            ++out.functions;
        } else if (std::meta::is_function_template(member) && std::meta::is_operator_function_template(member) &&
                   std::meta::operator_of(member) == std::meta::operators::op_parentheses) {
            out.has_template = true;
        }
    }
    return out;
}

// Construction says how an object of a class type is made from components.
enum class Construction : std::uint8_t {
    // by the constructor in ConstructionChoice::constructor
    constructor,
    // by aggregate initialisation, one component per data member
    aggregate,
    // by the constructor that the class declares with the member alias dicxx_inject, which is in
    // ConstructionChoice::constructor
    declared,
    // the following are the reasons why there is no way
    abstract_type,
    no_public_constructor,
    several_constructors,
    several_marked_constructors,
    aggregate_with_bases,
    not_a_class,
    // dicxx_inject is no function type
    declaration_not_a_signature,
    // no public constructor is declared with exactly the parameter types of dicxx_inject
    declared_constructor_missing,
    // the parameter types of dicxx_inject are not the types of the data members of the aggregate
    declared_members_differ,
};

struct ConstructionChoice {
    Construction how;
    std::meta::info constructor;
};

// choose_construction applies the rule: the constructor annotated with dicxx::inject; else, for an
// aggregate, its data members; else the only public constructor that is not a copy or move
// constructor, not deleted and not a template.
consteval ConstructionChoice choose_construction(std::meta::info type) {
    if (!std::meta::is_class_type(type)) {
        return {Construction::not_a_class, std::meta::info{}};
    }
    if (std::meta::is_abstract_type(type)) {
        return {Construction::abstract_type, std::meta::info{}};
    }
    std::vector<std::meta::info> usable;
    std::vector<std::meta::info> marked;
    for (std::meta::info member : std::meta::members_of(type, std::meta::access_context::unchecked())) {
        if (!std::meta::is_constructor(member)) {
            continue;
        }
        if (std::meta::is_copy_constructor(member) || std::meta::is_move_constructor(member) ||
            std::meta::is_deleted(member) || !std::meta::is_public(member)) {
            continue;
        }
        usable.push_back(member);
        if (has_inject_annotation(member)) {
            marked.push_back(member);
        }
    }
    if (marked.size() > 1) {
        return {Construction::several_marked_constructors, std::meta::info{}};
    }
    if (marked.size() == 1) {
        return {Construction::constructor, marked[0]};
    }
    if (std::meta::is_aggregate_type(type)) {
        if (!std::meta::bases_of(type, std::meta::access_context::unchecked()).empty()) {
            return {Construction::aggregate_with_bases, std::meta::info{}};
        }
        return {Construction::aggregate, std::meta::info{}};
    }
    if (usable.size() == 1) {
        return {Construction::constructor, usable[0]};
    }
    if (usable.empty()) {
        return {Construction::no_public_constructor, std::meta::info{}};
    }
    return {Construction::several_constructors, std::meta::info{}};
}

// constructor_taking returns the public constructor of a class that is declared with exactly the
// given parameter types, or the null reflection when there is none.
// adjusted_parameter is the type of a parameter as it is in the type of a function: a parameter
// declared const int is one of type int, an array is a pointer and a function is a pointer to it.
// A reference stays what it is.
consteval std::meta::info adjusted_parameter(std::meta::info type) {
    type = std::meta::dealias(type);
    return std::meta::is_reference_type(type) ? type : std::meta::decay(type);
}

consteval std::meta::info constructor_taking(std::meta::info type, std::vector<std::meta::info> parameters) {
    for (std::meta::info& parameter : parameters) {
        parameter = adjusted_parameter(parameter);
    }
    for (std::meta::info member : std::meta::members_of(type, std::meta::access_context::unchecked())) {
        if (!std::meta::is_constructor(member) || std::meta::is_deleted(member) || !std::meta::is_public(member)) {
            continue;
        }
        const std::vector<std::meta::info> declared = std::meta::parameters_of(member);
        if (declared.size() != parameters.size()) {
            continue;
        }
        bool same = true;
        for (std::size_t i = 0; i < declared.size(); ++i) {
            same = same && adjusted_parameter(std::meta::type_of(declared[i])) == parameters[i];
        }
        if (same) {
            return member;
        }
    }
    return std::meta::info{};
}

// qualified_name_of names a function with the namespaces and classes around it.
consteval const char* qualified_name_of(std::meta::info entity) {
    std::string out = text(std::meta::has_identifier(entity) ? std::meta::identifier_of(entity)
                                                             : std::meta::display_string_of(entity));
    std::meta::info at = entity;
    while (std::meta::has_parent(at)) {
        at = std::meta::parent_of(at);
        if (at == ^^::) {
            break;
        }
        std::string outer = text(std::meta::has_identifier(at) ? std::meta::identifier_of(at) : std::string_view("(anonymous)"));
        out = outer + "::" + out;
    }
    return std::define_static_string(out);
}

}  // namespace dicxx::detail

#endif  // DICXX_REFLECTION
