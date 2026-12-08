// A functoid from a function, a closure, a function pointer or a class: the dependencies that
// reflection reads, and the call that is generated.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <any>
#include <expected>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include "dicxx/functoid.hpp"
#include "functoid/call.hpp"
#include "functoid/fixtures.hpp"

using dicxx::constructor;
using dicxx::functoid;
using dicxx::Key;
using dicxx::key_of;
using dicxx::Param;
using dicxx::ParamKind;
using support::Called;

namespace {

std::vector<Key> keys_of(const dicxx::Provider& provider) {
    std::vector<Key> out;
    for (const Param& p : provider.params()) {
        out.push_back(p.key);
    }
    return out;
}

}  // namespace

TEST(a_free_function_given_as_a_constant_pointer) {
    auto f = functoid<&fixtures::add>();
    static_assert(std::is_same_v<decltype(f), dicxx::Functoid<int>>);
    const dicxx::Provider& p = f.provider();
    CHECK_EQ(p.name(), "fixtures::add");
#if DICXX_REFLECTION
    CHECK(keys_of(p) == std::vector<Key>({key_of<int>(), key_of<int>("rhs"), key_of<fixtures::Logger>()}));
    CHECK(p.result() == dicxx::type_id<int>());
    CHECK_EQ(p.to_string(), "fixtures::add(int, int@rhs, fixtures::Logger) -> int");
#else
    // the type of the pointer is read, not the declaration of the function: there is no name
    CHECK(keys_of(p) == std::vector<Key>({key_of<int>(), key_of<int>(), key_of<fixtures::Logger>()}));
    CHECK(p.result() == dicxx::type_id<int>());
    CHECK_EQ(p.to_string(), "fixtures::add(int, int, fixtures::Logger) -> int");
#endif

    int a = 1;
    int b = 2;
    fixtures::Logger log;
    Called run(f, {&a, &b, &log});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), 6);
}

#if DICXX_REFLECTION
TEST(a_free_function_given_as_a_reflection_is_the_same_functoid) {
    auto by_pointer = functoid<&fixtures::add>();
    auto by_reflection = functoid<^^fixtures::add>();
    CHECK(by_pointer.provider().params() == by_reflection.provider().params());
    CHECK_EQ(by_pointer.provider().name(), by_reflection.provider().name());
}
#endif

TEST(a_static_member_function) {
    auto f = functoid<&fixtures::Outer::twice>();
    CHECK_EQ(f.provider().name(), "fixtures::Outer::twice");
    long x = 21;
    Called run(f, {&x});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), 42L);
}

TEST(a_closure_with_captures_and_named_parameters) {
#if DICXX_REFLECTION
    auto f = functoid([offset = 10]([[=dicxx::named("lhs")]] int a, fixtures::Config& config) {
        return a + offset + config.port;
    });
#else
    // the parameter of a closure cannot be named where it is declared: annotate_arg names it
    auto f = functoid([offset = 10](int a, fixtures::Config& config) {
                 return a + offset + config.port;
             }).annotate_arg(0, "lhs");
#endif
    CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<int>("lhs"), key_of<fixtures::Config>()}));
    int a = 1;
    fixtures::Config config;
    Called run(f, {&a, &config});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), 8091);
}

TEST(a_function_object) {
    struct Multiply {
        int factor;
        int operator()(int x) const { return x * factor; }
    };
    auto f = functoid(Multiply{3});
    CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<int>()}));
    int x = 5;
    Called run(f, {&x});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), 15);
}

TEST(a_function_pointer_value_gives_types_without_names) {
    auto f = functoid(&fixtures::add);
    // the annotation of the declaration is not visible through a value of pointer type
    CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<int>(), key_of<int>(), key_of<fixtures::Logger>()}));
    int a = 1;
    int b = 2;
    fixtures::Logger log;
    Called run(f, {&a, &b, &log});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), 6);
}

TEST(a_functoid_is_returned_as_it_is) {
    auto f = functoid<&fixtures::add>();
    auto again = functoid(f);
    static_assert(std::is_same_v<decltype(again), decltype(f)>);
    CHECK(again.provider().params() == f.provider().params());
}

TEST(no_parameters_and_many_parameters) {
    auto none = functoid([] { return 7; });
    CHECK(none.provider().params().empty());
    Called nothing(none, {});
    REQUIRE(nothing.ok());
    CHECK_EQ(nothing.value(), 7);

    auto many = functoid([](int a, long b, short c, char d, unsigned e, float f, double g, bool h, long long i,
                            unsigned char j, const std::string& k, fixtures::Logger* l) {
        ++l->lines;
        return a + b + c + d + static_cast<long>(e) + static_cast<long>(f) + static_cast<long>(g) + (h ? 1 : 0) + i + j +
               static_cast<long>(k.size());
    });
    CHECK_EQ(many.provider().params().size(), std::size_t{12});
    int a = 1;
    long b = 2;
    short c = 3;
    char d = 4;
    unsigned e = 5;
    float f = 6;
    double g = 7;
    bool h = true;
    long long i = 9;
    unsigned char j = 10;
    std::string k = "eleven chrs";
    fixtures::Logger l;
    Called run(many, {&a, &b, &c, &d, &e, &f, &g, &h, &i, &j, &k, &l});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), 1L + 2 + 3 + 4 + 5 + 6 + 7 + 1 + 9 + 10 + 11);
    CHECK_EQ(l.lines, 1);
}

TEST(every_form_of_parameter_reaches_the_component) {
    struct Seen {
        const fixtures::Logger* by_reference;
        const fixtures::Logger* by_const_reference;
        const fixtures::Logger* by_pointer;
        const fixtures::Logger* by_const_pointer;
        std::string copied_prefix;
    };
    auto f = functoid([](fixtures::Logger& a, const fixtures::Logger& b, fixtures::Logger* c, const fixtures::Logger* d,
                         fixtures::Logger e) {
        e.prefix += " (copy)";  // a copy: the component does not change
        return Seen{&a, &b, c, d, e.prefix};
    });
    // five parameters, one key
    CHECK_EQ(f.provider().params().size(), std::size_t{5});
    CHECK(f.provider().dependencies() == std::vector<Key>({key_of<fixtures::Logger>()}));

    fixtures::Logger log;
    Called run(f, {&log, &log, &log, &log, &log});
    REQUIRE(run.ok());
    CHECK(run.value().by_reference == &log);
    CHECK(run.value().by_const_reference == &log);
    CHECK(run.value().by_pointer == &log);
    CHECK(run.value().by_const_pointer == &log);
    CHECK_EQ(run.value().copied_prefix, "log (copy)");
    CHECK_EQ(log.prefix, "log");
}

TEST(a_class_is_constructed_in_place_by_its_only_constructor) {
    auto f = constructor<fixtures::Database>();
    static_assert(std::is_same_v<decltype(f), dicxx::Functoid<fixtures::Database>>);
    static_assert(!std::is_move_constructible_v<fixtures::Database>);
    CHECK(keys_of(f.provider()) ==
          std::vector<Key>({key_of<fixtures::Logger>(), key_of<std::string>("primary"), key_of<fixtures::Config>()}));
    CHECK_EQ(f.provider().name(), "fixtures::Database");

    fixtures::Logger log;
    std::string url = "postgres://primary";
    fixtures::Config config{5432};
    Called run(f, {&log, &url, &config});
    REQUIRE(run.ok());
    // the object is where the caller asked for it, and it refers to the component it was given
    CHECK(static_cast<const void*>(&run.value()) == run.storage());
    CHECK(&run.value().log() == &log);
    CHECK_EQ(run.value().url(), "postgres://primary");
    CHECK_EQ(run.value().port(), 5432);
}

TEST(the_annotated_constructor_is_chosen_among_several) {
    auto f = constructor<fixtures::Server>();
    CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<fixtures::Config>(), key_of<std::string>("host")}));
    fixtures::Config config{9000};
    std::string host = "example.org";
    Called run(f, {&config, &host});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().port, 9000);
    CHECK_EQ(run.value().host, "example.org");
    CHECK_EQ(host, "example.org");  // taken by value: a copy
}

TEST(an_aggregate_is_initialised_from_its_data_members) {
    auto f = constructor<fixtures::Wiring>();
    CHECK(keys_of(f.provider()) ==
          std::vector<Key>({key_of<fixtures::Logger>(), key_of<fixtures::Database>("replica"), key_of<fixtures::Config>()}));
    fixtures::Logger log;
    std::string url = "x";
    fixtures::Config config{1};
    fixtures::Database database(log, url, &config);
    Called run(f, {&log, &database, &config});
    REQUIRE(run.ok());
    CHECK(&run.value().log == &log);
    CHECK(run.value().replica == &database);
    CHECK_EQ(run.value().config.port, 1);
}

TEST(a_class_without_declared_constructors_is_default_constructed) {
    auto clock = constructor<fixtures::Clock>();
    CHECK(clock.provider().params().empty());
    Called made(clock, {});
    REQUIRE(made.ok());
    CHECK_EQ(made.value().now(), 7L);

    auto empty = constructor<fixtures::Empty>();
    CHECK(empty.provider().params().empty());
    CHECK(Called(empty, {}).ok());
}

TEST(a_result_can_be_a_smart_pointer_a_reference_or_a_pointer) {
    auto unique = functoid([](const fixtures::Config& config) -> std::unique_ptr<fixtures::Shape> {
        return config.port > 0 ? std::make_unique<fixtures::Square>() : nullptr;
    });
    static_assert(std::is_same_v<decltype(unique), dicxx::Functoid<std::unique_ptr<fixtures::Shape>>>);
    fixtures::Config config;
    Called owned(unique, {&config});
    REQUIRE(owned.ok());
    CHECK_EQ(owned.value()->corners(), 4);

    auto shared = functoid([] { return std::make_shared<fixtures::Square>(); });
    Called counted(shared, {});
    REQUIRE(counted.ok());
    CHECK_EQ(counted.value().use_count(), 1L);

    // a reference result is stored as the address of the object it refers to
    auto by_reference = functoid([](fixtures::Square& square) -> fixtures::Shape& { return square; });
    static_assert(std::is_same_v<decltype(by_reference), dicxx::Functoid<fixtures::Shape&>>);
    fixtures::Square square;
    Called referred(by_reference, {&square});
    REQUIRE(referred.ok());
    CHECK(referred.value() == static_cast<fixtures::Shape*>(&square));

    auto by_pointer = functoid([](fixtures::Square& sq) -> fixtures::Shape* { return &sq; });
    Called pointed(by_pointer, {&square});
    REQUIRE(pointed.ok());
    CHECK(pointed.value() == static_cast<fixtures::Shape*>(&square));
}

TEST(an_expected_result_is_a_value_or_a_failure) {
    auto f = functoid<&fixtures::load_config>();
    // the functoid produces the value; the error is not part of its type
    static_assert(std::is_same_v<decltype(f), dicxx::Functoid<fixtures::Config>>);
    CHECK(f.provider().result() == dicxx::type_id<fixtures::Config>());

    int port = 8443;
    Called good(f, {&port});
    REQUIRE(good.ok());
    CHECK_EQ(good.value().port, 8443);

    port = -1;
    Called bad(f, {&port});
    CHECK(!bad.ok());
    CHECK_EQ(bad.failure().message, "the port must be positive");
    const std::string* error = std::any_cast<std::string>(&bad.failure().error);
    REQUIRE(error != nullptr);
    CHECK_EQ(*error, "the port must be positive");
}

TEST(errors_of_other_types_are_described) {
    auto code = functoid([]() -> std::expected<int, std::error_code> {
        return std::unexpected(std::make_error_code(std::errc::permission_denied));
    });
    Called refused(code, {});
    CHECK(!refused.ok());
    CHECK_EQ(refused.failure().message, std::make_error_code(std::errc::permission_denied).message());
    CHECK(std::any_cast<std::error_code>(&refused.failure().error) != nullptr);

    auto number = functoid([]() -> std::expected<int, int> { return std::unexpected(42); });
    Called numbered(number, {});
    CHECK(!numbered.ok());
    CHECK_EQ(numbered.failure().message, "42");

    // an enumeration is described by the enumerator, and by the number when there is none
    auto coded = functoid([](int which) -> std::expected<int, fixtures::LoadError> {
        return std::unexpected(static_cast<fixtures::LoadError>(which));
    });
    int which = 1;
    Called enumerated(coded, {&which});
    CHECK(!enumerated.ok());
    CHECK_EQ(enumerated.failure().message, "fixtures::LoadError::not_readable");
    which = 7;
    Called unknown(coded, {&which});
    CHECK_EQ(unknown.failure().message, "fixtures::LoadError(7)");

    auto flagged = functoid([]() -> std::expected<int, bool> { return std::unexpected(false); });
    Called flag(flagged, {});
    CHECK_EQ(flag.failure().message, "false");

    // a class says for itself what it means
    auto telling = functoid([]() -> std::expected<int, fixtures::Refusal> { return std::unexpected(fixtures::Refusal{3}); });
    Called told(telling, {});
    CHECK_EQ(told.failure().message, "refused at step 3");

    struct Opaque {
        std::unique_ptr<int> detail;
    };
    auto opaque = functoid([]() -> std::expected<int, Opaque> { return std::unexpected(Opaque{}); });
    Called hidden(opaque, {});
    CHECK(!hidden.ok());
    CHECK(hidden.failure().message.find("an error of type") != std::string::npos);
    CHECK(!hidden.failure().error.has_value());  // it cannot be copied into the failure
}

TEST(a_function_without_a_result) {
    auto count = functoid([](fixtures::Logger& log) { ++log.lines; });
    static_assert(std::is_same_v<decltype(count), dicxx::Functoid<void>>);
    fixtures::Logger log;
    Called run(count, {&log});
    CHECK(run.ok());
    CHECK_EQ(log.lines, 1);

    auto fallible = functoid([](fixtures::Logger& l) -> std::expected<void, std::string> {
        if (l.lines > 1) {
            return std::unexpected("too many lines");
        }
        ++l.lines;
        return {};
    });
    static_assert(std::is_same_v<decltype(fallible), dicxx::Functoid<void>>);
    CHECK(Called(fallible, {&log}).ok());
    Called third(fallible, {&log});
    CHECK(!third.ok());
    CHECK_EQ(third.failure().message, "too many lines");
}

TEST(an_exception_of_the_function_passes_through) {
    auto f = functoid([](int x) -> int {
        if (x < 0) {
            throw std::invalid_argument("negative");
        }
        return x;
    });
    int x = -1;
    bool thrown = false;
    try {
        Called run(f, {&x});
    } catch (const std::invalid_argument& e) {
        thrown = std::string(e.what()) == "negative";
    }
    CHECK(thrown);
}

TEST(a_functoid_runs_many_times_with_its_own_state_unchanged) {
    auto f = functoid([base = std::string("item ")](int n) { return base + std::to_string(n); });
    int one = 1;
    int two = 2;
    Called first(f, {&one});
    Called second(f, {&two});
    REQUIRE(first.ok() && second.ok());
    CHECK_EQ(first.value(), "item 1");
    CHECK_EQ(second.value(), "item 2");
    // a copy shares the closure and runs the same way
    auto copy = f;
    Called third(copy, {&one});
    REQUIRE(third.ok());
    CHECK_EQ(third.value(), "item 1");
}

TEST(the_position_of_the_definition_is_recorded) {
    auto f = functoid([] { return 1; });
    const unsigned line = __LINE__ - 1;
    CHECK_EQ(f.provider().origin().line(), line);
    CHECK(std::string_view(f.provider().origin().file_name()).ends_with("extraction_test.cpp"));
}
