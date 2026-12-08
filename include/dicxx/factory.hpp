// Assisted injection: a component that is a function, which makes a new value on every call from
// what its caller passes and from components.
#pragma once

#include "dicxx/version.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <source_location>
#include <tuple>
#include <type_traits>
#include <utility>

#include "dicxx/functoid.hpp"

namespace dicxx {

// assisted_at says, for every parameter of a factory's signature in order, the position of the
// constructor parameter that receives it. It is needed when the types do not say it: when a type
// occurs more than once.
template <std::size_t... Positions> struct AssistedAt {};
template <std::size_t... Positions> inline constexpr AssistedAt<Positions...> assisted_at{};

namespace detail {

// FactorySource says where a parameter of the constructor comes from.
struct FactorySource {
    // assisted: from the caller of the factory; otherwise from a component
    bool assisted;
    // the position among the parameters of the factory, or among the components
    std::size_t index;
};

enum class FactoryDefect : std::uint8_t {
    none,
    // a type occurs more than once among the parameters of the factory
    repeated_in_factory,
    // a type of the factory occurs more than once among the parameters of the constructor
    repeated_in_constructor,
    // the constructor has no parameter of a type of the factory
    absent_in_constructor,
    // the number of positions is not the number of parameters of the factory
    wrong_number_of_positions,
    // a position is not one of a parameter of the constructor, or is given twice
    invalid_position,
};

template <std::size_t N> struct FactoryMatch {
    FactoryDefect defect = FactoryDefect::none;
    std::array<FactorySource, N> sources{};
    // the number of parameters of the constructor that are components
    std::size_t components = 0;
};

template <class Signature> struct FactorySignature;
template <class R, class... As> struct FactorySignature<R(As...)> {
    using Result = R;
    using Given = TypeList<As...>;
};

// number_components gives every parameter that the caller does not supply the next component.
template <std::size_t N> consteval FactoryMatch<N> number_components(FactoryMatch<N> match) {
    for (FactorySource& source : match.sources) {
        if (!source.assisted) {
            source.index = match.components++;
        }
    }
    return match;
}

// match_by_type feeds a parameter of the factory to the constructor parameter of the same type,
// qualifiers and references apart. Every such type must occur once on both sides.
template <class... Ps, class... As> consteval FactoryMatch<sizeof...(Ps)> match_by_type(TypeList<Ps...>, TypeList<As...>) {
    constexpr std::size_t n = sizeof...(Ps);
    constexpr std::size_t m = sizeof...(As);
    FactoryMatch<n> match;
    // same[i][j]: parameter i of the constructor has the type of parameter j of the factory
    std::array<std::array<bool, m>, n> same{};
    {
        std::size_t i = 0;
        [[maybe_unused]] auto row = [&]<class P>() {
            same[i++] = {std::is_same_v<std::remove_cvref_t<P>, std::remove_cvref_t<As>>...};
        };
        (row.template operator()<Ps>(), ...);
    }
    std::array<std::array<bool, m>, m> same_given{};
    {
        std::size_t j = 0;
        [[maybe_unused]] auto row = [&]<class A>() {
            same_given[j++] = {std::is_same_v<std::remove_cvref_t<A>, std::remove_cvref_t<As>>...};
        };
        (row.template operator()<As>(), ...);
    }
    for (std::size_t j = 0; j < m; ++j) {
        for (std::size_t other = 0; other < m; ++other) {
            if (other != j && same_given[j][other]) {
                match.defect = FactoryDefect::repeated_in_factory;
                return match;
            }
        }
        std::size_t hits = 0;
        for (std::size_t i = 0; i < n; ++i) {
            if (same[i][j]) {
                ++hits;
                match.sources[i] = FactorySource{true, j};
            }
        }
        if (hits != 1) {
            match.defect = hits == 0 ? FactoryDefect::absent_in_constructor : FactoryDefect::repeated_in_constructor;
            return match;
        }
    }
    return number_components(match);
}

template <std::size_t N, std::size_t M, std::size_t... Positions> consteval FactoryMatch<N> match_by_position() {
    FactoryMatch<N> match;
    constexpr std::size_t given = sizeof...(Positions);
    if (given != M) {
        match.defect = FactoryDefect::wrong_number_of_positions;
        return match;
    }
    const std::array<std::size_t, given> positions{Positions...};
    for (std::size_t j = 0; j < given; ++j) {
        if (positions[j] >= N || match.sources[positions[j]].assisted) {
            match.defect = FactoryDefect::invalid_position;
            return match;
        }
        match.sources[positions[j]] = FactorySource{true, j};
    }
    return number_components(match);
}

consteval std::string_view describe(FactoryDefect defect) {
    switch (defect) {
    case FactoryDefect::repeated_in_factory:
        return "dicxx: the signature of the factory takes a type more than once: say with dicxx::assisted_at<...> which "
               "parameter of the constructor receives each";
    case FactoryDefect::repeated_in_constructor:
        return "dicxx: the constructor takes a type of the factory's signature more than once: say with "
               "dicxx::assisted_at<...> which parameter receives it";
    case FactoryDefect::absent_in_constructor:
        return "dicxx: the constructor has no parameter of a type that the factory's signature takes";
    case FactoryDefect::wrong_number_of_positions:
        return "dicxx: dicxx::assisted_at<...> needs one position for every parameter of the factory's signature";
    case FactoryDefect::invalid_position:
        return "dicxx: a position of dicxx::assisted_at<...> is not one of a parameter of the constructor, or is given twice";
    case FactoryDefect::none:
        break;
    }
    return "dicxx: the factory is fine";
}

// factory_argument yields the argument for parameter I of the constructor: what the caller of the
// factory gave, or a component.
template <std::size_t I, class P, auto Match, class Given> decltype(auto) factory_argument(Given& given, void* const* components) {
    if constexpr (Match.sources[I].assisted) {
        return std::get<Match.sources[I].index>(std::move(given));
    } else if constexpr (ParameterTraits<P>::by_value) {
        // The component itself, not a copy of it: the argument is forwarded once more before it
        // reaches the constructor, and the parameter makes the one copy there.
        using Component = typename ParameterTraits<P>::Component;
        return static_cast<const Component&>(*static_cast<const Component*>(components[Match.sources[I].index]));
    } else {
        return pass_argument<P>(components[Match.sources[I].index]);
    }
}

// check_component holds a parameter of the constructor that is a component to the rules of every
// provider. What the caller of the factory supplies is not a component and may have any type.
template <std::size_t I, class P, auto Match> consteval bool check_component() {
    if constexpr (Match.sources[I].assisted) {
        return true;
    } else {
        return check_parameter<P>();
    }
}
template <auto Match, class... Ps, std::size_t... Is>
consteval bool check_components(TypeList<Ps...>, std::index_sequence<Is...>) {
    return (check_component<Is, Ps, Match>() && ...);
}

// FactoryCall makes the std::function. Target says how the value is made from the arguments.
template <class Target, class R, class Params, class Given, auto Match, class Indices> struct FactoryCall;
template <class Target, class R, class... Ps, class... As, auto Match, std::size_t... Is>
struct FactoryCall<Target, R, TypeList<Ps...>, TypeList<As...>, Match, std::index_sequence<Is...>> {
    static bool call(const ProviderState* state, const Invocation& invocation, void* result) {
        std::array<void*, Match.components> components{};
        for (std::size_t i = 0; i < Match.components; ++i) {
            components[i] = invocation.arguments[i];
        }
        ::new (result) std::function<R(As...)>([components, state](As... given) -> R {
            std::tuple<As&&...> arguments(std::forward<As>(given)...);
            return Target::make(state, factory_argument<Is, Ps, Match>(arguments, components.data())...);
        });
        return true;
    }
};

template <class Callable> struct CallTarget {
    template <class... Xs> static decltype(auto) make(const ProviderState* state, Xs&&... arguments) {
        return static_cast<const StateOf<Callable>*>(state)->value(std::forward<Xs>(arguments)...);
    }
};

template <class T, bool Aggregate> struct ConstructTarget {
    template <class... Xs> static T make(const ProviderState*, Xs&&... arguments) {
        if constexpr (Aggregate) {
            return T{std::forward<Xs>(arguments)...};
        } else {
            return T(std::forward<Xs>(arguments)...);
        }
    }
};

// component_params lists the parameters of the constructor that are components.
template <std::size_t N> constexpr std::vector<Param> component_params(const std::vector<Param>& all, const FactoryMatch<N>& match) {
    std::vector<Param> out;
    for (std::size_t i = 0; i < N; ++i) {
        if (!match.sources[i].assisted) {
            out.push_back(all[i]);
        }
    }
    return out;
}

template <class Signature, class Target, class Params, auto Match>
constexpr auto make_factory(std::span<const char* const> names, std::string name, std::source_location origin,
                            Rc<ProviderState> state) {
    using Traits = FactorySignature<Signature>;
    static_assert(Match.defect == FactoryDefect::none, describe(Match.defect));
    static_assert(check_components<Match>(Params{}, indices_t<Params>{}));
    using Call = FactoryCall<Target, typename Traits::Result, Params, typename Traits::Given, Match, indices_t<Params>>;
    return Functoid<std::function<Signature>>(Provider(component_params(describe_parameters(Params{}, names), Match),
                                                       type_id<std::function<Signature>>(), "factory of " + name, origin,
                                                       &Call::call, std::move(state)));
}

template <class Params, class Given, class Positions> struct MatchOf;
template <class... Ps, class... As> struct MatchOf<TypeList<Ps...>, TypeList<As...>, void> {
    static constexpr auto value = match_by_type(TypeList<Ps...>{}, TypeList<As...>{});
};
template <class... Ps, class... As, std::size_t... Positions>
struct MatchOf<TypeList<Ps...>, TypeList<As...>, AssistedAt<Positions...>> {
    static constexpr auto value = match_by_position<sizeof...(Ps), sizeof...(As), Positions...>();
};

template <class Signature, class Positions, class Callable>
constexpr auto factory_from_callable(Callable constructor, std::source_location origin) {
    static_assert(std::is_class_v<Callable> || FunctionPointerTraits<Callable>::is_function_pointer,
                  "dicxx: a factory is made from a closure, a function object or a pointer to a function");
    using Given = typename FactorySignature<Signature>::Given;
    if constexpr (FunctionPointerTraits<Callable>::is_function_pointer) {
        using Params = typename FunctionPointerTraits<Callable>::Params;
        auto made = make_factory<Signature, CallTarget<Callable>, Params, MatchOf<Params, Given, Positions>::value>(
            no_names<Params::size>(), text(type_name<Callable>()), origin, Rc<StateOf<Callable>>::make(constructor));
        // as in functoid(pointer): the pointer is looked at only when the program runs
        if !consteval {
            if (constructor == nullptr) {
                return Functoid<std::function<Signature>>(made.provider().with_defect(text(null_function)));
            }
        }
        return made;
    } else {
#if DICXX_REFLECTION
        static constexpr CallOperator op = call_operator_of(^^Callable);
        static_assert(op.functions == 1 && (std::meta::is_const(op.function) || std::meta::is_static_member(op.function)),
                      "dicxx: the function of a factory needs exactly one call operator, which is const and not a template");
        using Params = [:parameter_list_of(op.function):];
        return make_factory<Signature, CallTarget<Callable>, Params, MatchOf<Params, Given, Positions>::value>(
            parameter_names_of(op.function), text(type_name<Callable>()), origin,
            Rc<StateOf<Callable>>::make(std::move(constructor)));
#else
        static constexpr CallOperatorKind kind = call_operator_kind<Callable>();
        static_assert(kind == CallOperatorKind::readable,
                      "dicxx: the function of a factory needs exactly one call operator, which is const and not a template");
        if constexpr (kind == CallOperatorKind::readable) {
            using Params = typename call_operator_t<Callable>::Params;
            return make_factory<Signature, CallTarget<Callable>, Params, MatchOf<Params, Given, Positions>::value>(
                no_names<Params::size>(), text(type_name<Callable>()), origin, Rc<StateOf<Callable>>::make(std::move(constructor)));
        }
#endif
    }
}

template <class Signature, class T, class Positions> constexpr auto factory_from_class(std::source_location origin) {
    using Given = typename FactorySignature<Signature>::Given;
#if DICXX_REFLECTION
    static constexpr Construction how = construction_of<T>.how;
    if constexpr (how == Construction::constructor) {
        static constexpr std::meta::info chosen = construction_of<T>.constructor;
        using Params = [:parameter_list_of(chosen):];
        return make_factory<Signature, ConstructTarget<T, false>, Params, MatchOf<Params, Given, Positions>::value>(
            parameter_names_of(chosen), text(type_name<T>()), origin, {});
    } else if constexpr (how == Construction::aggregate) {
        using Members = [:member_list_of(^^T):];
        return make_factory<Signature, ConstructTarget<T, true>, Members, MatchOf<Members, Given, Positions>::value>(
            member_names_of(^^T), text(type_name<T>()), origin, {});
    } else if constexpr (how == Construction::declared) {
        using Params = typename DeclaredSignature<typename T::dicxx_inject>::Params;
        return make_factory<Signature, ConstructTarget<T, std::is_aggregate_v<T>>, Params,
                            MatchOf<Params, Given, Positions>::value>(declared_names<T>(), text(type_name<T>()), origin, {});
    } else {
        static_assert(false, construction_defect<T>());
    }
#else
    static constexpr Construction how = construction_of<T>;
    if constexpr (constructs(how)) {
        using Params = typename ConstructionParameters<T>::Params;
        return make_factory<Signature, ConstructTarget<T, std::is_aggregate_v<T>>, Params,
                            MatchOf<Params, Given, Positions>::value>(ConstructionParameters<T>::names(), text(type_name<T>()),
                                                                      origin, {});
    } else {
        static_assert(false, construction_defect<T>());
    }
#endif
}

}  // namespace detail

// factory<R(Args...)>(constructor) is the functoid of a std::function<R(Args...)> that makes a new
// value on every call: assisted injection.
//
//     using LetterWriter = std::function<Letter(std::string recipient)>;
//
//     Letter write(Greeter& greeter, std::string recipient);
//
//     make<LetterWriter>().from(factory<Letter(std::string)>(&write))
//
// The parameters of the signature are supplied by whoever calls the function. Every other
// parameter of the constructor is a dependency of the factory itself: it is declared to the
// planner and resolved once, when the factory is made. The values a factory makes belong to its
// caller; the locator neither shares nor destroys them. The function must not be called after the
// locator that made it has ended.
//
// By default a parameter of the signature feeds the constructor parameter of the same type,
// qualifiers and references apart, which requires every such type to occur once on both sides.
// Otherwise give dicxx::assisted_at<...>: one position of a constructor parameter per parameter of
// the signature.
template <class Signature, class Callable>
constexpr Functoid<std::function<Signature>> factory(Callable constructor,
                                                     std::source_location origin = std::source_location::current()) {
    return detail::factory_from_callable<Signature, void, Callable>(std::move(constructor), origin);
}
template <class Signature, class Callable, std::size_t... Positions>
constexpr Functoid<std::function<Signature>> factory(Callable constructor, AssistedAt<Positions...>,
                                                     std::source_location origin = std::source_location::current()) {
    return detail::factory_from_callable<Signature, AssistedAt<Positions...>, Callable>(std::move(constructor), origin);
}

// factory_of<R(Args...), T>() is the factory that constructs a T: with the constructor that
// constructor<T>() would use, or member by member for an aggregate.
template <class Signature, class T>
constexpr Functoid<std::function<Signature>> factory_of(std::source_location origin = std::source_location::current()) {
    return detail::factory_from_class<Signature, T, void>(origin);
}
template <class Signature, class T, std::size_t... Positions>
constexpr Functoid<std::function<Signature>> factory_of(AssistedAt<Positions...>,
                                                        std::source_location origin = std::source_location::current()) {
    return detail::factory_from_class<Signature, T, AssistedAt<Positions...>>(origin);
}

}  // namespace dicxx
