// The identity of a C++ type as a value that exists both during constant evaluation and at run
// time: std::meta::info is confined to the former, std::type_index to the latter.
#pragma once

#include "dicxx/version.hpp"

#include <cstdint>
#if DICXX_REFLECTION
#include <meta>
#endif
#include <string>
#include <string_view>
#include <type_traits>

#if !DICXX_REFLECTION
#include "dicxx/detail/printed.hpp"
#endif
#include "dicxx/detail/text.hpp"

namespace dicxx {

namespace detail {

constexpr std::uint64_t fnv1a(std::string_view text, std::uint64_t seed = 14695981039346656037ULL) {
    constexpr std::uint64_t prime = 1099511628211ULL;
    std::uint64_t hash = seed;
    for (char c : text) {
        hash ^= static_cast<unsigned char>(c);
        hash *= prime;
    }
    return hash;
}

constexpr void replace_all(std::string& text, std::string_view what, std::string_view with) {
    for (std::size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + with.size())) {
        text.replace(at, what.size(), with);
    }
}

// type_name is the name of a type for people: what the compiler prints for it, with the closing
// brackets of nested templates together, as they are written, and with the spelling of the
// standard string types that a program uses.
#if DICXX_REFLECTION
template <class T> consteval std::string_view type_name() {
    std::string name = text(std::meta::display_string_of(^^T));
    // one pass leaves every other space of "> > >"
    while (name.find("> >") != std::string::npos) {
        replace_all(name, "> >", ">>");
    }
    replace_all(name, "std::__cxx11::basic_string<char>", "std::string");
    replace_all(name, "std::basic_string_view<char>", "std::string_view");
    replace_all(name, "__cxx11::", "");
    return std::string_view(std::define_static_string(name), name.size());
}
#else
// Without static reflection it is what the compiler prints for the type in __PRETTY_FUNCTION__,
// which GCC and Clang spell differently: detail/printed.hpp says how far the two are brought
// together.
template <class T> consteval std::string_view type_name() { return printed_type<T>(); }
#endif

// TypeTag is what a type throws to be recognised, see TypeDescriptor.
template <class T> struct TypeTag {};

// announce_type throws the tag of T. It exists for constant evaluation only: in a running
// program it does nothing, and nothing calls it.
template <class T> constexpr void announce_type() {
    if consteval {
        throw TypeTag<T>{};
    }
}

// recognise_type reports whether an announce function is that of T: whether what it throws is
// caught as the tag of T. The language decides it, exactly; no name and no position is compared.
template <class T> constexpr bool recognise_type(void (*announce)()) {
    if consteval {
        try {
            announce();
        } catch (const TypeTag<T>&) {
            return true;
        } catch (...) {
        }
    }
    return false;
}

// TypeDescriptor is the one static object that stands for a type: the linker makes the
// descriptors of all translation units one. Its address and its two functions are the same
// whatever a unit sees of the type. Its name is not: a compiler may print one type in two ways
// (GCC prints a specialisation the way a unit first wrote it, with or without an argument that
// has a default), and a unit may have the one text folded into its code and another unit the
// other. So nothing but messages may depend on the name in a running program. The name is a text
// of its own with its own length in either frontend, never an object whose size a unit decides:
// the address and the length of a name are always those of one text.
struct TypeDescriptor {
    const char* name;
    std::size_t name_size;
    // hash is the hash of the name, for the tables of a constant evaluation; see TypeId::hash
    std::uint64_t hash;
    void (*announce)();
    bool (*recognise)(void (*announce)());
    bool is_type;
};

template <class T> consteval TypeDescriptor describe_type() {
    std::string_view name = type_name<T>();
    return TypeDescriptor{name.data(), name.size(), fnv1a(name), &announce_type<T>, &recognise_type<T>, true};
}

template <class T> inline constexpr TypeDescriptor type_descriptor = describe_type<T>();

// NoType stands in where there is no type, so that a pointer to a descriptor is never null.
struct NoType;
inline constexpr TypeDescriptor no_type_descriptor{"<no type>", 9, 0, &announce_type<NoType>, &recognise_type<NoType>, false};

struct TypeAccess;

}  // namespace detail

// TypeId identifies a type. Two are equal exactly when they were made for the same type: an alias
// and its target are one type, a class and its base are two, and so are T and const T& (a key
// uses the type without qualifiers, see key_of).
//
// At run time the identity is the address of one static object per type, which the linker makes
// one for all translation units of a program. During constant evaluation such addresses cannot be
// compared: GCC does not accept the comparison as a constant expression when it is told not to
// assume that an address is not null, which -fsanitize=undefined does. There the language tells
// the types apart: every type can throw a tag of itself, and a type recognises its own tag by
// catching it (exceptions during constant evaluation, P3068). Both ways are exact.
//
// A compiler without P3068 has only the addresses, during constant evaluation as well. Clang, the
// compiler that this was written for, accepts their comparison there under every set of flags that
// was tried (probes/classic_identity.cpp).
//
// The name is for people and is not an identity: two types can print alike, and one type can
// print in two ways in two translation units.
class TypeId {
  public:
    // The default TypeId stands for no type.
    constexpr TypeId() noexcept = default;

    constexpr explicit operator bool() const noexcept { return descriptor_->is_type; }
    constexpr std::string_view name() const noexcept { return std::string_view(descriptor_->name, descriptor_->name_size); }
    // hash is for the tables of one constant evaluation or of one run of a program; it is no
    // identifier of the type, and the two differ. In a running program it is made of the address
    // of the descriptor, which is one for all translation units. During constant evaluation an
    // address is no number, and the hash is that of the printed name; a constant evaluation
    // happens within one unit, where one type has one name.
    constexpr std::uint64_t hash() const noexcept {
        if consteval {
            return descriptor_->hash;
        } else {
            const std::uint64_t mixed = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(descriptor_)) *
                                        0x9E3779B97F4A7C15ULL;
            // the low bits of an address say little: fold the high ones in
            return mixed ^ (mixed >> 32);
        }
    }

    friend constexpr bool operator==(const TypeId& a, const TypeId& b) noexcept {
#if DICXX_CONSTEXPR_EXCEPTIONS
        if consteval {
            // the hash first: it is cheap, and equal for one type
            return a.descriptor_->hash == b.descriptor_->hash && a.descriptor_->recognise(b.descriptor_->announce);
        } else {
            return a.descriptor_ == b.descriptor_;
        }
#else
        // the two functions of the descriptors are not called: nothing can be thrown here
        return a.descriptor_ == b.descriptor_;
#endif
    }

  private:
    template <class T> friend constexpr TypeId type_id() noexcept;
    friend struct detail::TypeAccess;
    constexpr explicit TypeId(const detail::TypeDescriptor* descriptor) noexcept : descriptor_(descriptor) {}

    const detail::TypeDescriptor* descriptor_ = &detail::no_type_descriptor;
};

// type_id returns the identity of T exactly as written, with references and qualifiers.
template <class T> constexpr TypeId type_id() noexcept { return TypeId(&detail::type_descriptor<T>); }

namespace detail {

// TypeAccess converts between a TypeId and the static object behind it, for tables that are
// computed during constant evaluation and read at run time.
struct TypeAccess {
    static constexpr const TypeDescriptor* descriptor(TypeId type) noexcept { return type.descriptor_; }
    static constexpr TypeId restore(const TypeDescriptor* descriptor) noexcept { return TypeId(descriptor); }
};

}  // namespace detail

}  // namespace dicxx
