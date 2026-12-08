// Type identity and keys: equal exactly for the same type, usable in constant evaluation, with
// names for people.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <string>
#include <vector>

#include "dicxx/key.hpp"
#include "functoid/fixtures.hpp"
#include "functoid/position/first.hpp"
#include "functoid/position/second.hpp"

namespace {

using dicxx::key_of;
using dicxx::type_id;

using Port = int;
template <class T> struct Box {};

// identity holds during constant evaluation
static_assert(type_id<int>() == type_id<int>());
static_assert(type_id<int>() != type_id<long>());
static_assert(type_id<Port>() == type_id<int>());
static_assert(type_id<Box<int>>() != type_id<Box<long>>());
static_assert(type_id<fixtures::Shape>() != type_id<fixtures::Square>());
static_assert(type_id<int>() != type_id<const int&>());
static_assert(type_id<int>() != type_id<int*>());
static_assert(!dicxx::TypeId() && type_id<int>());
static_assert(type_id<int>().hash() == type_id<Port>().hash());
static_assert(type_id<fixtures::Logger>().name() == "fixtures::Logger");
static_assert(type_id<std::string>().name() == "std::string");
static_assert(type_id<std::vector<std::string>>().name().starts_with("std::vector<std::string"));

// Two closures that print alike and stand at the same line and column of two files are two types,
// also for the compiler. Clang prints a closure with the file that it stands in: there the two do
// not print alike.
#if defined(__clang__)
static_assert(type_id<decltype(position::first)>().name() != type_id<decltype(position::other)>().name());
#else
static_assert(type_id<decltype(position::first)>().name() == type_id<decltype(position::other)>().name());
#endif
static_assert(type_id<decltype(position::first)>() != type_id<decltype(position::other)>());

// Found by review: types that print alike and are not told apart by where anything is declared.
// A closure as a default template argument makes a new type at every use of the template:
template <class T, class Tag = decltype([] {})> struct Strong {
    T value;
};
using Host = Strong<std::string>;
using DataDir = Strong<std::string>;
static_assert(!std::is_same_v<Host, DataDir>);
static_assert(type_id<Host>().name() == type_id<DataDir>().name());
static_assert(type_id<Host>() != type_id<DataDir>());
static_assert(type_id<Host>() == type_id<Host>());
static_assert(key_of<Host>() != key_of<DataDir>());
// a template argument that is a value: 1 and 1u print alike
template <auto V> struct Number {};
static_assert(type_id<Number<1>>() != type_id<Number<1u>>());
// closures inside the types of functions and of pointers to members
inline constexpr auto one_closure = [] {};
inline constexpr auto another_closure = [] {};
using One = decltype(one_closure);
using Another = decltype(another_closure);
static_assert(type_id<void (*)(One)>() != type_id<void (*)(Another)>());
static_assert(type_id<int One::*>() != type_id<int Another::*>());
static_assert(type_id<Box<One>>() != type_id<Box<Another>>());
// types that print alike share a hash, and a hash decides nothing
static_assert(type_id<Host>().hash() == type_id<DataDir>().hash());

static_assert(key_of<int>() == key_of<Port>());
static_assert(key_of<int>() != key_of<int>("retries"));
static_assert(key_of<int>("a") != key_of<int>("b"));
static_assert(key_of<int>("a") != key_of<long>("a"));
static_assert(key_of<int>("a").hash() == key_of<int>().named("a").hash());
static_assert(key_of<fixtures::Config>("main").to_string() == "fixtures::Config@main");
static_assert(key_of<fixtures::Config>().to_string() == "fixtures::Config");

// types of a namespace without a name, inside the one of this file
namespace {
struct Token {};
}  // namespace
namespace nested {
namespace {
struct Token {};
}  // namespace
using Inner = Token;
}  // namespace nested
static_assert(type_id<Token>() == type_id<Token>());
static_assert(type_id<Token>() != type_id<nested::Inner>());
static_assert(type_id<Token>().name() == "{anonymous}::{anonymous}::Token");
static_assert(type_id<nested::Inner>().name() == "{anonymous}::nested::{anonymous}::Token");

// a key is an object type without qualifiers
static_assert(dicxx::component_type<fixtures::Shape>);
static_assert(!dicxx::component_type<const int>);
static_assert(!dicxx::component_type<int&>);
static_assert(!dicxx::component_type<void>);
static_assert(!dicxx::component_type<int(int)>);

}  // namespace

TEST(type_identity_at_run_time_is_the_identity_of_constant_evaluation) {
    // the same objects are seen from a constant expression and from code that runs
    static constexpr dicxx::TypeId at_compile_time = type_id<fixtures::Database>();
    dicxx::TypeId at_run_time = type_id<fixtures::Database>();
    CHECK(at_compile_time == at_run_time);
    CHECK_EQ(at_run_time.name(), "fixtures::Database");
    CHECK(at_run_time.hash() == at_compile_time.hash());
    CHECK(type_id<fixtures::Database>() != type_id<fixtures::Logger>());
}

// What the static assertions above say holds in the running program too. There the identity of a
// type is the address of its descriptor, whatever it was during constant evaluation, and the hash
// is made of that address.
TEST(types_that_print_alike_are_two_types_when_the_program_runs) {
    CHECK_EQ(type_id<Host>().name(), type_id<DataDir>().name());
    CHECK(type_id<Host>() != type_id<DataDir>());
    CHECK(type_id<Host>() == type_id<Host>());
    CHECK(type_id<Host>().hash() != type_id<DataDir>().hash());
    CHECK(key_of<Host>() != key_of<DataDir>());
    CHECK(key_of<Host>("a") != key_of<DataDir>("a"));
    CHECK(type_id<Number<1>>() != type_id<Number<1u>>());
}

TEST(closures_are_types_of_their_own_when_the_program_runs) {
    CHECK(type_id<decltype(position::first)>() != type_id<decltype(position::other)>());
    CHECK(type_id<One>() != type_id<Another>());
    CHECK(type_id<One>() == type_id<decltype(one_closure)>());
    CHECK(type_id<void (*)(One)>() != type_id<void (*)(Another)>());
    CHECK(type_id<Box<One>>() != type_id<Box<Another>>());
    // a closure that is written twice in one line, by a macro, is two types
#define DICXX_TEST_CLOSURE [] { return 0; }
    auto first = DICXX_TEST_CLOSURE; auto second = DICXX_TEST_CLOSURE;
#undef DICXX_TEST_CLOSURE
    CHECK(type_id<decltype(first)>() != type_id<decltype(second)>());
    CHECK(type_id<decltype(first)>() == type_id<decltype(first)>());
}

TEST(an_alias_is_its_target_when_the_program_runs) {
    using Text = std::string;
    CHECK(type_id<Port>() == type_id<int>());
    CHECK_EQ(type_id<Port>().hash(), type_id<int>().hash());
    CHECK(type_id<Text>() == type_id<std::basic_string<char>>());
    CHECK(key_of<Port>("a") == key_of<int>("a"));
    CHECK(type_id<Box<Port>>() == type_id<Box<int>>());
}

TEST(types_of_namespaces_without_a_name_when_the_program_runs) {
    CHECK(type_id<Token>() == type_id<Token>());
    CHECK(type_id<Token>() != type_id<nested::Inner>());
    CHECK(type_id<Box<Token>>() != type_id<Box<nested::Inner>>());
}

TEST(the_default_type_id_has_a_name_and_no_identity) {
    dicxx::TypeId none;
    CHECK(!none);
    CHECK_EQ(none.name(), "<no type>");
    CHECK(none == dicxx::TypeId());
    CHECK(none != type_id<int>());
}

TEST(keys_compare_by_type_and_name) {
    dicxx::Key plain = key_of<std::string>();
    dicxx::Key named = key_of<std::string>("dsn");
    CHECK(plain != named);
    CHECK(named == plain.named("dsn"));
    CHECK_EQ(named.to_string(), "std::string@dsn");
    CHECK(plain.hash() != named.hash());
}
