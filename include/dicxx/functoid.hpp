// Functoid: a computation of an X together with the list of components it needs, with the type of
// what it produces known to the compiler. It is what a binding is made of.
//
// The planner reads the dependencies of a functoid and never runs it, so every dependency is
// declared: a functoid cannot ask for a component while it runs. That is why functoids compose as
// an applicative (map, map2, zip, ap, flat_ap) and there is no flat-map.
//
// A functoid is obtained from an ordinary function, closure or class. Static reflection reads the
// signature: any number of parameters, their types, and their dicxx::named annotations. The call
// is generated for that signature; nothing is looked up or converted at run time.
//
// Without static reflection (DICXX_REFLECTION is 0) the signature is read by template argument
// deduction and the constructor of a class by trying, and there are no annotations:
// detail/reflect_classic.hpp and detail/construction_classic.hpp say what is read and what a class
// declares instead.
#pragma once

#include "dicxx/version.hpp"

#if DICXX_REFLECTION
#include <meta>
#endif
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#if !DICXX_REFLECTION
#include "dicxx/detail/construction_classic.hpp"
#endif
#include "dicxx/detail/injection.hpp"
#include "dicxx/detail/reflect.hpp"
#include "dicxx/provider.hpp"

namespace dicxx {

template <class X> class Functoid;

namespace detail {

template <class T> struct IsFunctoid : std::false_type {};
template <class X> struct IsFunctoid<Functoid<X>> : std::true_type {};

// forwarded_t is how a produced X is handed to the next step of a composition.
template <class X>
using forwarded_t = std::conditional_t<std::is_lvalue_reference_v<X>, X, std::add_rvalue_reference_t<std::remove_cv_t<X>>>;

// ---- calls generated per signature ----

#if DICXX_REFLECTION

template <std::meta::info Function, class Params, class Indices> struct FunctionCall;
template <std::meta::info Function, class... Ps, std::size_t... Is>
struct FunctionCall<Function, TypeList<Ps...>, std::index_sequence<Is...>> {
    static bool call(const ProviderState*, const Invocation& invocation, void* result) {
        return emplace_result(invocation, result, [&]() -> decltype(auto) {
            return [:Function:](pass_argument<Ps>(invocation.arguments[Is])...);
        });
    }
};

#else

// FunctionCall calls the function that a constant pointer points to: the pointer is a template
// argument, so the compiler knows the function.
template <auto Function, class Params, class Indices> struct FunctionCall;
template <auto Function, class... Ps, std::size_t... Is>
struct FunctionCall<Function, TypeList<Ps...>, std::index_sequence<Is...>> {
    static bool call(const ProviderState*, const Invocation& invocation, void* result) {
        return emplace_result(invocation, result, [&]() -> decltype(auto) {
            return Function(pass_argument<Ps>(invocation.arguments[Is])...);
        });
    }
};

#endif

template <class Callable, class Params, class Indices> struct ObjectCall;
template <class Callable, class... Ps, std::size_t... Is>
struct ObjectCall<Callable, TypeList<Ps...>, std::index_sequence<Is...>> {
    static bool call(const ProviderState* state, const Invocation& invocation, void* result) {
        const Callable& callable = static_cast<const StateOf<Callable>*>(state)->value;
        return emplace_result(invocation, result, [&]() -> decltype(auto) {
            return callable(pass_argument<Ps>(invocation.arguments[Is])...);
        });
    }
};

// SignatureCall calls a callable with the parameter types of a declared signature and produces the
// declared result.
template <class Callable, class Result, class Params, class Indices> struct SignatureCall;
template <class Callable, class Result, class... Ps, std::size_t... Is>
struct SignatureCall<Callable, Result, TypeList<Ps...>, std::index_sequence<Is...>> {
    static bool call(const ProviderState* state, const Invocation& invocation, void* result) {
        const Callable& callable = static_cast<const StateOf<Callable>*>(state)->value;
        return emplace_result(invocation, result, [&]() -> Result {
            return callable(pass_argument<Ps>(invocation.arguments[Is])...);
        });
    }
};

template <class Signature> struct SignatureTraits {
    static constexpr bool is_signature = false;
};
template <class R, class... Ps> struct SignatureTraits<R(Ps...)> {
    static constexpr bool is_signature = true;
    using Result = R;
    using Params = TypeList<Ps...>;
    template <class Callable>
    static constexpr bool callable_with = requires(const Callable& callable, void* component) {
        { callable(pass_argument<Ps>(component)...) } -> std::convertible_to<R>;
    };
};
template <class R, class... Ps> struct SignatureTraits<R(Ps...) noexcept> : SignatureTraits<R(Ps...)> {};

template <class T, class... Ps>
inline constexpr bool constructible_with = requires(void* component) { T(pass_argument<Ps>(component)...); };

template <class T, bool Aggregate, class Params, class Indices> struct ConstructCall;
template <class T, bool Aggregate, class... Ps, std::size_t... Is>
struct ConstructCall<T, Aggregate, TypeList<Ps...>, std::index_sequence<Is...>> {
    static bool call(const ProviderState*, const Invocation& invocation, void* result) {
        if constexpr (Aggregate) {
            ::new (result) T{pass_argument<Ps>(invocation.arguments[Is])...};
        } else {
            ::new (result) T(pass_argument<Ps>(invocation.arguments[Is])...);
        }
        return true;
    }
};

template <class V> struct ValueCall {
    static bool call(const ProviderState* state, const Invocation&, void* result) {
        ::new (result) V(static_cast<const StateOf<V>*>(state)->value);
        return true;
    }
};

template <class T> struct ReferenceCall {
    static bool call(const ProviderState* state, const Invocation&, void* result) {
        ::new (result) T*(static_cast<const StateOf<T*>*>(state)->value);
        return true;
    }
};

template <class T> struct IdentityCall {
    static bool call(const ProviderState*, const Invocation& invocation, void* result) {
        ::new (result) T*(static_cast<T*>(invocation.arguments[0]));
        return true;
    }
};

// ---- compositions ----

template <class G> struct MapState final : ProviderState {
    ProviderCall inner;
    Rc<ProviderState> inner_state;
    G g;
    constexpr MapState(ProviderCall inner_call, Rc<ProviderState> state, G function)
        : inner(inner_call), inner_state(std::move(state)), g(std::move(function)) {}
};

template <class X, class G> struct MapCall {
    static bool call(const ProviderState* state, const Invocation& invocation, void* result) {
        const auto& s = *static_cast<const MapState<G>*>(state);
        Temporary<X> value;
        if (!s.inner(s.inner_state.get(), invocation, value.storage())) {
            return false;
        }
        value.mark_constructed();
        if constexpr (std::is_void_v<X>) {
            return emplace_result(invocation, result, [&]() -> decltype(auto) { return s.g(); });
        } else {
            return emplace_result(invocation, result, [&]() -> decltype(auto) { return s.g(value.forward()); });
        }
    }
};

template <class G> struct Map2State final : ProviderState {
    ProviderCall first;
    Rc<ProviderState> first_state;
    // the second computation receives the arguments after those of the first
    std::size_t first_arity;
    ProviderCall second;
    Rc<ProviderState> second_state;
    G g;
    constexpr Map2State(ProviderCall first_call, Rc<ProviderState> first_s, std::size_t arity, ProviderCall second_call,
                        Rc<ProviderState> second_s, G function)
        : first(first_call), first_state(std::move(first_s)), first_arity(arity), second(second_call),
          second_state(std::move(second_s)), g(std::move(function)) {}
};

template <class A, class B, class G> struct Map2Call {
    static bool call(const ProviderState* state, const Invocation& invocation, void* result) {
        const auto& s = *static_cast<const Map2State<G>*>(state);
        Temporary<A> a;
        if (!s.first(s.first_state.get(), invocation, a.storage())) {
            return false;
        }
        a.mark_constructed();
        const Invocation rest{invocation.arguments + s.first_arity, invocation.failure};
        Temporary<B> b;
        if (!s.second(s.second_state.get(), rest, b.storage())) {
            return false;
        }
        b.mark_constructed();
        return emplace_result(invocation, result, [&]() -> decltype(auto) { return s.g(a.forward(), b.forward()); });
    }
};

template <class A, class B> struct MakePair {
    constexpr std::pair<A, B> operator()(forwarded_t<A> a, forwarded_t<B> b) const {
        return std::pair<A, B>(std::forward<forwarded_t<A>>(a), std::forward<forwarded_t<B>>(b));
    }
};

// Apply calls a produced function with a produced argument.
template <class F, class A> struct Apply {
    constexpr decltype(auto) operator()(forwarded_t<F> f, forwarded_t<A> a) const {
        return std::forward<forwarded_t<F>>(f)(std::forward<forwarded_t<A>>(a));
    }
};
template <class A, class F> struct ApplyFlipped {
    constexpr decltype(auto) operator()(forwarded_t<A> a, forwarded_t<F> f) const {
        return std::forward<forwarded_t<F>>(f)(std::forward<forwarded_t<A>>(a));
    }
};

// ---- signatures that reflection cannot name ----

template <class F> struct FunctionPointerTraits {
    static constexpr bool is_function_pointer = false;
};
template <class R, class... Ps> struct FunctionPointerTraits<R (*)(Ps...)> {
    static constexpr bool is_function_pointer = true;
    using Result = R;
    using Params = TypeList<Ps...>;
};
template <class R, class... Ps> struct FunctionPointerTraits<R (*)(Ps...) noexcept> {
    static constexpr bool is_function_pointer = true;
    using Result = R;
    using Params = TypeList<Ps...>;
};

#if !DICXX_REFLECTION
// points_to_no_function reports whether a constant pointer to a function is null. The compiler
// decides it where it decides whether two template arguments are the same, and no comparison of
// an address is evaluated: GCC does not accept that as a constant expression under
// -fsanitize=undefined (see TypeId).
template <auto Value> struct ConstantPointer {};
template <auto Function>
inline constexpr bool points_to_no_function =
    std::is_same_v<ConstantPointer<Function>, ConstantPointer<static_cast<decltype(Function)>(nullptr)>>;
#endif

template <class... Ps> consteval bool check_parameters(TypeList<Ps...>) { return (check_parameter<Ps>() && ...); }
template <class... Ps> consteval bool acceptable_parameters(TypeList<Ps...>) { return (acceptable_parameter<Ps>() && ...); }

template <class... Ps> constexpr std::index_sequence_for<Ps...> indices_of(TypeList<Ps...>);
template <class Params> using indices_t = decltype(indices_of(Params{}));

#if DICXX_REFLECTION
// no_names is the list of names of a signature whose parameters cannot be annotated.
template <std::size_t N> consteval std::span<const char* const> no_names() {
    return std::define_static_array(std::vector<const char*>(N, std::define_static_string(std::string_view())));
}
#endif

// null_function is the defect of a functoid that was made from a null pointer to a function.
inline constexpr std::string_view null_function = "the function is null";

#if DICXX_REFLECTION

// function_of turns the template argument of functoid<F>() into the reflection of a function.
template <auto Function> consteval std::meta::info function_of() {
    using Argument = decltype(Function);
    if constexpr (std::same_as<Argument, std::meta::info>) {
        return Function;
    } else if constexpr (std::is_pointer_v<Argument> && std::is_function_v<std::remove_pointer_t<Argument>>) {
        return std::meta::reflect_function(*Function);
    } else {
        return std::meta::info{};
    }
}

// free_function reports whether a reflection is one of a function that can be called without an
// object.
consteval bool free_function(std::meta::info function) {
    return function != std::meta::info{} && std::meta::is_function(function) &&
           (!std::meta::is_class_member(function) || std::meta::is_static_member(function));
}

// declared_constructor_of returns the public constructor that a class declares with exactly the
// parameter types of its dicxx_inject, or the null reflection.
template <class T, class... Ps> consteval std::meta::info declared_constructor_of(TypeList<Ps...>) {
    return constructor_taking(^^T, {^^Ps...});
}

// declared_construction applies what a class says with the member alias dicxx_inject: which
// constructor to use, or, for an aggregate, nothing but the names of its data members.
template <class T> consteval ConstructionChoice declared_construction() {
    using Declared = DeclaredSignature<typename T::dicxx_inject>;
    if constexpr (std::is_abstract_v<T>) {
        return {Construction::abstract_type, std::meta::info{}};
    } else if constexpr (!Declared::is_signature) {
        return {Construction::declaration_not_a_signature, std::meta::info{}};
    } else if constexpr (std::is_aggregate_v<T>) {
        if (!std::meta::bases_of(^^T, std::meta::access_context::unchecked()).empty()) {
            return {Construction::aggregate_with_bases, std::meta::info{}};
        }
        using Members = [:member_list_of(^^T):];
        return {names_the_members<typename Declared::Params, Members> ? Construction::declared
                                                                        : Construction::declared_members_differ,
                std::meta::info{}};
    } else {
        const std::meta::info declared = declared_constructor_of<T>(typename Declared::Params{});
        return {declared != std::meta::info{} ? Construction::declared : Construction::declared_constructor_missing, declared};
    }
}

template <class T> consteval ConstructionChoice construction_choice() {
    if constexpr (declares_injection<T>) {
        return declared_construction<T>();
    } else {
        return choose_construction(^^T);
    }
}

template <class T> inline constexpr ConstructionChoice construction_of = construction_choice<T>();

// declared_names lists the names of the components that the parameters of the declared
// constructor receive, or the data members of an aggregate: what NamedParameter says in
// dicxx_inject, else what dicxx::named says on the parameter or the member itself.
template <class T> consteval std::span<const char* const> declared_names() {
    const auto& declared = DeclaredSignature<typename T::dicxx_inject>::names;
    const std::span<const char* const> annotated =
        std::is_aggregate_v<T> ? member_names_of(^^T) : parameter_names_of(construction_of<T>.constructor);
    std::vector<const char*> names;
    for (std::size_t i = 0; i < declared.size(); ++i) {
        names.push_back(declared[i][0] != '\0' ? std::define_static_string(std::string_view(declared[i])) : annotated[i]);
    }
    return std::define_static_array(names);
}

template <class T> consteval std::string_view construction_defect() {
    switch (construction_of<T>.how) {
    case Construction::abstract_type:
        return diagnostic(type_name<T>(), " is abstract and cannot be constructed: bind an implementation of it");
    case Construction::no_public_constructor:
        return diagnostic(type_name<T>(), " has no public constructor that components could be passed to");
    case Construction::several_constructors:
        return diagnostic(type_name<T>(), " has several constructors: annotate the one to use with [[=dicxx::inject]], "
                                          "or bind the type with a function");
    case Construction::several_marked_constructors:
        return diagnostic(type_name<T>(), " has several constructors annotated with [[=dicxx::inject]]");
    case Construction::aggregate_with_bases:
        return diagnostic(type_name<T>(), " is an aggregate with base classes: give it a constructor, or bind it with a "
                                          "function");
    case Construction::not_a_class:
        return diagnostic(type_name<T>(), " is not a class: bind it with a value or with a function");
    case Construction::declaration_not_a_signature:
        return diagnostic(type_name<T>(), " declares dicxx_inject, which must be a function type with the parameter types of "
                                          "the constructor to use: 'using dicxx_inject = void(Config&, Logger&);'");
    case Construction::declared_constructor_missing:
        return diagnostic(type_name<T>(), " declares with dicxx_inject a constructor that it does not have: no public "
                                          "constructor is declared with exactly the parameter types that the alias names");
    case Construction::declared_members_differ:
        return diagnostic(type_name<T>(), " is an aggregate, and the parameter types of its dicxx_inject are not the types "
                                          "of its data members in the order of their declaration");
    case Construction::constructor:
    case Construction::aggregate:
    case Construction::declared:
        break;
    }
    return diagnostic(type_name<T>(), " can be constructed");
}

// constructible_from_components reports whether constructor<T>() compiles: T has a constructor to
// use, or is an aggregate, and every parameter can receive a component.
template <class T> consteval bool constructible_from_components() {
    if constexpr (construction_of<T>.how == Construction::constructor) {
        using Params = [:parameter_list_of(construction_of<T>.constructor):];
        return acceptable_parameters(Params{});
    } else if constexpr (construction_of<T>.how == Construction::aggregate) {
        using Members = [:member_list_of(^^T):];
        return acceptable_parameters(Members{});
    } else if constexpr (construction_of<T>.how == Construction::declared) {
        return acceptable_parameters(typename DeclaredSignature<typename T::dicxx_inject>::Params{});
    } else {
        return false;
    }
}

#endif  // DICXX_REFLECTION

}  // namespace detail

// Functoid is a value: every operation returns a new functoid and leaves its receiver unchanged.
//
// X is the produced type as the underlying function declares it, without std::expected: a class
// type for a value, U& for a reference to an object that lives elsewhere, a smart pointer. What a
// binding makes of it is decided where the functoid is bound to a key.
template <class X> class Functoid {
  public:
    using produced_type = X;

    constexpr explicit Functoid(Provider provider) : provider_(std::move(provider)) {}

    // provider returns the type-erased form of the functoid.
    constexpr const Provider& provider() const noexcept { return provider_; }

    // map transforms the produced value. The dependencies stay the same. The function receives an
    // rvalue of a produced value, or the reference of a produced reference; it may itself return a
    // std::expected.
    template <class G> constexpr auto map(G g) const {
        using Result = std::conditional_t<std::is_void_v<X>, std::invoke_result<const G&>,
                                          std::invoke_result<const G&, detail::forwarded_t<X>>>::type;
        static_assert(detail::check_result<Result>());
        using Y = detail::produced_t<Result>;
        Provider mapped(provider_.params(), type_id<Y>(), detail::text(provider_.name()), provider_.origin(),
                        &detail::MapCall<X, G>::call,
                        detail::Rc<detail::MapState<G>>::make(provider_.call(), provider_.state(), std::move(g)));
        return Functoid<Y>(inherit_defects(std::move(mapped), provider_));
    }

    // map2 combines the values of two functoids. The result depends on everything either of them
    // depends on; both computations run, even when they are the same functoid.
    template <class B, class G> constexpr auto map2(const Functoid<B>& other, G g) const {
        using Result = std::invoke_result_t<const G&, detail::forwarded_t<X>, detail::forwarded_t<B>>;
        static_assert(detail::check_result<Result>());
        using Y = detail::produced_t<Result>;
        const Provider& second = other.provider();
        std::vector<Param> params = provider_.params();
        params.insert(params.end(), second.params().begin(), second.params().end());
        Provider combined(std::move(params), type_id<Y>(), detail::text(provider_.name()) + " & " + detail::text(second.name()),
                          provider_.origin(), &detail::Map2Call<X, B, G>::call,
                          detail::Rc<detail::Map2State<G>>::make(provider_.call(), provider_.state(),
                                                                 provider_.params().size(), second.call(), second.state(),
                                                                 std::move(g)));
        return Functoid<Y>(inherit_defects(inherit_defects(std::move(combined), provider_), second));
    }

    // zip pairs the values of two functoids.
    template <class B> constexpr Functoid<std::pair<X, B>> zip(const Functoid<B>& other) const {
        return map2(other, detail::MakePair<X, B>{});
    }

    // ap applies the function that this functoid produces to the value that another produces.
    template <class A> constexpr auto ap(const Functoid<A>& argument) const {
        return map2(argument, detail::Apply<X, A>{});
    }

    // flat_ap applies to the value of this functoid a function that another functoid produces; it
    // is ap with the operands the other way round, and distage's flatAp. It post-processes a value
    // with the help of further components: the other functoid declares them as its dependencies.
    template <class F> constexpr auto flat_ap(const Functoid<F>& function) const {
        return map2(function, detail::ApplyFlipped<X, F>{});
    }

    // add_dependency declares a further dependency. It is constructed before the functoid runs and
    // is not passed to it.
    template <component_type T> constexpr Functoid add_dependency() const { return add_dependencies({key_of<T>()}); }
    template <component_type T> constexpr Functoid add_dependency(std::string_view name) const {
        return add_dependencies({key_of<T>(name)});
    }
    constexpr Functoid add_dependencies(const std::vector<Key>& keys) const {
        return Functoid(provider_.with_dependencies(keys));
    }

    // annotate_arg makes the parameter at a position depend on a named component. Positions are
    // those of provider().params(); for an ordinary function they are the positions of its
    // parameters. It serves functions whose declaration cannot carry dicxx::named.
    constexpr Functoid annotate_arg(std::size_t index, std::string_view name) const {
        return Functoid(provider_.with_argument_name(index, name));
    }

    // annotate_type makes the single unnamed parameter that takes the component T depend on a
    // named component. It is a defect if no parameter or more than one takes a T: use annotate_arg.
    template <component_type T> constexpr Functoid annotate_type(std::string_view name) const {
        return Functoid(provider_.with_type_name(type_id<T>(), name));
    }

    // annotate_all makes every unnamed parameter that takes the component T depend on the one
    // named component: the explicit request that annotate_type does not guess. It is a defect if
    // no unnamed parameter takes a T.
    template <component_type T> constexpr Functoid annotate_all(std::string_view name) const {
        return Functoid(provider_.with_type_name_everywhere(type_id<T>(), name));
    }

  private:
    static constexpr Provider inherit_defects(Provider to, const Provider& from) {
        for (const std::string& defect : from.defects()) {
            to = to.with_defect(defect);
        }
        return to;
    }

    Provider provider_;
};

// functoid<&f>() makes a functoid from a free function or a static member function, given as a
// constant pointer or as a reflection (functoid<^^f>()). The declaration is read: the parameters
// may carry dicxx::named.
//
// Without static reflection there is the pointer only, and its type is read: the parameters have
// no names, and annotate_arg gives them.
#if DICXX_REFLECTION
template <auto Function> constexpr auto functoid(std::source_location origin = std::source_location::current()) {
    static constexpr std::meta::info function = detail::function_of<Function>();
    static_assert(detail::free_function(function),
                  "dicxx: functoid<F>() takes a free function or a static member function, as a pointer or as a "
                  "reflection; wrap a member function in a lambda");
    using Params = [:detail::parameter_list_of(function):];
    using Result = [:std::meta::return_type_of(function):];
    static_assert(detail::check_parameters(Params{}));
    static_assert(detail::check_result<Result>());
    using X = detail::produced_t<Result>;
    return Functoid<X>(Provider(detail::describe_parameters(Params{}, detail::parameter_names_of(function)), type_id<X>(),
                                detail::text(detail::qualified_name_of(function)), origin,
                                &detail::FunctionCall<function, Params, detail::indices_t<Params>>::call, {}));
}
#else
template <auto Function> constexpr auto functoid(std::source_location origin = std::source_location::current()) {
    using Traits = detail::FunctionPointerTraits<decltype(Function)>;
    static_assert(Traits::is_function_pointer,
                  "dicxx: functoid<F>() takes a free function or a static member function, as a pointer; wrap a member "
                  "function in a lambda");
    if constexpr (Traits::is_function_pointer) {
        using Params = typename Traits::Params;
        using Result = typename Traits::Result;
        // with static reflection there is no function to read behind such a pointer, and the
        // compiler says so
        static_assert(!detail::points_to_no_function<Function>,
                      "dicxx: functoid<F>() takes a function, and the pointer that it was given is null");
        static_assert(detail::check_parameters(Params{}));
        static_assert(detail::check_result<Result>());
        using X = detail::produced_t<Result>;
        return Functoid<X>(Provider(detail::describe_parameters(Params{}, detail::no_names<Params::size>()), type_id<X>(),
                                    detail::text(detail::printed_function<Function>()), origin,
                                    &detail::FunctionCall<Function, Params, detail::indices_t<Params>>::call, {}));
    }
}
#endif

// functoid(callable) makes a functoid from a closure or another function object, which is read by
// reflection like a function, or from a pointer to a function, whose type gives the parameters but
// no names. A functoid is returned as it is.
//
// The callable is kept in the functoid and called through a const reference: one functoid may be
// run many times, from several threads.
template <class Callable>
    requires(!std::is_function_v<Callable>)
constexpr auto functoid(Callable callable, std::source_location origin = std::source_location::current()) {
    if constexpr (detail::IsFunctoid<Callable>::value) {
        return callable;
    } else if constexpr (detail::FunctionPointerTraits<Callable>::is_function_pointer) {
        using Traits = detail::FunctionPointerTraits<Callable>;
        using Params = typename Traits::Params;
        static_assert(detail::check_parameters(Params{}));
        static_assert(detail::check_result<typename Traits::Result>());
        using X = detail::produced_t<typename Traits::Result>;
        Provider provider(detail::describe_parameters(Params{}, detail::no_names<Params::size>()), type_id<X>(),
                          detail::text(detail::type_name<Callable>()), origin,
                          &detail::ObjectCall<Callable, Params, detail::indices_t<Params>>::call,
                          detail::Rc<detail::StateOf<Callable>>::make(callable));
        // The pointer is looked at only when the program runs: during constant evaluation the
        // compiler does not let the address of a function be compared, not even with nullptr, under
        // every set of flags (see TypeId).
        if !consteval {
            if (callable == nullptr) {
                return Functoid<X>(provider.with_defect(detail::text(detail::null_function)));
            }
        }
        return Functoid<X>(std::move(provider));
    } else {
        static_assert(std::is_class_v<Callable>,
                      detail::diagnostic("a functoid is made from a function, a closure or a function object; ",
                                         detail::type_name<Callable>(), " is none of them"));
#if DICXX_REFLECTION
        static constexpr detail::CallOperator op = detail::call_operator_of(^^Callable);
        static_assert(op.functions == 1,
                      detail::diagnostic(detail::type_name<Callable>(),
                                         op.has_template
                                             ? " has a call operator template (a generic lambda?): its parameters "
                                               "cannot be read; declare their types"
                                             : (op.functions == 0 ? " has no call operator"
                                                                  : " has several call operators: wrap the one to use in "
                                                                    "a lambda")));
        static_assert(std::meta::is_const(op.function) || std::meta::is_static_member(op.function),
                      detail::diagnostic("the call operator of ", detail::type_name<Callable>(),
                                         " is not const (a mutable lambda?): a functoid may run many times and must "
                                         "not change its own state"));
        using Params = [:detail::parameter_list_of(op.function):];
        using Result = [:std::meta::return_type_of(op.function):];
        static_assert(detail::check_parameters(Params{}));
        static_assert(detail::check_result<Result>());
        using X = detail::produced_t<Result>;
        return Functoid<X>(Provider(detail::describe_parameters(Params{}, detail::parameter_names_of(op.function)),
                                    type_id<X>(), detail::text(detail::type_name<Callable>()), origin,
                                    &detail::ObjectCall<Callable, Params, detail::indices_t<Params>>::call,
                                    detail::Rc<detail::StateOf<Callable>>::make(std::move(callable))));
#else
        // What is told about the call operator without static reflection: detail/reflect_classic.hpp.
        // A call operator that the class inherits is read too, and one that stands beside a
        // template is not.
        static constexpr detail::CallOperatorKind kind = detail::call_operator_kind<Callable>();
        static_assert(!std::is_class_v<Callable> || kind != detail::CallOperatorKind::a_template,
                      detail::diagnostic(detail::type_name<Callable>(),
                                         " has a call operator template (a generic lambda?): its parameters "
                                         "cannot be read; declare their types"));
        static_assert(!std::is_class_v<Callable> || kind != detail::CallOperatorKind::none,
                      detail::diagnostic(detail::type_name<Callable>(), " has no call operator"));
        static_assert(!std::is_class_v<Callable> || kind != detail::CallOperatorKind::several,
                      detail::diagnostic(detail::type_name<Callable>(),
                                         " has several call operators, or a call operator template that is not "
                                         "recognised as one without static reflection: wrap the one to use in a lambda, "
                                         "or declare the types of its parameters"));
        static_assert(!std::is_class_v<Callable> || kind != detail::CallOperatorKind::not_told,
                      detail::diagnostic(detail::type_name<Callable>(),
                                         " has no call operator that can be read: none, or several, which is all that is "
                                         "told about a final class without static reflection"));
        static_assert(!std::is_class_v<Callable> || kind != detail::CallOperatorKind::unreadable,
                      detail::diagnostic("the call operator of ", detail::type_name<Callable>(),
                                         " is of a form that is not read without static reflection (volatile, or with an "
                                         "ellipsis): wrap it in a lambda"));
        static_assert(!std::is_class_v<Callable> || kind != detail::CallOperatorKind::not_const,
                      detail::diagnostic("the call operator of ", detail::type_name<Callable>(),
                                         " is not const (a mutable lambda?): a functoid may run many times and must "
                                         "not change its own state"));
        if constexpr (kind == detail::CallOperatorKind::readable) {
            using Params = typename detail::call_operator_t<Callable>::Params;
            using Result = typename detail::call_operator_t<Callable>::Result;
            static_assert(detail::check_parameters(Params{}));
            static_assert(detail::check_result<Result>());
            using X = detail::produced_t<Result>;
            return Functoid<X>(Provider(detail::describe_parameters(Params{}, detail::no_names<Params::size>()), type_id<X>(),
                                        detail::text(detail::type_name<Callable>()), origin,
                                        &detail::ObjectCall<Callable, Params, detail::indices_t<Params>>::call,
                                        detail::Rc<detail::StateOf<Callable>>::make(std::move(callable))));
        }
#endif
    }
}

// constructor<T>() makes a functoid that constructs a T in place from components: with the
// constructor annotated with dicxx::inject, else, for an aggregate, with one component per data
// member, else with the only public constructor. T needs neither a copy nor a move constructor.
//
// What the class declares with the member alias dicxx_inject comes before all of that
// (dicxx/annotations.hpp). Without static reflection the rule is that of
// detail/construction_classic.hpp.
#if DICXX_REFLECTION
template <class T> constexpr Functoid<T> constructor(std::source_location origin = std::source_location::current()) {
    static constexpr detail::Construction how = detail::construction_of<T>.how;
    if constexpr (how == detail::Construction::constructor) {
        static constexpr std::meta::info chosen = detail::construction_of<T>.constructor;
        using Params = [:detail::parameter_list_of(chosen):];
        static_assert(detail::check_parameters(Params{}));
        return Functoid<T>(Provider(detail::describe_parameters(Params{}, detail::parameter_names_of(chosen)), type_id<T>(),
                                    detail::text(detail::type_name<T>()), origin,
                                    &detail::ConstructCall<T, false, Params, detail::indices_t<Params>>::call, {}));
    } else if constexpr (how == detail::Construction::aggregate) {
        using Members = [:detail::member_list_of(^^T):];
        static_assert(detail::check_parameters(Members{}));
        return Functoid<T>(Provider(detail::describe_parameters(Members{}, detail::member_names_of(^^T)), type_id<T>(),
                                    detail::text(detail::type_name<T>()), origin,
                                    &detail::ConstructCall<T, true, Members, detail::indices_t<Members>>::call, {}));
    } else if constexpr (how == detail::Construction::declared) {
        using Params = typename detail::DeclaredSignature<typename T::dicxx_inject>::Params;
        static_assert(detail::check_parameters(Params{}));
        return Functoid<T>(Provider(detail::describe_parameters(Params{}, detail::declared_names<T>()), type_id<T>(),
                                    detail::text(detail::type_name<T>()), origin,
                                    &detail::ConstructCall<T, std::is_aggregate_v<T>, Params, detail::indices_t<Params>>::call,
                                    {}));
    } else {
        static_assert(false, detail::construction_defect<T>());
    }
}
#else
template <class T> constexpr Functoid<T> constructor(std::source_location origin = std::source_location::current()) {
    static constexpr detail::Construction how = detail::construction_of<T>;
    if constexpr (detail::constructs(how)) {
        using Params = typename detail::ConstructionParameters<T>::Params;
        static_assert(detail::check_parameters(Params{}));
        return Functoid<T>(Provider(detail::describe_parameters(Params{}, detail::ConstructionParameters<T>::names()),
                                    type_id<T>(), detail::text(detail::type_name<T>()), origin,
                                    &detail::ConstructCall<T, std::is_aggregate_v<T>, Params, detail::indices_t<Params>>::call,
                                    {}));
    } else {
        static_assert(false, detail::construction_defect<T>());
    }
}
#endif

// constructor_with<T, Ps...>() makes a functoid that constructs a T in place by the call
// T(Ps...), for a class that reflection cannot choose a constructor of, or to choose another one.
// The parameter types mean what they mean in a constructor: Logger& and const Logger& receive the
// component Logger, int a copy of the component int.
//
// When T declares a constructor with exactly these parameter types, the names of its parameters
// (dicxx::named) are read. Otherwise the call still goes where overload resolution sends it, as
// in any C++ expression, and there are no names: annotate_arg gives them.
template <class T, class... Ps>
constexpr Functoid<T> constructor_with(std::source_location origin = std::source_location::current()) {
    using Params = detail::TypeList<Ps...>;
    static_assert(std::is_class_v<T> && !std::is_abstract_v<T>,
                  detail::diagnostic(detail::type_name<T>(), " is not a class that can be constructed"));
    static_assert(detail::check_parameters(Params{}));
    static_assert(detail::constructible_with<T, Ps...>,
                  detail::diagnostic(detail::type_name<T>(), " has no constructor that can be called with (",
                                     detail::type_names<Ps...>(), ")"));
#if DICXX_REFLECTION
    static constexpr std::meta::info declared = detail::constructor_taking(^^T, {^^Ps...});
#endif
    std::span<const char* const> names = detail::no_names<sizeof...(Ps)>();
#if DICXX_REFLECTION
    if constexpr (declared != std::meta::info{}) {
        names = detail::parameter_names_of(declared);
    }
#endif
    return Functoid<T>(Provider(detail::describe_parameters(Params{}, names), type_id<T>(),
                                detail::text(detail::type_name<T>()), origin,
                                &detail::ConstructCall<T, false, Params, detail::indices_t<Params>>::call, {}));
}

// functoid<R(Ps...)>(callable) makes a functoid from a callable whose parameters cannot be read:
// a generic lambda, or a function object with several call operators. The callable is called with
// arguments of the types Ps, and what it returns becomes an R. There is no declaration to read
// names from: annotate_arg gives them.
template <class Signature, class Callable>
    requires detail::SignatureTraits<Signature>::is_signature
constexpr auto functoid(Callable callable, std::source_location origin = std::source_location::current()) {
    using Traits = detail::SignatureTraits<Signature>;
    using Params = typename Traits::Params;
    using Result = typename Traits::Result;
    static_assert(std::is_class_v<Callable>,
                  detail::diagnostic("functoid<Signature>(callable) takes a closure or a function object; ",
                                     detail::type_name<Callable>(), " is none of them"));
    static_assert(detail::check_parameters(Params{}));
    static_assert(detail::check_result<Result>());
    static_assert(Traits::template callable_with<Callable>,
                  detail::diagnostic(detail::type_name<Callable>(), " cannot be called as ", detail::type_name<Signature>(),
                                     ": through a const reference, with these arguments, giving this result"));
    using X = detail::produced_t<Result>;
    return Functoid<X>(Provider(detail::describe_parameters(Params{}, detail::no_names<Params::size>()), type_id<X>(),
                                detail::text(detail::type_name<Callable>()), origin,
                                &detail::SignatureCall<Callable, Result, Params, detail::indices_t<Params>>::call,
                                detail::Rc<detail::StateOf<Callable>>::make(std::move(callable))));
}

// pure is the functoid that needs nothing and produces a copy of the value on every run.
template <class V>
    requires std::copy_constructible<V> && component_type<V>
constexpr Functoid<V> pure(V value, std::source_location origin = std::source_location::current()) {
    return Functoid<V>(Provider({}, type_id<V>(), "value", origin, &detail::ValueCall<V>::call,
                                detail::Rc<detail::StateOf<V>>::make(std::move(value))));
}

// reference is the functoid that needs nothing and produces a reference to an object that lives
// elsewhere and outlives everything made from the functoid.
template <component_type T>
constexpr Functoid<T&> reference(T& object, std::source_location origin = std::source_location::current()) {
    return Functoid<T&>(Provider({}, type_id<T&>(), "reference", origin, &detail::ReferenceCall<T>::call,
                                 detail::Rc<detail::StateOf<T*>>::make(std::addressof(object))));
}

// identity summons the component of a key: it produces a reference to it.
template <component_type T>
constexpr Functoid<T&> identity(std::source_location origin = std::source_location::current()) {
    return Functoid<T&>(Provider({Param{key_of<T>(), ParamKind::dependency}}, type_id<T&>(), "identity", origin,
                                 &detail::IdentityCall<T>::call, {}));
}
template <component_type T>
constexpr Functoid<T&> identity(std::string_view name, std::source_location origin = std::source_location::current()) {
    return Functoid<T&>(Provider({Param{key_of<T>(name), ParamKind::dependency}}, type_id<T&>(), "identity", origin,
                                 &detail::IdentityCall<T>::call, {}));
}

}  // namespace dicxx
