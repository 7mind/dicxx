// What the frontend without static reflection decides about a declaration, as static assertions
// and nothing else. No functoid is made here and no enumeration is used as an axis: a decision
// that goes wrong shows as a failed assertion of this file, and not also as a diagnostic of the
// library that refuses what follows from it. tools/mutants needs that to tell a change that a
// test notices from one that does not compile.
//
// The cases are those of readers_test.cpp and injection_test.cpp, where they also run. This
// program is always compiled with DICXX_NO_REFLECTION.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <concepts>
#include <cstddef>
#include <string_view>
#include <utility>

#include "dicxx/functoid.hpp"

#if DICXX_REFLECTION
#error "this test is about the frontend without static reflection: compile it with DICXX_NO_REFLECTION"
#endif

namespace decisions {

struct Config {
    int port = 80;
};
struct Logger {};

// the largest number of parameters that is tried
struct Sixteen {
    Sixteen(int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&) {}
};
// a constructor template takes its argument as it is
struct ForwardingTemplate {
    template <class T> explicit ForwardingTemplate(T&&) {}
};
// two constructors, and the alias that says which
struct Server {
    using dicxx_inject = void(const Config&, Logger&);

    Server(const Config&, Logger&) {}
    explicit Server(int) {}
};
// an aggregate with a member that is const: the alias has the type without const
struct Wiring {
    using dicxx_inject = void(Logger&, dicxx::NamedParameter<int, "limit">);

    Logger& log;
    const int limit;
};

// a constructor, and beside it a template that asks what its argument converts to
struct BesideAConstrainedTemplate {
    explicit BesideAConstrainedTemplate(Config&) {}
    template <std::convertible_to<int> Number> explicit BesideAConstrainedTemplate(Number&&) {}
};
// the same with a template whose default template argument converts
struct BesideADefaultTemplateArgument {
    explicit BesideADefaultTemplateArgument(Config&) {}
    template <class X, int = sizeof(int(std::declval<X>()))> explicit BesideADefaultTemplateArgument(X&&) {}
};
// a pointer, and a reference to a pointer: two dependencies
struct ByPointer {
    explicit ByPointer(Config*) {}
};
struct ByReferenceToAPointer {
    explicit ByReferenceToAPointer(Config* const&) {}
};
// the data members are those of the base class
struct Counted {
    int count;
};
struct CountedAndNothingElse : Counted {};

enum class Mode { test, prod };

}  // namespace decisions

namespace {

using dicxx::detail::Construction;
using dicxx::detail::construction_of;
using dicxx::detail::constructor_search;
using dicxx::detail::enumerator_name;
using dicxx::detail::enumerators;

static_assert(construction_of<decisions::Sixteen> == Construction::constructor);
static_assert(constructor_search<decisions::Sixteen>.parameters == 16);
static_assert(construction_of<decisions::ForwardingTemplate> == Construction::constructor_template);
static_assert(construction_of<decisions::Server> == Construction::declared);
static_assert(construction_of<decisions::Wiring> == Construction::declared);

// what the constructor of a class was read as
template <class T, class... Ps>
constexpr bool read_as = construction_of<T> == Construction::constructor &&
                         std::same_as<typename dicxx::detail::ConstructionParameters<T, Construction::constructor>::Params,
                                      dicxx::detail::TypeList<Ps...>>;
static_assert(read_as<decisions::BesideAConstrainedTemplate, decisions::Config&>);
static_assert(read_as<decisions::BesideADefaultTemplateArgument, decisions::Config&>);
static_assert(read_as<decisions::ByPointer, decisions::Config*>);
static_assert(read_as<decisions::ByReferenceToAPointer, decisions::Config* const&>);
static_assert(construction_of<decisions::CountedAndNothingElse> == Construction::aggregate_with_bases);

static_assert(enumerators<decisions::Mode>.values.size() == 2);
static_assert(enumerator_name(decisions::Mode::test) == "test");
static_assert(enumerator_name(decisions::Mode::prod) == "prod");

}  // namespace

TEST(the_decisions_are_those_of_the_running_program) {
    CHECK(construction_of<decisions::Server> == Construction::declared);
    CHECK_EQ(constructor_search<decisions::Sixteen>.parameters, std::size_t{16});
    CHECK_EQ(enumerator_name(decisions::Mode::prod), "prod");
    CHECK_EQ(std::string_view(enumerators<decisions::Mode>.names[0]), "test");
}
