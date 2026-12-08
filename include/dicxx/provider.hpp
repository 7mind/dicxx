// Provider: a computation together with the list of components it needs, in the type-erased form
// that modules, the planner and the provisioner work with.
//
// The description of a provider (parameters, result type, name, position) is ordinary constexpr
// data: planning and verification read it and never call the provider. The call itself is a
// function pointer to code that the compiler generated for the exact signature of the underlying
// function, constructor or closure.
#pragma once

#include "dicxx/version.hpp"

#include <any>
#include <concepts>
#include <cstdint>
#include <exception>
#include <expected>
#include <memory>
#if DICXX_REFLECTION
#include <meta>
#endif
#include <new>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

#if !DICXX_DEFINE_STATIC
#include "dicxx/detail/fixed_text.hpp"
#endif
#include "dicxx/detail/rc.hpp"
#include "dicxx/detail/reflect.hpp"
#include "dicxx/detail/text.hpp"
#include "dicxx/key.hpp"

namespace dicxx {

// Failure tells why a provider produced nothing.
struct Failure {
    // message describes the error in words.
    std::string message;
    // error is the error value of a std::expected result, when that type can be copied.
    std::any error;
    // exception is what the provider threw, if it threw.
    std::exception_ptr exception;
};

enum class ParamKind : std::uint8_t {
    // dependency: the component is passed to the computation.
    dependency,
    // unused: the component is constructed before the computation runs and is not passed to it.
    unused,
};

// Param is one parameter of a Provider.
struct Param {
    Key key;
    ParamKind kind = ParamKind::dependency;

    constexpr bool operator==(const Param&) const = default;
};

// Invocation is what a provider is called with.
struct Invocation {
    // arguments has one pointer per parameter of the provider, in order: the address of the
    // component of the parameter's key, as an object of exactly the type of that key. The entry of
    // an unused parameter is not read.
    void* const* arguments;
    // failure receives the reason when the call reports false.
    Failure* failure;
};

namespace detail {

// ProviderState is what a provider carries besides code: a closure, a value, the providers it is
// composed of.
struct ProviderState : Counted {};

template <class T> struct StateOf final : ProviderState {
    T value;
    constexpr explicit StateOf(T v) : value(std::move(v)) {}
};

}  // namespace detail

// ProviderCall constructs the result of a provider in the storage at `result` and reports true, or
// leaves the storage untouched, describes the failure in the invocation and reports false. It may
// also throw what the underlying function throws.
//
// What is constructed is the stored form of the produced type X: an X; for a reference X = U&, a
// U* to the object; for X = void, nothing.
using ProviderCall = bool (*)(const detail::ProviderState* state, const Invocation& invocation, void* result);

// Provider is immutable; every operation returns a new one.
//
// Parameters are positional and the same key may occur at several positions. A mistake that can
// only be noticed when a provider is put together (an annotation of a parameter that does not
// exist) does not throw: it is kept in defects() and reported when the module that uses the
// provider is validated.
namespace detail {

// ProviderData is what a Provider says. It is immutable and shared by the copies of the provider:
// a definition passes through several steps and several values on its way into a module, and
// during constant evaluation every copy of a text or a list counts against the limits of the
// compiler.
struct ProviderData final : Counted {
    std::vector<Param> params;
    TypeId result;
    std::string name;
    std::source_location origin;
    ProviderCall call = nullptr;
    Rc<ProviderState> state;
    std::vector<std::string> defects;

    constexpr ProviderData(std::vector<Param> p, TypeId r, std::string n, std::source_location o, ProviderCall c,
                           Rc<ProviderState> s)
        : params(std::move(p)), result(r), name(std::move(n)), origin(o), call(c), state(std::move(s)) {}
    // A copy is another object with a count of its own.
    constexpr ProviderData(const ProviderData& other)
        : Counted(), params(other.params), result(other.result), name(other.name), origin(other.origin), call(other.call),
          state(other.state), defects(other.defects) {}
    constexpr ProviderData(ProviderData&& other) noexcept
        : Counted(), params(std::move(other.params)), result(other.result), name(std::move(other.name)),
          origin(other.origin), call(other.call), state(std::move(other.state)), defects(std::move(other.defects)) {}
};

}  // namespace detail

class Provider {
  public:
    constexpr Provider(std::vector<Param> params, TypeId result, std::string name, std::source_location origin,
                       ProviderCall call, detail::Rc<detail::ProviderState> state)
        : data_(detail::Rc<detail::ProviderData>::make(std::move(params), result, std::move(name), origin, call,
                                                       std::move(state))) {}

    // params returns the parameters in order.
    constexpr const std::vector<Param>& params() const noexcept { return data_->params; }
    // result returns the produced type as declared: a value type, a reference, a smart pointer.
    constexpr TypeId result() const noexcept { return data_->result; }
    // name describes the underlying function, for plans and error messages.
    constexpr std::string_view name() const noexcept { return data_->name; }
    // origin is where the provider was made.
    constexpr const std::source_location& origin() const noexcept { return data_->origin; }
    constexpr const std::vector<std::string>& defects() const noexcept { return data_->defects; }

    // dependencies returns the keys the provider needs, each once, in order of first occurrence.
    constexpr std::vector<Key> dependencies() const {
        std::vector<Key> out;
        for (const Param& p : data_->params) {
            bool seen = false;
            for (const Key& k : out) {
                seen = seen || k == p.key;
            }
            if (!seen) {
                out.push_back(p.key);
            }
        }
        return out;
    }

    // to_string renders the provider as "name(parameters) -> result"; an unused parameter has a
    // "+" before its key.
    constexpr std::string to_string() const {
        const std::vector<Param>& params = data_->params;
        std::string out = data_->name;
        out += '(';
        for (std::size_t i = 0; i < params.size(); ++i) {
            if (i > 0) {
                out += ", ";
            }
            if (params[i].kind == ParamKind::unused) {
                out += '+';
            }
            out += params[i].key.to_string();
        }
        out += ") -> ";
        out += detail::text(data_->result.name());
        return out;
    }

    // invoke runs the computation; see ProviderCall.
    bool invoke(const Invocation& invocation, void* result) const {
        return data_->call(data_->state.get(), invocation, result);
    }

    constexpr ProviderCall call() const noexcept { return data_->call; }
    constexpr const detail::Rc<detail::ProviderState>& state() const noexcept { return data_->state; }

    // with_dependencies declares further dependencies. They are constructed before the provider
    // runs and are not passed to it.
    constexpr Provider with_dependencies(const std::vector<Key>& keys) const {
        detail::ProviderData out(*data_);
        for (const Key& key : keys) {
            out.params.push_back(Param{key, ParamKind::unused});
        }
        return Provider(std::move(out));
    }

    // with_argument_name makes the parameter at a position depend on a named component.
    constexpr Provider with_argument_name(std::size_t index, std::string_view argument_name) const {
        const std::vector<Param>& params = data_->params;
        detail::ProviderData out(*data_);
        if (index >= params.size()) {
            out.defects.push_back(data_->name + " has no parameter " + detail::decimal(index) + " (it has " +
                                  detail::decimal(params.size()) + ")");
        } else if (argument_name.empty()) {
            out.defects.push_back("a dependency name must not be empty");
        } else if (params[index].kind == ParamKind::unused) {
            out.defects.push_back("parameter " + detail::decimal(index) + " of " + data_->name +
                                  " is an added dependency: name its key instead");
        } else {
            out.params[index].key = params[index].key.named(argument_name);
        }
        return Provider(std::move(out));
    }

    // with_type_name makes the single unnamed parameter of a type depend on a named component. It
    // is a defect if no parameter or more than one has that type.
    constexpr Provider with_type_name(TypeId type, std::string_view argument_name) const {
        const std::vector<Param>& params = data_->params;
        std::size_t hits = 0;
        std::size_t at = 0;
        for (std::size_t i = 0; i < params.size(); ++i) {
            if (params[i].kind == ParamKind::dependency && params[i].key.type == type && params[i].key.name.empty()) {
                ++hits;
                at = i;
            }
        }
        if (hits != 1) {
            return with_defect(data_->name + " has " + detail::decimal(hits) + " unnamed parameters of type " +
                               detail::text(type.name()) + ", expected exactly one: annotate by position");
        }
        return with_argument_name(at, argument_name);
    }

    // with_type_name_everywhere makes every unnamed parameter of a type depend on one named
    // component. It is a defect if no unnamed parameter has that type.
    constexpr Provider with_type_name_everywhere(TypeId type, std::string_view argument_name) const {
        if (argument_name.empty()) {
            return with_defect("a dependency name must not be empty");
        }
        detail::ProviderData out(*data_);
        std::size_t hits = 0;
        for (Param& param : out.params) {
            if (param.kind == ParamKind::dependency && param.key.type == type && param.key.name.empty()) {
                param.key = param.key.named(argument_name);
                ++hits;
            }
        }
        if (hits == 0) {
            return with_defect(data_->name + " has no unnamed parameter of type " + detail::text(type.name()));
        }
        return Provider(std::move(out));
    }

    // with_params replaces the parameters by others of the same number; the computation still
    // receives one argument per position.
    constexpr Provider with_params(std::vector<Param> params) const {
        detail::ProviderData out(*data_);
        out.params = std::move(params);
        return Provider(std::move(out));
    }

    constexpr Provider with_defect(std::string defect) const {
        detail::ProviderData out(*data_);
        out.defects.push_back(std::move(defect));
        return Provider(std::move(out));
    }

  private:
    constexpr explicit Provider(detail::ProviderData&& data)
        : data_(detail::Rc<detail::ProviderData>::make(std::move(data))) {}

    detail::Rc<detail::ProviderData> data_;
};

namespace detail {

// ---- text of diagnostics that name types ----

#if DICXX_DEFINE_STATIC

// diagnostic concatenates the parts into static storage, for static_assert.
template <class... Parts> consteval std::string_view diagnostic(const Parts&... parts) {
    std::string out = "dicxx: ";
    ((out += text(std::string_view(parts))), ...);
    return std::string_view(std::define_static_string(out), out.size());
}

// type_names lists the names of types, separated by commas.
template <class... Ts> consteval std::string_view type_names() {
    std::string out;
    // unused when there are no types
    [[maybe_unused]] auto add = [&](std::string_view name) {
        if (!out.empty()) {
            out += ", ";
        }
        out += name;
    };
    (add(type_name<Ts>()), ...);
    return std::string_view(std::define_static_string(out), out.size());
}

#else

// diagnostic_capacity is the number of characters that a diagnostic can have where a text gets no
// static storage; a longer one is cut and says so. DICXX_DIAGNOSTIC_CAPACITY changes it.
#if !defined(DICXX_DIAGNOSTIC_CAPACITY)
#define DICXX_DIAGNOSTIC_CAPACITY 2048
#endif
inline constexpr std::size_t diagnostic_capacity = DICXX_DIAGNOSTIC_CAPACITY;

// Diagnostic is the message of a static_assert as a value.
using Diagnostic = FixedText<diagnostic_capacity>;

// diagnostic concatenates the parts, for static_assert.
template <class... Parts> consteval Diagnostic diagnostic(const Parts&... parts) {
    Diagnostic out;
    out.append("dicxx: ");
    (out.append(std::string_view(parts)), ...);
    return out;
}

// separator_of_types is what stands between the names of two types in a list.
inline constexpr std::string_view separator_of_types = ", ";

// type_names_size is the number of characters that the names of the types and a separator after
// each of them have: what their list needs at most.
template <class... Ts> consteval std::size_t type_names_size() {
    return (std::size_t{0} + ... + (type_name<Ts>().size() + separator_of_types.size()));
}

// The capacity is an argument of its own and not computed from the types here: nothing has a size
// that follows what a translation unit prints (see detail/printed.hpp).
template <std::size_t Capacity, class... Ts> consteval Printed<Capacity> join_type_names() {
    Printed<Capacity> out;
    // unused when there are no types
    [[maybe_unused]] auto add = [&](std::string_view name) {
        if (out.size != 0) {
            for (char c : separator_of_types) {
                out.characters[out.size++] = c;
            }
        }
        for (char c : name) {
            out.characters[out.size++] = c;
        }
    };
    (add(type_name<Ts>()), ...);
    return out;
}

// type_names lists the names of types, separated by commas.
template <class... Ts> consteval std::string_view type_names() {
    return kept_text<join_type_names<type_names_size<Ts...>(), Ts...>()>();
}

#endif

// ---- parameters ----

// A parameter says how the computation accesses a component: T& and const T& by reference, T* and
// const T* by address, T by copy. The component is the T.
template <class P> struct ParameterTraits {
    using Bare = std::remove_cv_t<P>;
    static constexpr bool by_reference = std::is_lvalue_reference_v<P>;
    static constexpr bool by_rvalue = std::is_rvalue_reference_v<P>;
    static constexpr bool by_pointer = std::is_pointer_v<Bare>;
    static constexpr bool by_value = !by_reference && !by_rvalue && !by_pointer;
    using Component = std::remove_cv_t<
        std::conditional_t<by_pointer, std::remove_pointer_t<Bare>, std::remove_reference_t<P>>>;
};

template <class P> using parameter_component_t = typename ParameterTraits<P>::Component;

// acceptable_parameter reports whether a parameter of type P can receive a component.
template <class P> consteval bool acceptable_parameter() {
    using Traits = ParameterTraits<P>;
    return !Traits::by_rvalue && component_type<typename Traits::Component> &&
           (!Traits::by_value || std::copy_constructible<typename Traits::Component>);
}

// check_parameter refuses, with a message that names the type, the parameter forms that cannot
// receive a shared component.
template <class P> consteval bool check_parameter() {
    using Traits = ParameterTraits<P>;
    static_assert(!Traits::by_rvalue, diagnostic("a parameter of type ", type_name<P>(),
                                                 " would take a component by rvalue reference; components are "
                                                 "shared: take it by reference, by pointer or as a copy"));
    static_assert(component_type<typename Traits::Component>,
                  diagnostic("a parameter of type ", type_name<P>(), " does not name a component: it must be an object type, "
                                                                     "a reference to one or a pointer to one"));
    static_assert(!Traits::by_value || std::copy_constructible<typename Traits::Component>,
                  diagnostic("a parameter of type ", type_name<P>(),
                             " is taken by value, which copies the component, and that type cannot be copied: take it "
                             "by reference or by pointer"));
    return true;
}

// pass_argument turns the address of a component into the argument for a parameter of type P.
template <class P> constexpr decltype(auto) pass_argument(void* component) {
    using Traits = ParameterTraits<P>;
    using Component = typename Traits::Component;
    if constexpr (Traits::by_reference) {
        return static_cast<P>(*static_cast<Component*>(component));
    } else if constexpr (Traits::by_pointer) {
        return static_cast<typename Traits::Bare>(static_cast<Component*>(component));
    } else {
        return Component(*static_cast<const Component*>(component));
    }
}

// describe_parameters lists the parameters of a signature; names[i] is the name of parameter i or
// the empty text.
template <class... Ps> constexpr std::vector<Param> describe_parameters(TypeList<Ps...>, std::span<const char* const> names) {
    std::vector<Param> out;
    out.reserve(sizeof...(Ps));
    std::size_t i = 0;
    // unused when the signature has no parameters
    [[maybe_unused]] auto add = [&](TypeId type) {
        out.push_back(Param{Key{type, Name(std::string_view(names[i++]))}, ParamKind::dependency});
    };
    (add(type_id<parameter_component_t<Ps>>()), ...);
    return out;
}

// ---- results ----

template <class R> struct ExpectedTraits {
    static constexpr bool is_expected = false;
    using Value = R;
};
template <class T, class E> struct ExpectedTraits<std::expected<T, E>> {
    static constexpr bool is_expected = true;
    using Value = T;
    using Error = E;
};

// produced_t is what a function with the result type R produces: R, or the value of a
// std::expected, whose error is a failure of provisioning.
template <class R> using produced_t = typename ExpectedTraits<std::remove_cv_t<R>>::Value;

// stored_t is the object that stands for a produced X: an X, or a pointer for a reference.
template <class X>
using stored_t = std::conditional_t<std::is_lvalue_reference_v<X>, std::add_pointer_t<std::remove_reference_t<X>>,
                                    std::remove_cv_t<X>>;

template <class R> consteval bool check_result() {
    using X = produced_t<R>;
    using Expected = ExpectedTraits<std::remove_cv_t<R>>;
    static_assert(!Expected::is_expected || !std::is_object_v<X> || std::move_constructible<X>,
                  diagnostic("a provider that returns a std::expected has its value moved out of it, and ", type_name<X>(),
                             " cannot be moved: return a std::unique_ptr to it, or return the value itself and throw "
                             "on failure"));
    static_assert(!std::is_rvalue_reference_v<X>, diagnostic("a provider must not return an rvalue reference (", type_name<R>(),
                                                             "): return a value or an lvalue reference"));
    static_assert(!std::is_lvalue_reference_v<X> || !std::is_const_v<std::remove_reference_t<X>>,
                  diagnostic("a provider returns ", type_name<R>(),
                             ", a reference to a const object, and components are handed out for modification: return a "
                             "reference to a non-const object or a copy"));
    return true;
}

// describe_error renders the error of a std::expected result: a text as it is, a standard error
// by its message, a class by its to_string(), an enumeration by its enumerator, a number by its
// digits. An error of any other type is described by the name of the type.
template <class E> std::string describe_error(const E& error) {
    if constexpr (std::convertible_to<const E&, std::string_view>) {
        return std::string(std::string_view(error));
    } else if constexpr (std::same_as<E, std::error_code>) {
        return error.message();
    } else if constexpr (std::derived_from<E, std::exception>) {
        return error.what();
    } else if constexpr (requires {
                             { error.to_string() } -> std::convertible_to<std::string>;
                         }) {
        return error.to_string();
    } else if constexpr (std::is_enum_v<E>) {
        const std::string_view name = enumerator_name(error);
        if (name.empty()) {
            return std::string(type_name<E>()) + "(" + std::to_string(std::to_underlying(error)) + ")";
        }
        return std::string(type_name<E>()) + "::" + std::string(name);
    } else if constexpr (std::same_as<E, bool>) {
        return error ? "true" : "false";
    } else if constexpr (std::is_arithmetic_v<E>) {
        return std::to_string(error);
    } else {
        return std::string("an error of type ") + std::string(type_name<E>());
    }
}

template <class E> void report_error(const Invocation& invocation, const E& error) {
    if (invocation.failure == nullptr) {
        return;
    }
    invocation.failure->message = describe_error(error);
    if constexpr (std::copy_constructible<E>) {
        invocation.failure->error = error;
    }
}

// emplace_result constructs what `produce` returns in the storage at `result`, as the stored form
// of the produced type. The result of `produce` is constructed in place: a type that can be
// neither copied nor moved is fine.
template <class Produce> bool emplace_result(const Invocation& invocation, void* result, Produce&& produce) {
    using R = std::invoke_result_t<Produce&>;
    using Expected = ExpectedTraits<std::remove_cv_t<R>>;
    if constexpr (Expected::is_expected) {
        R outcome = produce();
        if (!outcome.has_value()) {
            report_error(invocation, outcome.error());
            return false;
        }
        if constexpr (!std::is_void_v<typename Expected::Value>) {
            ::new (result) std::remove_cv_t<typename Expected::Value>(std::move(*outcome));
        }
        return true;
    } else if constexpr (std::is_void_v<R>) {
        produce();
        return true;
    } else if constexpr (std::is_lvalue_reference_v<R>) {
        ::new (result) stored_t<R>(std::addressof(produce()));
        return true;
    } else {
        ::new (result) std::remove_cv_t<R>(produce());
        return true;
    }
}

// Temporary holds the stored form of a produced X between two steps of a composed computation.
template <class X> class Temporary {
  public:
    using Stored = stored_t<X>;

    Temporary() = default;
    Temporary(const Temporary&) = delete;
    Temporary& operator=(const Temporary&) = delete;
    ~Temporary() {
        if (constructed_) {
            std::destroy_at(get());
        }
    }

    void* storage() noexcept { return storage_; }
    void mark_constructed() noexcept { constructed_ = true; }

    // forward gives the value to the next step: an lvalue for a reference, an rvalue otherwise.
    decltype(auto) forward() {
        if constexpr (std::is_lvalue_reference_v<X>) {
            return static_cast<X>(**get());
        } else {
            return std::move(*get());
        }
    }

  private:
    Stored* get() noexcept { return std::launder(reinterpret_cast<Stored*>(storage_)); }

    alignas(Stored) unsigned char storage_[sizeof(Stored)];
    bool constructed_ = false;
};

template <> class Temporary<void> {
  public:
    void* storage() noexcept { return nullptr; }
    void mark_constructed() noexcept {}
};

}  // namespace detail

}  // namespace dicxx
