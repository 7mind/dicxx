// The identity of a C++ type as a value that exists both during constant evaluation and at run
// time: std::meta::info is confined to the former, std::type_index to the latter.
#pragma once

#include "dicxx/version.hpp"

#include <cstdint>
#include <meta>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>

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

// identity_of is a text that differs for different types of one translation unit. The printed
// name of a type is not such a text: two closure types of one function print alike. So the
// position of the declaration of every class and enumeration is added, with its file, also inside
// template arguments.
consteval std::string identity_of(std::meta::info type) {
    type = std::meta::dealias(type);
    std::string out = text(std::meta::display_string_of(type));
    if (std::meta::is_const_type(type) || std::meta::is_volatile_type(type)) {
        return out + "|cv " + identity_of(std::meta::remove_cv(type));
    }
    if (std::meta::is_pointer_type(type)) {
        return out + "|* " + identity_of(std::meta::remove_pointer(type));
    }
    if (std::meta::is_reference_type(type)) {
        return out + "|& " + identity_of(std::meta::remove_reference(type));
    }
    if (std::meta::is_array_type(type)) {
        return out + "|[] " + identity_of(std::meta::remove_extent(type));
    }
    if (std::meta::is_class_type(type) || std::meta::is_union_type(type) || std::meta::is_enum_type(type)) {
        std::source_location where = std::meta::source_location_of(type);
        out += '@';
        out += std::string_view(where.file_name());
        out += ':';
        out += decimal(where.line());
        out += ':';
        out += decimal(where.column());
        if (std::meta::has_template_arguments(type)) {
            out += '<';
            for (std::meta::info argument : std::meta::template_arguments_of(type)) {
                out += std::meta::is_type(argument) ? identity_of(argument) : text(std::meta::display_string_of(argument));
                out += ',';
            }
            out += '>';
        }
    }
    return out;
}

// TypeDescriptor is the one static object that stands for a type.
struct TypeDescriptor {
    const char* name;
    std::size_t name_size;
    const char* identity;
    std::size_t identity_size;
    std::uint64_t hash;
};

template <class T> consteval TypeDescriptor describe_type() {
    std::string_view name = type_name<T>();
    std::string identity = identity_of(^^T);
    return TypeDescriptor{name.data(), name.size(), std::define_static_string(identity), identity.size(), fnv1a(identity)};
}

template <class T> inline constexpr TypeDescriptor type_descriptor = describe_type<T>();

inline constexpr TypeDescriptor no_type_descriptor{"<no type>", 9, "", 0, 0};

struct TypeAccess;

}  // namespace detail

// TypeId identifies a type. Two are equal exactly when they were made for the same type: an alias
// and its target are one type, a class and its base are two, and so are T and const T& (a key
// uses the type without qualifiers, see key_of).
//
// At run time the identity is the address of one static object per type, which the linker makes
// one for all translation units of a program. During constant evaluation it is a text made of the
// printed name of the type and the positions of the declarations it involves (file, line and
// column): GCC does not accept comparisons of the addresses of such objects as constant
// expressions when it is told not to assume that an address is not null, which
// -fsanitize=undefined does. The two agree for the types of one translation unit, short of two
// types that print alike and are declared at one position, which takes a macro that expands to
// two closures.
//
// The name is for people and is not an identity. The hash is derived from the text, so it is the
// same in every run and during constant evaluation.
class TypeId {
  public:
    // The default TypeId stands for no type.
    constexpr TypeId() noexcept = default;

    constexpr explicit operator bool() const noexcept { return descriptor_->identity_size != 0; }
    constexpr std::string_view name() const noexcept { return std::string_view(descriptor_->name, descriptor_->name_size); }
    constexpr std::uint64_t hash() const noexcept { return descriptor_->hash; }

    friend constexpr bool operator==(const TypeId& a, const TypeId& b) noexcept {
        if consteval {
            return a.descriptor_->hash == b.descriptor_->hash && a.identity() == b.identity();
        } else {
            return a.descriptor_ == b.descriptor_;
        }
    }

  private:
    template <class T> friend constexpr TypeId type_id() noexcept;
    friend struct detail::TypeAccess;
    constexpr explicit TypeId(const detail::TypeDescriptor* descriptor) noexcept : descriptor_(descriptor) {}
    constexpr std::string_view identity() const noexcept {
        return std::string_view(descriptor_->identity, descriptor_->identity_size);
    }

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
