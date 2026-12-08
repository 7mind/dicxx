// What the compiler prints for a type, for a function and for the value of an enumeration, read
// without static reflection: from __PRETTY_FUNCTION__ of a function template that has the entity
// as its template argument. This is where the frontend without reflection has its names from.
//
// A printed name is for people. It is never an identity: two types can print alike, and the
// compilers spell one type in different ways. The spelling of Clang is brought closer to that of
// GCC where that costs little, because the first users of the library read the latter:
//
//     GCC                               Clang
//     const app::Server&                const app::Server &
//     app::{anonymous}::Hidden          app::(anonymous namespace)::Hidden
//     std::vector<std::vector<int> >    std::vector<std::vector<int>>        both become ...>>
//     int(app::Server&)                 int (app::Server &)
//     std::__cxx11::basic_string<char>  std::basic_string<char>              both become std::string
//
// What stays different: the name of a closure ("app::<lambda(int)>" and "app::(lambda at
// file.cpp:3:9)"), of a type that is local to a function, of the integer types ("long unsigned
// int" and "unsigned long"), of an array, of a const pointer, and of a template argument that is
// a value.
//
// Nothing here compares addresses or searches with the functions of std::string_view: GCC refuses
// both for static objects during constant evaluation under -fsanitize=undefined (see TypeId).
#pragma once

#include <cstddef>
#include <string_view>

// signature_of_type and signature_of_value return what the compiler calls the function: a text
// that spells the template argument.
//
// They have a namespace to themselves. GCC leaves out the namespace of the function where it
// qualifies a name in __PRETTY_FUNCTION__: in a function of dicxx::detail it writes "StateOf<int>"
// for dicxx::detail::StateOf<int>. Nothing else is declared in this one, so that every name is
// written in full.
namespace dicxx::detail::signatures {

template <class T> constexpr const char* signature_of_type() noexcept { return __PRETTY_FUNCTION__; }
template <auto Value> constexpr const char* signature_of_value() noexcept { return __PRETTY_FUNCTION__; }

}  // namespace dicxx::detail::signatures

namespace dicxx::detail {

using signatures::signature_of_type;
using signatures::signature_of_value;

constexpr std::size_t length_of(const char* text) noexcept {
    std::size_t length = 0;
    while (text[length] != '\0') {
        ++length;
    }
    return length;
}

// found_at reports whether a text has the given characters at a position.
constexpr bool found_at(const char* text, std::size_t size, std::size_t at, std::string_view what) noexcept {
    if (at > size || what.size() > size - at) {
        return false;
    }
    for (std::size_t i = 0; i < what.size(); ++i) {
        if (text[at + i] != what[i]) {
            return false;
        }
    }
    return true;
}

// SignatureFrame says where a signature spells its template argument: after `before` characters
// and before the last `after`.
struct SignatureFrame {
    std::size_t before;
    std::size_t after;
    bool known;
};

// frame_of finds the frame in the signature of an argument whose spelling is known. The argument
// is the last thing a signature spells, so its last occurrence is taken.
constexpr SignatureFrame frame_of(const char* signature, std::string_view spelling) noexcept {
    const std::size_t size = length_of(signature);
    for (std::size_t at = size; at-- > 0;) {
        if (found_at(signature, size, at, spelling)) {
            return SignatureFrame{at, size - at - spelling.size(), true};
        }
    }
    return SignatureFrame{0, 0, false};
}

inline constexpr SignatureFrame type_frame = frame_of(signature_of_type<int>(), "int");
inline constexpr SignatureFrame value_frame = frame_of(signature_of_value<true>(), "true");
static_assert(type_frame.known && value_frame.known,
              "dicxx: this compiler writes __PRETTY_FUNCTION__ in a form that the library cannot read names from");

// Printed<Capacity> is a text of at most Capacity characters as a value, which a template can be
// given as an argument.
template <std::size_t Capacity> struct Printed {
    char characters[Capacity + 1]{};
    std::size_t size = 0;

    constexpr std::string_view view() const noexcept { return std::string_view(characters, size); }
};

// replace_every replaces every occurrence of `what` by `with`, which must not be longer, and
// returns the new size of the text.
constexpr std::size_t replace_every(char* text, std::size_t size, std::string_view what, std::string_view with) noexcept {
    std::size_t out = 0;
    for (std::size_t at = 0; at < size;) {
        if (found_at(text, size, at, what)) {
            for (char c : with) {
                text[out++] = c;
            }
            at += what.size();
        } else {
            text[out++] = text[at++];
        }
    }
    return out;
}

// remove_at removes one character and returns the new size of the text.
constexpr std::size_t remove_at(char* text, std::size_t size, std::size_t at) noexcept {
    for (std::size_t i = at; i + 1 < size; ++i) {
        text[i] = text[i + 1];
    }
    return size - 1;
}

#if defined(__clang__)

// close_function_types removes the space that Clang writes between the result of a function type
// and its parameters: "int (app::Server &)" becomes "int(app::Server &)". The space stays before
// a declarator, "int (*)(int)" and "int (app::Functor::*)(int) const", which both compilers write
// alike, before what is no list of parameters at all, "(lambda at file.cpp:3:9)", and after a
// comma.
constexpr std::size_t close_function_types(char* text, std::size_t size) noexcept {
    for (std::size_t at = 1; at + 1 < size; ++at) {
        if (text[at] != ' ' || text[at + 1] != '(' || text[at - 1] == ',') {
            continue;
        }
        const std::size_t open = at + 1;
        std::size_t close = open;
        for (std::size_t depth = 0; close < size; ++close) {
            if (text[close] == '(') {
                ++depth;
            } else if (text[close] == ')' && --depth == 0) {
                break;
            }
        }
        if (close == size) {
            continue;
        }
        const bool declarator = text[open + 1] == '*' || text[open + 1] == '&' ||
                                (close >= open + 3 && found_at(text, size, close - 3, "::*"));
        const bool described = found_at(text, size, open + 1, "lambda at ") || found_at(text, size, open + 1, "unnamed ") ||
                               found_at(text, size, open + 1, "anonymous ");
        if (!declarator && !described) {
            size = remove_at(text, size, at);
        }
    }
    return size;
}

#endif

// spell_type brings the printed name of a type to the spelling of the library, in place, and
// returns its new size: the closing brackets of nested templates together, as they are written,
// and the standard string types as a program names them. No step makes the text longer.
constexpr std::size_t spell_type(char* text, std::size_t size) noexcept {
#if defined(__clang__)
    size = replace_every(text, size, "(anonymous namespace)", "{anonymous}");
    size = close_function_types(text, size);
    size = replace_every(text, size, " &", "&");
    size = replace_every(text, size, " *", "*");
    size = replace_every(text, size, "std::basic_string<char>", "std::string");
#endif
    // one pass leaves every other space of "> > >"
    for (std::size_t before = size + 1; size != before;) {
        before = size;
        size = replace_every(text, size, "> >", ">>");
    }
    size = replace_every(text, size, "std::__cxx11::basic_string<char>", "std::string");
    size = replace_every(text, size, "std::basic_string_view<char>", "std::string_view");
    size = replace_every(text, size, "__cxx11::", "");
    return size;
}

// spell_function brings the printed value of a pointer to a function to the name of the function
// with the namespaces and classes around it, "app::Outer::make": Clang writes an ampersand before
// it, and the two compilers name a namespace without a name in two ways.
constexpr std::size_t spell_function(char* text, std::size_t size) noexcept {
    if (size > 0 && text[0] == '&') {
        size = remove_at(text, size, 0);
    }
    size = replace_every(text, size, "(anonymous namespace)", "(anonymous)");
    size = replace_every(text, size, "{anonymous}", "(anonymous)");
    return size;
}

// framed copies the part of a signature that spells the template argument.
template <std::size_t Capacity> constexpr Printed<Capacity> framed(const char* signature, SignatureFrame frame) noexcept {
    Printed<Capacity> out;
    for (std::size_t i = 0; i < Capacity; ++i) {
        out.characters[i] = signature[frame.before + i];
    }
    out.size = Capacity;
    return out;
}

// printed_size is the number of characters with which a signature spells its template argument.
constexpr std::size_t printed_size(const char* signature, SignatureFrame frame) noexcept {
    return length_of(signature) - frame.before - frame.after;
}

// ---- where a name stays ----
//
// A name that a constant evaluation computed has to be in static storage for the running program
// to read it, and this frontend has no std::define_static_string. The name gets its storage as a
// template argument: for every value that a template is given the compiler keeps one object, the
// same wherever that value is computed.
//
// What it must not be is a variable per type, of as many characters as the type prints with. One
// type prints in two ways in two translation units of one program: GCC prints a specialisation the
// way a unit first wrote it, with or without an argument that has a default, and Clang names a
// closure by its file, as the file was given to the compiler. Such a variable is one for the
// linker and would be defined with two sizes; the linker keeps one definition, and the other unit
// reads it with its own length, beyond its end. So nothing here has a type or a size that follows
// what a unit prints, unless that size is one of its template arguments. A name that two units
// print differently is two texts, each with its own length, and a unit hands out the address and
// the length of the same one.

// kept_text returns the text that it is given as its argument, in static storage: the text ends
// with a null character there.
template <auto Text> consteval std::string_view kept_text() noexcept { return Text.view(); }

// close_text fills what a text leaves unused of its capacity with null characters: one text is
// then one value, whatever stood there while it was made.
template <std::size_t Capacity> constexpr void close_text(Printed<Capacity>& text) noexcept {
    for (std::size_t at = text.size; at <= Capacity; ++at) {
        text.characters[at] = '\0';
    }
}

// spelled_type returns the name of a type in the spelling of the library, from the signature that
// spells it with Capacity characters.
template <std::size_t Capacity> consteval Printed<Capacity> spelled_type(const char* signature) noexcept {
    Printed<Capacity> out = framed<Capacity>(signature, type_frame);
    out.size = spell_type(out.characters, out.size);
    close_text(out);
    return out;
}

// spelled_function does the same for the name of the function that a constant pointer points to.
template <std::size_t Capacity> consteval Printed<Capacity> spelled_function(const char* signature) noexcept {
    Printed<Capacity> out = framed<Capacity>(signature, value_frame);
    out.size = spell_function(out.characters, out.size);
    close_text(out);
    return out;
}

// printed_type returns the name of a type in the spelling of the library, as this translation
// unit prints it.
template <class T> consteval std::string_view printed_type() noexcept {
    return kept_text<spelled_type<printed_size(signature_of_type<T>(), type_frame)>(signature_of_type<T>())>();
}

// printed_function returns the qualified name of the function that a constant pointer points to.
template <auto Function> consteval std::string_view printed_function() noexcept {
    return kept_text<spelled_function<printed_size(signature_of_value<Function>(), value_frame)>(signature_of_value<Function>())>();
}

// printed_value returns what the compiler writes for a value, "app::Mode::prod" for an enumerator
// and "(app::Mode)7" for a value of an enumeration that is none, where the signature has it. It
// is for constant evaluation: nothing is kept of it.
template <auto Value> consteval std::string_view printed_value() noexcept {
    const char* signature = signature_of_value<Value>();
    return std::string_view(signature + value_frame.before, printed_size(signature, value_frame));
}

// identifier_at returns where the identifier starts in a printed name: after the last "::".
constexpr std::size_t identifier_at(std::string_view printed) noexcept {
    for (std::size_t at = printed.size(); at-- > 1;) {
        if (printed[at] == ':' && printed[at - 1] == ':') {
            return at + 1;
        }
    }
    return 0;
}

// identifier_size is the number of characters of the identifier at the end of a printed name.
constexpr std::size_t identifier_size(std::string_view printed) noexcept { return printed.size() - identifier_at(printed); }

// The identifier at the end of a printed name is copied into a text of its own, which ends with
// a null character, and is not pointed at where it stands in the name. GCC 16.2 takes a pointer
// into the middle of an array of characters that a constant evaluation filled for a text without
// an end, and warns wherever the length of that text is taken (-Wstringop-overread, with
// optimisation; the length that it computes is the right one).
template <std::size_t Size> consteval Printed<Size> last_identifier(std::string_view printed) noexcept {
    Printed<Size> out;
    const std::size_t from = printed.size() - Size;
    for (std::size_t i = 0; i < Size; ++i) {
        out.characters[i] = printed[from + i];
    }
    out.size = Size;
    return out;
}

// type_identifier returns the identifier of a type that has one, "Mode" for app::Mode, as a text
// that ends with a null character.
template <class T> consteval const char* type_identifier() noexcept {
    return kept_text<last_identifier<identifier_size(printed_type<T>())>(printed_type<T>())>().data();
}

// value_identifier returns the identifier of the enumerator that a value is printed as, "prod" for
// app::Mode::prod, as a text that ends with a null character.
template <auto Value> consteval const char* value_identifier() noexcept {
    return kept_text<last_identifier<identifier_size(printed_value<Value>())>(printed_value<Value>())>().data();
}

}  // namespace dicxx::detail
