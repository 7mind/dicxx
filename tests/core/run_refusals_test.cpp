// What Injector::run refuses, and what it reports when both the function and a release fail.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <expected>
#include <stdexcept>
#include <string>
#include <variant>

#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;

struct Counter {
    int value = 0;
};

Module leaky() {
    return module(make<Counter>().from_resource([] { return Counter{1}; }, [](Counter&) { throw std::runtime_error("leak"); }));
}

}  // namespace

TEST(a_null_function_is_refused_before_anything_is_planned) {
    void (*const no_function)(Counter&) = nullptr;
    // nothing binds the counter: were the function looked at after planning, the error would be
    // that of planning
    auto ran = Injector().run(Module(), Activation{}, no_function);
    REQUIRE(!ran.has_value());
    const Failure* failure = std::get_if<Failure>(&ran.error().cause);
    REQUIRE(failure != nullptr);
    CHECK_EQ(failure->message, "the function of the run: the function is null");
}

TEST(a_null_function_is_a_defect_of_its_binding) {
    const Module faulty = module(make<Counter>().from(static_cast<Counter (*)()>(nullptr)));
    const auto errors = faulty.validate();
    REQUIRE_EQ(errors.size(), std::size_t{1});
    CHECK(errors[0].to_string().ends_with("binding of " + key_of<Counter>().to_string() + ": the function is null"));
    CHECK(!plan(faulty, Activation{}, roots<Counter>()).has_value());

    // a factory that would call nothing is refused in the same way
    const Module factory_of_nothing =
        module(make<std::function<Counter(int)>>().from(factory<Counter(int)>(static_cast<Counter (*)(int)>(nullptr))));
    const auto factory_errors = factory_of_nothing.validate();
    REQUIRE_EQ(factory_errors.size(), std::size_t{1});
    CHECK(factory_errors[0].to_string().ends_with("the function is null"));
}

TEST(the_error_of_the_function_comes_back_with_what_the_release_threw) {
    auto ran = Injector().run(leaky(), Activation{},
                              [](Counter&) -> std::expected<void, std::string> { return std::unexpected("boom"); });
    REQUIRE(!ran.has_value());
    const Failure* failure = std::get_if<Failure>(&ran.error().cause);
    REQUIRE(failure != nullptr);
    CHECK_EQ(failure->message, "boom");
    REQUIRE_EQ(ran.error().cleanup.size(), std::size_t{1});
    const std::string leak = "release of " + key_of<Counter>().to_string() + ": leak";
    CHECK_EQ(ran.error().cleanup[0].to_string(), leak);
    CHECK_EQ(ran.error().to_string(), "boom; releasing the components failed: " + leak + ";");
}

TEST(a_failing_release_alone_is_the_cause) {
    auto ran = Injector().run(leaky(), Activation{}, [](Counter& counter) { return counter.value; });
    REQUIRE(!ran.has_value());
    const auto* errors = std::get_if<std::vector<ReleaseError>>(&ran.error().cause);
    REQUIRE(errors != nullptr);
    REQUIRE_EQ(errors->size(), std::size_t{1});
    CHECK(ran.error().cleanup.empty());
    CHECK_EQ(ran.error().to_string(),
             "releasing the components failed: release of " + key_of<Counter>().to_string() + ": leak;");
}
