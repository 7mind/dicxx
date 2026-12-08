// Binding: one definition of a module, and how the result of its provider becomes the component
// of its key.
#pragma once

#include <concepts>
#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "dicxx/axis.hpp"
#include "dicxx/detail/rc.hpp"
#include "dicxx/detail/sanitizer.hpp"
#include "dicxx/detail/text.hpp"
#include "dicxx/functoid.hpp"
#include "dicxx/key.hpp"
#include "dicxx/provider.hpp"
#include "dicxx/resource.hpp"
#include "dicxx/set.hpp"

namespace dicxx {

// BindingKind tells what a binding does to its key.
enum class BindingKind : std::uint8_t {
    // make provides the component of a key.
    make,
    // set declares that a key is a set: a Set<T> assembled from the element bindings that are
    // active. A set without active elements is empty.
    set,
    // element adds one element to a set.
    element,
    // modify transforms the component of a key after it was made.
    modify,
};

constexpr std::string_view to_string(BindingKind kind) {
    switch (kind) {
    case BindingKind::make:
        return "make";
    case BindingKind::set:
        return "set";
    case BindingKind::element:
        return "element";
    case BindingKind::modify:
        return "modify";
    }
    return "binding";
}

namespace detail {

// Storage is what a locator offers to the code that makes a component.
class Storage {
  public:
    // allocate returns memory that lives as long as the locator and never moves.
    virtual void* allocate(std::size_t size, std::size_t alignment) = 0;
    // own registers what ends the life of an object of the locator. The registered functions run
    // when the locator is closed, in the reverse order of registration.
    virtual void own(void* object, void (*release)(void*)) = 0;

  protected:
    ~Storage() = default;
};

// InstallFn makes the component of a binding. It runs the provider, leaves what the provider
// produced in the care of the locator, and returns the address of the component as an object of
// exactly the type of the key. It returns nullptr, with the failure described in the invocation,
// when there is no component; it lets the exceptions of the provider pass.
using InstallFn = void* (*)(const Provider& provider, const Invocation& invocation, Storage& storage);

// SetOps makes the Set<T> of a set key and adds elements to it.
struct SetOps {
    void* (*create)(Storage& storage) = nullptr;
    void (*add)(void* set, void* element) = nullptr;
};

// destroy ends the life of an object that lives in the memory of a locator. Its bytes hold nothing
// from then on, which the sanitizer is told, also when the destructor throws.
template <class T> void destroy(T* object) {
    struct Mark {
        const void* memory;
        ~Mark() { mark_unusable(memory, sizeof(T)); }
    } mark{object};
    std::destroy_at(object);
}

// DeleterWitness is a class for which no program specializes std::default_delete.
struct DeleterWitness {};

// default_delete_must_not_throw tells whether the standard library declares the call of
// std::default_delete noexcept. The standard does not, and lets a library do so; the standard
// library of LLVM does, and what the destructor of the pointee throws ends the program there.
inline constexpr bool default_delete_must_not_throw =
    noexcept(std::default_delete<DeleterWitness>()(static_cast<DeleterWitness*>(nullptr)));

// deleted_by_the_library tells whether the library ends the pointee of a std::unique_ptr<U, D>
// with delete, or with delete[] when U is an array, and not by the deleter of the pointer: with
// a standard library of that kind, for a std::default_delete that is declared noexcept, when the
// destructor of the object, or of the elements of the array, may throw. std::default_delete is
// specified to call delete, and delete[] for an array, so the same happens to the object, and
// what a destructor throws is not stopped on the way. Every other deleter is called.
template <class U, class D> consteval bool deleted_by_the_library() {
    if constexpr (default_delete_must_not_throw && std::same_as<D, std::default_delete<U>> &&
                  !std::is_bounded_array_v<U>) {
        // of an array, the class of its elements
        using Object = std::remove_all_extents_t<U>;
        // a class that is not defined here is not asked for its destructor
        if constexpr (requires(Object* object) { sizeof(Object); object->~Object(); }) {
            return noexcept(std::declval<D&>()(std::declval<std::remove_extent_t<U>*>())) &&
                   !std::is_nothrow_destructible_v<Object>;
        }
    }
    return false;
}

// A std::unique_ptr ends its pointee in a destructor that must not throw. The pointee is ended
// here instead, so that what its destructor throws is reported like that of any other component
// and does not end the program. (A std::shared_ptr offers no way to do the same.)
template <class U, class D> void destroy(std::unique_ptr<U, D>* handle) {
    struct End {
        std::unique_ptr<U, D>* handle;
        ~End() {
            std::destroy_at(handle);
            mark_unusable(handle, sizeof(std::unique_ptr<U, D>));
        }
    } end{handle};
    if (auto pointee = handle->release()) {
        if constexpr (!deleted_by_the_library<U, D>()) {
            handle->get_deleter()(pointee);
        } else if constexpr (std::is_array_v<U>) {
            delete[] pointee;
        } else {
            delete pointee;
        }
    }
}

template <class T> void* create_set(Storage& storage) {
    Set<T>* set = ::new (storage.allocate(sizeof(Set<T>), alignof(Set<T>))) Set<T>();
    storage.own(set, [](void* object) { destroy(static_cast<Set<T>*>(object)); });
    return set;
}

template <class T> void add_to_set(void* set, void* element) {
    SetAccess<T>::add(*static_cast<Set<T>*>(set), static_cast<T*>(element));
}

template <class T> constexpr SetOps set_ops() { return SetOps{&create_set<T>, &add_to_set<T>}; }

// ---- how a produced X becomes the component of a key K ----

template <class S> struct HandleTraits {
    static constexpr bool is_handle = false;
};
template <class U> struct HandleTraits<U*> {
    static constexpr bool is_handle = true;
    using Pointee = U;
    static U* get(U* handle) noexcept { return handle; }
};
template <class U, class D> struct HandleTraits<std::unique_ptr<U, D>> {
    static constexpr bool is_handle = true;
    using Pointee = U;
    static U* get(const std::unique_ptr<U, D>& handle) noexcept { return handle.get(); }
};
template <class U> struct HandleTraits<std::shared_ptr<U>> {
    static constexpr bool is_handle = true;
    using Pointee = U;
    static U* get(const std::shared_ptr<U>& handle) noexcept { return handle.get(); }
};

template <class S> struct ResourceTraits {
    static constexpr bool is_resource = false;
};
template <class V> struct ResourceTraits<Resource<V>> {
    static constexpr bool is_resource = true;
    using Value = V;
};

enum class Adaptation : std::uint8_t {
    // nothing fits
    none,
    // the produced object is kept as it is and the component is that object or a base of it
    value,
    // a reference, a pointer or a smart pointer is kept and the component is what it points to
    pointee,
    // the value of a Resource is the component; its release function runs before it is destroyed
    resource,
    // a K is constructed from what was produced
    converted,
};

template <class K, class X> consteval Adaptation adaptation_of() {
    if constexpr (std::is_void_v<X>) {
        return Adaptation::none;
    } else {
        using S = stored_t<X>;
        if constexpr (ResourceTraits<S>::is_resource) {
            return std::is_convertible_v<typename ResourceTraits<S>::Value*, K*> ? Adaptation::resource : Adaptation::none;
        } else if constexpr (std::same_as<S, K>) {
            return Adaptation::value;
        } else if constexpr (HandleTraits<S>::is_handle) {
            if constexpr (std::is_convertible_v<typename HandleTraits<S>::Pointee*, K*>) {
                return Adaptation::pointee;
            } else {
                return std::is_convertible_v<forwarded_t<X>, K> ? Adaptation::converted : Adaptation::none;
            }
        } else if constexpr (std::is_convertible_v<S*, K*>) {
            return Adaptation::value;
        } else {
            return std::is_convertible_v<forwarded_t<X>, K> ? Adaptation::converted : Adaptation::none;
        }
    }
}

// bindable reports whether a provider that produces X can make the component of the key K.
template <class K, class X>
concept bindable = adaptation_of<K, X>() != Adaptation::none;

template <class K, class X> consteval auto not_bindable() {
    return diagnostic("a provider that produces ", type_name<X>(), " cannot make the component ", type_name<K>(), ": ",
                      type_name<K>(), " is neither that type, nor a base class of it or of what it points to, nor "
                                      "implicitly constructible from it");
}

template <class T> void keep(Storage& storage, T* object) {
    if constexpr (!std::is_trivially_destructible_v<T>) {
        storage.own(object, [](void* kept) { destroy(static_cast<T*>(kept)); });
    } else if constexpr (sanitizer_gap != 0) {
        // Nothing is run for it. Under AddressSanitizer its life ends in its turn all the same:
        // its bytes are marked, so that a read after the locator was closed is reported.
        storage.own(object, [](void* kept) { mark_unusable(kept, sizeof(T)); });
    }
}

inline void fail(const Invocation& invocation, std::string_view message) {
    if (invocation.failure != nullptr) {
        invocation.failure->message = std::string(message);
    }
}

template <class K, class X> struct Install {
    using S = stored_t<X>;

    static void* run(const Provider& provider, const Invocation& invocation, Storage& storage) {
        static constexpr Adaptation how = adaptation_of<K, X>();
        if constexpr (how == Adaptation::value) {
            // the provider constructs the object where it will live
            void* at = storage.allocate(sizeof(S), alignof(S));
            if (!provider.invoke(invocation, at)) {
                return nullptr;
            }
            S* object = std::launder(static_cast<S*>(at));
            keep(storage, object);
            K* component = object;
            return component;
        } else if constexpr (how == Adaptation::pointee && std::is_pointer_v<S>) {
            // a reference or a pointer to an object that lives elsewhere: nothing is kept
            S pointer = nullptr;
            if (!provider.invoke(invocation, &pointer)) {
                return nullptr;
            }
            if (pointer == nullptr) {
                fail(invocation, "the provider returned a null pointer");
                return nullptr;
            }
            K* component = pointer;
            return component;
        } else if constexpr (how == Adaptation::pointee) {
            // a smart pointer: the locator keeps it, the component is what it points to
            void* at = storage.allocate(sizeof(S), alignof(S));
            if (!provider.invoke(invocation, at)) {
                return nullptr;
            }
            S* handle = std::launder(static_cast<S*>(at));
            keep(storage, handle);
            K* component = HandleTraits<S>::get(*handle);
            if (component == nullptr) {
                fail(invocation, "the provider returned a null pointer");
            }
            return component;
        } else if constexpr (how == Adaptation::resource) {
            void* at = storage.allocate(sizeof(S), alignof(S));
            if (!provider.invoke(invocation, at)) {
                return nullptr;
            }
            S* resource = std::launder(static_cast<S*>(at));
            // Two registrations, which run in the reverse order: the release function first, then
            // the destructor of the value, also when the release function throws. What either of
            // them throws is reported on its own.
            storage.own(resource, [](void* kept) { destroy(static_cast<S*>(kept)); });
            storage.own(resource, [](void* kept) {
                S* r = static_cast<S*>(kept);
                if (r->release) {
                    r->release(r->value);
                }
            });
            K* component = std::addressof(resource->value);
            return component;
        } else if constexpr (how == Adaptation::converted) {
            Temporary<X> produced;
            if (!provider.invoke(invocation, produced.storage())) {
                return nullptr;
            }
            produced.mark_constructed();
            K* component = ::new (storage.allocate(sizeof(K), alignof(K))) K(produced.forward());
            keep(storage, component);
            return component;
        } else {
            static_assert(false, not_bindable<K, X>());
        }
    }
};

// InstallModified runs a modification: the first argument of the invocation is the component as it
// is so far. A modification that returns nothing changed the component in place; one that returns
// something replaced it, and the earlier object stays alive, because the new one may refer to it.
template <class K, class X> struct InstallModified {
    static void* run(const Provider& provider, const Invocation& invocation, Storage& storage) {
        if constexpr (std::is_void_v<X>) {
            return provider.invoke(invocation, nullptr) ? invocation.arguments[0] : nullptr;
        } else {
            return Install<K, X>::run(provider, invocation, storage);
        }
    }
};

// describe_origin renders a position with the last two elements of the path, as "dir/file.cpp:12".
constexpr std::string describe_origin(const Position& origin) {
    const char* file = origin.file_name();
    std::size_t size = 0;
    while (file[size] != '\0') {
        ++size;
    }
    if (size == 0) {
        return "unknown position";
    }
    // the start of the last but one element of the path
    std::size_t start = 0;
    int separators = 0;
    for (std::size_t i = size; i-- > 0;) {
        if (file[i] == '/' && ++separators == 2) {
            start = i + 1;
            break;
        }
    }
    std::string out;
    for (std::size_t i = start; i < size; ++i) {
        out.push_back(file[i]);
    }
    out += ':';
    out += decimal(origin.line());
    return out;
}

// BindingData is a definition. Its address is its identity.
struct BindingData final : Counted {
    Key key;
    BindingKind kind = BindingKind::make;
    // tags is the condition of the binding: a conjunction of axis choices.
    std::vector<Choice> tags;
    // provider computes the component, the element or the modified component; a set declaration
    // has none.
    std::optional<Provider> provider;
    InstallFn install = nullptr;
    // set is filled for a set declaration and for its elements.
    SetOps set;
    std::source_location origin;
    // defects is what is wrong with the definition.
    std::vector<std::string> defects;
    // subcontext is the definition of a subcontext (a SubcontextData), for its binding only.
    Rc<Counted> subcontext;

    constexpr BindingData() = default;
    constexpr BindingData(const BindingData& other)
        : Counted(), key(other.key), kind(other.kind), tags(other.tags), provider(other.provider), install(other.install),
          set(other.set), origin(other.origin), defects(other.defects), subcontext(other.subcontext) {}
    // The definition is assigned; the count of references belongs to the object and stays.
    constexpr BindingData& operator=(const BindingData& other) {
        key = other.key;
        kind = other.kind;
        tags = other.tags;
        provider = other.provider;
        install = other.install;
        set = other.set;
        origin = other.origin;
        defects = other.defects;
        subcontext = other.subcontext;
        return *this;
    }
    // A definition that is built step by step is moved from one step to the next: during constant
    // evaluation every copy of its texts and lists counts against the limits of the compiler.
    constexpr BindingData(BindingData&& other) noexcept
        : Counted(), key(std::move(other.key)), kind(other.kind), tags(std::move(other.tags)),
          provider(std::move(other.provider)), install(other.install), set(other.set), origin(other.origin),
          defects(std::move(other.defects)), subcontext(std::move(other.subcontext)) {}
    constexpr BindingData& operator=(BindingData&& other) noexcept {
        key = std::move(other.key);
        kind = other.kind;
        tags = std::move(other.tags);
        provider = std::move(other.provider);
        install = other.install;
        set = other.set;
        origin = other.origin;
        defects = std::move(other.defects);
        subcontext = std::move(other.subcontext);
        return *this;
    }
};

}  // namespace detail

// Binding is one definition of a module.
//
// A binding is identified by the definition it comes from, not by its content: two definitions
// that look the same are two bindings, and one definition that reaches a module along several
// ways, through other modules, is one binding. Copies of a Binding are the same binding.
class Binding {
  public:
    constexpr explicit Binding(detail::Rc<detail::BindingData> data) : data_(std::move(data)) {}

    // key is the key the binding is for. For an element it is the key of the set.
    constexpr const Key& key() const noexcept { return data_->key; }
    constexpr BindingKind kind() const noexcept { return data_->kind; }
    // tags is the condition of the binding. A binding without tags applies under every activation.
    constexpr const std::vector<Choice>& tags() const noexcept { return data_->tags; }
    constexpr bool has_provider() const noexcept { return data_->provider.has_value(); }
    constexpr const Provider& provider() const { return *data_->provider; }
    // origin is where the binding was defined.
    constexpr const std::source_location& origin() const noexcept { return data_->origin; }
    // defects is what is wrong with the definition; Module::validate reports it.
    constexpr const std::vector<std::string>& defects() const noexcept { return data_->defects; }

    constexpr const detail::BindingData& data() const noexcept { return *data_; }

    // describe_body renders what the binding does, its condition and where it is defined.
    constexpr std::string describe_body() const {
        std::string out = has_provider() ? provider().to_string() : std::string("(nothing)");
        if (!tags().empty()) {
            out += " {" + detail::describe_choices(tags()) + "}";
        }
        out += " (" + detail::describe_origin(origin()) + ")";
        return out;
    }

    // to_string renders the binding on one line.
    constexpr std::string to_string() const {
        std::string out = detail::text(dicxx::to_string(kind()));
        out += ' ';
        out += key().to_string();
        if (!tags().empty()) {
            out += " {" + detail::describe_choices(tags()) + "}";
        }
        if (!defects().empty()) {
            out += " !! " + detail::join(defects(), "; ");
        } else if (has_provider()) {
            out += " := " + provider().to_string();
        }
        out += " (" + detail::describe_origin(origin()) + ")";
        return out;
    }

    // Two bindings are equal when they are the same definition.
    friend constexpr bool operator==(const Binding& a, const Binding& b) noexcept { return a.data_ == b.data_; }

    // identity_hash is a hash that equal bindings share; different bindings may share it too.
    constexpr std::uint64_t identity_hash() const noexcept {
        constexpr std::uint64_t mix = 0x9E3779B97F4A7C15ULL;
        std::uint64_t hash = key().hash();
        hash = (hash ^ origin().line()) * mix;
        hash = (hash ^ origin().column()) * mix;
        hash = (hash ^ static_cast<std::uint64_t>(kind())) * mix;
        return hash;
    }

  private:
    detail::Rc<detail::BindingData> data_;
};

namespace detail {

struct BindingIdentityHash {
    constexpr std::uint64_t operator()(const Binding& binding) const noexcept { return binding.identity_hash(); }
};

struct KeyHash {
    constexpr std::uint64_t operator()(const Key& key) const noexcept { return key.hash(); }
};

}  // namespace detail

}  // namespace dicxx
