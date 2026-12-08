// The names that the library gives to types, for people: in plans, in reports and in the
// diagnostics of the compiler.
//
// The frontend with static reflection asks the compiler for the name of a type, the frontend
// without reads it from __PRETTY_FUNCTION__ (dicxx/detail/printed.hpp). With one compiler the two
// give the same names: every expectation of this file is checked by both. Another compiler
// spells some types in another way; where Clang does, its spelling stands beside that of GCC.
// And Clang names some types of the standard library as that library tells it to: where the
// standard library of LLVM does, the name with it stands beside the name with that of GCC.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "dicxx/key.hpp"
#include "dicxx/type_id.hpp"

namespace app {

struct Server {};
enum class Mode { test, prod };
template <class T> struct Box {};
template <class T, class U = int> struct Pair {};
template <auto V> struct Number {};
// a template argument with a default, and one specialisation that is written with it before its
// name is asked for
template <class T, int N = 7> struct WithDefault {};
using WrittenOut = WithDefault<long, 7>;

namespace {
struct Hidden {};
}  // namespace

inline constexpr auto closure = [](int x) { return x; };
inline constexpr int line_of_closure = __LINE__ - 1;

struct Outer {
    struct Inner {};
    int member = 0;
    int method(long) const { return 0; }
};

inline auto local() {
    struct Local {};
    return Local{};
}

}  // namespace app

namespace {

struct TopHidden {};

// name_of is the name that the library has for a type.
template <class T> constexpr std::string_view name_of() { return dicxx::type_id<T>().name(); }

// SPELLED checks the name of a type, which both compilers spell alike.
#define SPELLED(expected, ...)                                                                                         \
    static_assert(name_of<__VA_ARGS__>() == expected);                                                                 \
    CHECK_EQ((name_of<__VA_ARGS__>()), expected)

// SPELLED_BY checks the name of a type that GCC spells in one way and Clang in another.
#if defined(__clang__)
#define SPELLED_BY(gcc, clang, ...) SPELLED(clang, __VA_ARGS__)
#else
#define SPELLED_BY(gcc, clang, ...) SPELLED(gcc, __VA_ARGS__)
#endif

// SPELLED_WITH checks the name of a type of the standard library that has one name with the
// standard library of GCC, whichever compiler prints it, and another with that of LLVM.
#if defined(_LIBCPP_VERSION)
#define SPELLED_WITH(libstdcxx, libcxx, ...) SPELLED(libcxx, __VA_ARGS__)
#else
#define SPELLED_WITH(libstdcxx, libcxx, ...) SPELLED(libstdcxx, __VA_ARGS__)
#endif

}  // namespace

TEST(classes_references_and_pointers) {
    SPELLED("app::Server", app::Server);
    SPELLED("const app::Server", const app::Server);
    SPELLED("app::Server&", app::Server&);
    SPELLED("const app::Server&", const app::Server&);
    SPELLED("app::Server&&", app::Server&&);
    SPELLED("app::Server*", app::Server*);
    SPELLED("const app::Server*", const app::Server*);
    SPELLED("app::Outer::Inner", app::Outer::Inner);
    SPELLED("app::Mode", app::Mode);
    SPELLED("void", void);
    SPELLED("std::nullptr_t", std::nullptr_t);
    // Clang writes no space before the const of a pointer that is const, and none before the
    // bounds of an array
    SPELLED_BY("app::Server* const", "app::Server*const", app::Server* const);
    SPELLED_BY("const app::Server* const*", "const app::Server*const*", const app::Server* const*);
    SPELLED_BY("app::Server [3]", "app::Server[3]", app::Server[3]);
    SPELLED_BY("const app::Server (&)[3]", "const app::Server (&)[3]", const app::Server (&)[3]);
}

TEST(the_integer_types_are_spelled_by_the_compiler) {
    SPELLED("int", int);
    SPELLED("char", char);
    SPELLED("signed char", signed char);
    SPELLED("unsigned char", unsigned char);
    SPELLED("bool", bool);
    SPELLED("double", double);
    SPELLED("long double", long double);
    SPELLED_BY("unsigned int", "unsigned int", unsigned);
    SPELLED_BY("long int", "long", long);
    SPELLED_BY("long unsigned int", "unsigned long", unsigned long);
    SPELLED_BY("long long int", "long long", long long);
    SPELLED_BY("short int", "short", short);
    SPELLED_BY("short unsigned int", "unsigned short", unsigned short);
    // an alias is its target, and has the name of the target
    SPELLED_BY("long unsigned int", "unsigned long", std::size_t);
}

TEST(templates) {
    SPELLED("app::Box<int>", app::Box<int>);
    // the closing brackets of nested templates stand together, as they are written
    SPELLED("app::Box<app::Box<app::Box<const app::Server&>>>", app::Box<app::Box<app::Box<const app::Server&>>>);
    // an argument that has its default is not written
    SPELLED("app::Pair<int>", app::Pair<int>);
    SPELLED_BY("app::Pair<int, long int>", "app::Pair<int, long>", app::Pair<int, long>);
    // arguments that are values
    SPELLED("app::Number<1>", app::Number<1>);
    SPELLED("app::Number<'a'>", app::Number<'a'>);
    SPELLED("app::Number<true>", app::Number<true>);
    SPELLED("app::Number<app::Mode::prod>", app::Number<app::Mode::prod>);
    SPELLED("app::Number<nullptr>", app::Number<nullptr>);
    // two types that GCC prints alike; Clang tells them apart
    SPELLED_BY("app::Number<1>", "app::Number<1U>", app::Number<1u>);
    CHECK(dicxx::type_id<app::Number<1>>() != dicxx::type_id<app::Number<1u>>());
}

TEST(functions_and_pointers_to_members) {
    // Clang writes "int (app::Server &)": the space goes, as GCC has none
    SPELLED("int(app::Server&)", int(app::Server&));
    SPELLED("int(app::Server&, const std::string&)", int(app::Server&, const std::string&));
    SPELLED("void()", void());
    SPELLED("int (*)(int)", int (*)(int));
    SPELLED("int (&)(int)", int (&)(int));
    SPELLED("int (*)(int) noexcept", int (*)(int) noexcept);
    SPELLED("int app::Outer::*", int app::Outer::*);
    SPELLED_BY("int (app::Outer::*)(long int) const", "int (app::Outer::*)(long) const", int (app::Outer::*)(long) const);
}

TEST(the_types_of_the_standard_library) {
    // the string types have the names that a program writes
    SPELLED("std::string", std::string);
    SPELLED("const std::string&", const std::string&);
    SPELLED("std::string_view", std::string_view);
    SPELLED("std::vector<int>", std::vector<int>);
    SPELLED("std::vector<std::string>", std::vector<std::string>);
    SPELLED("std::vector<std::vector<int>>", std::vector<std::vector<int>>);
    SPELLED("std::map<std::string, int>", std::map<std::string, int>);
    SPELLED("std::unique_ptr<app::Server>", std::unique_ptr<app::Server>);
    SPELLED("std::shared_ptr<app::Server>", std::shared_ptr<app::Server>);
    SPELLED("std::optional<app::Server>", std::optional<app::Server>);
    SPELLED("std::function<int(app::Server&)>", std::function<int(app::Server&)>);
    SPELLED("std::function<app::Server(int, std::string)>", std::function<app::Server(int, std::string)>);
    SPELLED("std::pair<int, app::Server*>", std::pair<int, app::Server*>);
    // GCC writes the string in full where it is an argument of a pack of template parameters
    SPELLED_BY("std::variant<int, std::basic_string<char, std::char_traits<char>, std::allocator<char>>>",
               "std::variant<int, std::string>", std::variant<int, std::string>);
}

TEST(the_types_that_a_standard_library_names_itself) {
    // The streams and the other strings are specialisations of templates, and are written as
    // such with the standard library of GCC. The standard library of LLVM says by which name each
    // of them goes, and Clang writes that name.
    SPELLED_WITH("std::basic_ostream<char>", "std::ostream", std::ostream);
    SPELLED_WITH("std::basic_ostream<char>&", "std::ostream&", std::ostream&);
    SPELLED_WITH("std::vector<std::basic_ostream<char>*>", "std::vector<std::ostream*>", std::vector<std::ostream*>);
    SPELLED_WITH("std::function<void(std::basic_ostream<char>&)>", "std::function<void(std::ostream&)>",
                 std::function<void(std::ostream&)>);
    SPELLED_WITH("std::basic_string<wchar_t>", "std::wstring", std::wstring);
    SPELLED_WITH("std::basic_string_view<wchar_t>", "std::wstring_view", std::wstring_view);
    // one type all the same, by whichever name
    CHECK(dicxx::type_id<std::ostream>() == dicxx::type_id<std::basic_ostream<char>>());
    CHECK_EQ(dicxx::key_of<std::ostream>("log").to_string(), std::string(name_of<std::ostream>()) + "@log");
}

TEST(what_has_no_name_of_its_own) {
    // a namespace without a name is written as GCC writes it; Clang says "(anonymous namespace)"
    SPELLED("app::{anonymous}::Hidden", app::Hidden);
    SPELLED("{anonymous}::TopHidden", TopHidden);
    SPELLED("app::Box<app::{anonymous}::Hidden>", app::Box<app::Hidden>);
    // GCC names a closure by its parameters, Clang by where it stands: the file as the compiler
    // was given it, without the directory of the project (-fmacro-prefix-map), the line and the
    // column.
#if defined(__clang__)
    CHECK_EQ(name_of<decltype(app::closure)>(),
             std::format("const app::(lambda at tests/functoid/type_name_test.cpp:{}:33)", app::line_of_closure));
#else
    SPELLED("const app::<lambda(int)>", decltype(app::closure));
#endif
    // a type that is local to a function is named with the function by GCC, and without by Clang
    SPELLED_BY("app::local()::Local", "Local", decltype(app::local()));
}

// Found by review: the documents said that one compiler has the same names in both frontends,
// and std::span<const int> was "std::span<const int, 18446744073709551615>" with static
// reflection and "std::span<const int>" without, in a unit that includes the whole library. GCC
// prints a template argument that is a default when the translation unit wrote it out before, in
// __PRETTY_FUNCTION__ and in std::meta::display_string_of alike, and the headers of the two
// frontends do not write the same types. Clang never prints it.
TEST(a_default_template_argument_is_printed_by_gcc_when_the_unit_wrote_it_out_before) {
    SPELLED("app::WithDefault<int>", app::WithDefault<int>);
    SPELLED_BY("app::WithDefault<long int, 7>", "app::WithDefault<long>", app::WithDefault<long>);
    SPELLED_BY("app::WithDefault<char, 7>", "app::WithDefault<char>", app::WithDefault<char, 7>);
}

TEST(a_key_is_written_with_the_name_of_its_type) {
    CHECK_EQ(dicxx::key_of<app::Box<app::Hidden>>().to_string(), "app::Box<app::{anonymous}::Hidden>");
    CHECK_EQ(dicxx::key_of<std::vector<std::string>>("hosts").to_string(), "std::vector<std::string>@hosts");
}
