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
// also for the compiler.
static_assert(type_id<decltype(position::first)>().name() == type_id<decltype(position::other)>().name());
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
