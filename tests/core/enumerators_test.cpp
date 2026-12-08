// The enumerators of an enumeration as the frontend without static reflection finds them
// (dicxx/detail/reflect_classic.hpp): by asking the compiler what it prints for every value from
// DICXX_ENUMERATOR_MIN to DICXX_ENUMERATOR_MAX. What follows for an axis is here too: its choices
// stand in the order of their values, an enumerator outside the range is none, and of two
// enumerators with one value one is seen.
//
// This program is always compiled with DICXX_NO_REFLECTION, also by a compiler that has static
// reflection, and a second time with a wider range (DICXX_TEST_WIDE_RANGE).
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "dicxx/dicxx.hpp"

#if DICXX_REFLECTION
#error "this test is about the frontend without static reflection: compile it with DICXX_NO_REFLECTION"
#endif

namespace app {

enum class Mode { test, prod };
// the values are not the positions
enum class Sparse { low = -3, zero = 0, high = 100 };
// declared in another order than that of the values
enum class Unordered { last = 5, first = 1, middle = 3 };
// the ends of the range that is looked at by default
enum class Edge { lowest = -128, highest = 127 };
enum class Beyond { below = -129, inside = 1, above = 128 };
enum class Small : unsigned char { nothing = 0, most = 200 };
enum class Flag : bool { off, on };
enum Plain { red, green = 5 };
// no fixed underlying type: the values of the enumeration are those of two bits
enum Unfixed { none, three = 3 };
enum class Alias { first, again = first, second };
enum class Empty {};
namespace {
enum class Hidden { here, there };
}  // namespace
struct Outer {
    enum class Inner { in, out };
};
// An enumeration that is a member of a class template. No enumerator of Feature<Untouched>::Switch
// is named anywhere in this file before the library looks for them.
template <class T> struct Feature {
    enum class Switch { off, on };
};
struct Untouched {};
struct Named {};

}  // namespace app

namespace {

using dicxx::Axis;
using dicxx::Choice;
using dicxx::detail::enumerator_name;
using dicxx::detail::enumerators;

// found lists the enumerators that were found, "name=value" each.
template <class E> std::vector<std::string> found() {
    std::vector<std::string> out;
    for (std::size_t i = 0; i < enumerators<E>.values.size(); ++i) {
        out.push_back(std::string(enumerators<E>.names[i]) + "=" + std::to_string(static_cast<long long>(enumerators<E>.values[i])));
    }
    return out;
}

using Found = std::vector<std::string>;

std::vector<std::string> names_of(std::span<const char* const> names) {
    std::vector<std::string> out;
    for (const char* name : names) {
        out.emplace_back(name);
    }
    return out;
}

// the range is what the macros say
#if defined(DICXX_TEST_WIDE_RANGE)
static_assert(dicxx::detail::enumerator_min == -200 && dicxx::detail::enumerator_max == 300);
#else
static_assert(dicxx::detail::enumerator_min == -128 && dicxx::detail::enumerator_max == 127);
#endif

// Found by review: Clang 23 instantiates the enumerators of a scoped enumeration that is a member
// of a class template only when something looks into the enumeration; before that it prints a
// value of it as a number, and the library found no enumerator. The library looks into it first.
static_assert(enumerators<app::Feature<app::Untouched>::Switch>.values.size() == 2);

// the enumerators are known during constant evaluation
static_assert(enumerators<app::Mode>.values.size() == 2);
static_assert(enumerator_name(app::Mode::prod) == "prod");
static_assert(enumerator_name(static_cast<app::Mode>(7)).empty());
static_assert(enumerators<app::Empty>.values.empty());

}  // namespace

TEST(the_enumerators_of_an_enumeration_are_found_with_their_identifiers) {
    CHECK(found<app::Mode>() == Found({"test=0", "prod=1"}));
    CHECK(found<app::Sparse>() == Found({"low=-3", "zero=0", "high=100"}));
    CHECK(found<app::Flag>() == Found({"off=0", "on=1"}));
    CHECK(found<app::Plain>() == Found({"red=0", "green=5"}));
    CHECK(found<app::Unfixed>() == Found({"none=0", "three=3"}));
    CHECK(found<app::Hidden>() == Found({"here=0", "there=1"}));
    CHECK(found<app::Outer::Inner>() == Found({"in=0", "out=1"}));
    CHECK(found<app::Empty>().empty());
    CHECK_EQ(enumerator_name(app::Sparse::high), "high");
    CHECK_EQ(enumerator_name(app::Outer::Inner::out), "out");
    CHECK_EQ(enumerator_name(app::green), "green");
    // a value that no enumerator has
    CHECK_EQ(enumerator_name(static_cast<app::Sparse>(1)), "");
}

TEST(an_enumeration_that_is_a_member_of_a_class_template) {
    CHECK(found<app::Feature<app::Untouched>::Switch>() == Found({"off=0", "on=1"}));
    CHECK(names_of(Axis<app::Feature<app::Untouched>::Switch>().choice_names()) == Found({"off", "on"}));
    // one whose enumerator was named first is found in the same way
    [[maybe_unused]] const auto named = app::Feature<app::Named>::Switch::on;
    CHECK(found<app::Feature<app::Named>::Switch>() == Found({"off=0", "on=1"}));
}

TEST(an_enumeration_that_is_local_to_a_function) {
    enum class Local { one = 1, two };
    CHECK(found<Local>() == Found({"one=1", "two=2"}));
    CHECK_EQ(Axis<Local>().name(), "Local");
}

// Limit: the enumerators stand in the order of their values, which need not be that of their
// declaration. With static reflection an axis has its choices in the order of the declaration.
TEST(the_enumerators_stand_in_the_order_of_their_values) {
    CHECK(found<app::Unordered>() == Found({"first=1", "middle=3", "last=5"}));
    CHECK(names_of(Axis<app::Unordered>().choice_names()) == Found({"first", "middle", "last"}));
    const std::vector<Choice> choices = Axis<app::Unordered>().choices();
    REQUIRE_EQ(choices.size(), std::size_t{3});
    CHECK(choices[0] == Choice(app::Unordered::first));
    CHECK(choices[2] == Choice(app::Unordered::last));
}

// Limit: an enumerator with a value outside the range is not found. As a choice it is none: the
// library takes it for a value that no enumerator has.
TEST(an_enumerator_outside_the_range_is_not_found) {
#if defined(DICXX_TEST_WIDE_RANGE)
    // with DICXX_ENUMERATOR_MIN=-200 and DICXX_ENUMERATOR_MAX=300 all of them are in the range
    CHECK(found<app::Beyond>() == Found({"below=-129", "inside=1", "above=128"}));
    CHECK(found<app::Small>() == Found({"nothing=0", "most=200"}));
    CHECK(Choice(app::Beyond::above).valid());
    CHECK_EQ(Choice(app::Beyond::above).to_string(), "Beyond:above");
#else
    CHECK(found<app::Beyond>() == Found({"inside=1"}));
    CHECK(found<app::Small>() == Found({"nothing=0"}));
    CHECK(names_of(Axis<app::Beyond>().choice_names()) == Found({"inside"}));
    CHECK(Choice(app::Beyond::inside).valid());
    CHECK(!Choice(app::Beyond::above).valid());
    CHECK(!Axis<app::Beyond>().parse("above").has_value());
    // a binding that is tagged with it is a defect of the module, as one with any value that is
    // no choice
    const dicxx::Module module = dicxx::module(dicxx::make<int>().tagged(app::Beyond::above).from_value(1));
    CHECK(!module.validate().empty());
#endif
    // the ends of the default range are in it
    CHECK(found<app::Edge>() == Found({"lowest=-128", "highest=127"}));
}

// Limit: of two enumerators with one value the compiler prints one, and that one is seen. Static
// reflection sees both, and refuses the enumeration as an axis.
TEST(of_two_enumerators_with_one_value_one_is_seen) {
    CHECK(found<app::Alias>() == Found({"first=0", "second=1"}));
    CHECK_EQ(enumerator_name(app::Alias::again), "first");
    CHECK(names_of(Axis<app::Alias>().choice_names()) == Found({"first", "second"}));
    CHECK(Choice(app::Alias::again) == Choice(app::Alias::first));
    CHECK_EQ(Choice(app::Alias::again).to_string(), "Alias:first");
}
