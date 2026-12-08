// The description of a functoid is constexpr data: a module can be put together and inspected
// during constant evaluation, with closures and their captures allocated and released within it.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <string>
#include <vector>

#include "dicxx/functoid.hpp"
#include "functoid/fixtures.hpp"

namespace {

using dicxx::constructor;
using dicxx::functoid;
using dicxx::Key;
using dicxx::key_of;
using dicxx::ParamKind;

// declared_add is fixtures::add as its declaration describes it: the second parameter is named
// "rhs". Static reflection reads that from the declaration; without it annotate_arg says it.
constexpr auto declared_add() {
#if DICXX_REFLECTION
    return functoid<&fixtures::add>();
#else
    return functoid<&fixtures::add>().annotate_arg(1, "rhs");
#endif
}

constexpr std::vector<Key> keys_of(const dicxx::Provider& provider) {
    std::vector<Key> out;
    for (const dicxx::Param& p : provider.params()) {
        out.push_back(p.key);
    }
    return out;
}

// a free function
#if DICXX_REFLECTION
static_assert(keys_of(functoid<&fixtures::add>().provider()) ==
              std::vector<Key>({key_of<int>(), key_of<int>("rhs"), key_of<fixtures::Logger>()}));
static_assert(functoid<&fixtures::add>().provider().name() == "fixtures::add");
static_assert(functoid<&fixtures::add>().provider().to_string() == "fixtures::add(int, int@rhs, fixtures::Logger) -> int");
#else
// the type of the pointer is read, not the declaration of the function: there is no name
static_assert(keys_of(functoid<&fixtures::add>().provider()) ==
              std::vector<Key>({key_of<int>(), key_of<int>(), key_of<fixtures::Logger>()}));
static_assert(functoid<&fixtures::add>().provider().name() == "fixtures::add");
static_assert(functoid<&fixtures::add>().provider().to_string() == "fixtures::add(int, int, fixtures::Logger) -> int");
#endif

// a constructor and an aggregate
static_assert(keys_of(constructor<fixtures::Database>().provider()) ==
              std::vector<Key>({key_of<fixtures::Logger>(), key_of<std::string>("primary"), key_of<fixtures::Config>()}));
static_assert(keys_of(constructor<fixtures::Server>().provider()) ==
              std::vector<Key>({key_of<fixtures::Config>(), key_of<std::string>("host")}));
static_assert(keys_of(constructor<fixtures::Wiring>().provider()) ==
              std::vector<Key>({key_of<fixtures::Logger>(), key_of<fixtures::Database>("replica"), key_of<fixtures::Config>()}));
static_assert(constructor<fixtures::Clock>().provider().params().empty());

// a closure that captures a string longer than any small-string buffer: the capture is allocated
// and released within the evaluation
constexpr std::size_t closure_arity() {
#if DICXX_REFLECTION
    auto f = functoid([greeting = std::string("a greeting that is longer than a small string buffer")](
                          [[=dicxx::named("user")]] const std::string& user, fixtures::Logger* log) {
        ++log->lines;
        return greeting + user;
    });
#else
    // the parameter of a closure cannot be named where it is declared: annotate_arg names it
    auto f = functoid([greeting = std::string("a greeting that is longer than a small string buffer")](
                          const std::string& user, fixtures::Logger* log) {
                 ++log->lines;
                 return greeting + user;
             }).annotate_arg(0, "user");
#endif
    return f.provider().params().size() + (f.provider().params()[0].key == key_of<std::string>("user") ? 10 : 0);
}
static_assert(closure_arity() == 12);

// compositions
constexpr bool composition_declares_both_parts() {
    auto both = declared_add().zip(constructor<fixtures::Server>()).add_dependency<fixtures::Clock>();
    return keys_of(both.provider()) == std::vector<Key>({key_of<int>(), key_of<int>("rhs"), key_of<fixtures::Logger>(),
                                                         key_of<fixtures::Config>(), key_of<std::string>("host"),
                                                         key_of<fixtures::Clock>()}) &&
           both.provider().params().back().kind == ParamKind::unused &&
           both.provider().dependencies().size() == 6;
}
static_assert(composition_declares_both_parts());

constexpr bool annotations_at_compile_time() {
    auto f = functoid(&fixtures::add).annotate_arg(0, "lhs").annotate_type<fixtures::Logger>("audit");
    auto broken = f.annotate_arg(5, "x");
    return f.provider().defects().empty() && f.provider().params()[0].key == key_of<int>("lhs") &&
           f.provider().params()[2].key == key_of<fixtures::Logger>("audit") && broken.provider().defects().size() == 1;
}
static_assert(annotations_at_compile_time());

constexpr bool values_and_references_at_compile_time() {
    auto value = dicxx::pure(42).map([](int&& n) { return n + 1; });
    auto summoned = dicxx::identity<fixtures::Logger>("audit");
    return value.provider().params().empty() && value.provider().result() == dicxx::type_id<int>() &&
           summoned.provider().params()[0].key == key_of<fixtures::Logger>("audit") &&
           summoned.provider().result() == dicxx::type_id<fixtures::Logger&>();
}
static_assert(values_and_references_at_compile_time());

}  // namespace

TEST(the_description_at_run_time_equals_the_one_of_constant_evaluation) {
    static constexpr std::size_t arity_at_compile_time = functoid<&fixtures::add>().provider().params().size();
    auto f = functoid<&fixtures::add>();
    CHECK_EQ(f.provider().params().size(), arity_at_compile_time);
    CHECK_EQ(closure_arity(), std::size_t{12});
    CHECK(composition_declares_both_parts());
    CHECK(annotations_at_compile_time());
    CHECK(values_and_references_at_compile_time());
}
