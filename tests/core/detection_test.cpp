// The detection of constructors, which is the search that DICXX_CONSTRUCTOR_DETECTION asks for,
// held against static reflection: what both read alike, and what the detection cannot see
// (docs/reflection.md, "What the detection cannot see").
//
// The detection learns how many converted arguments make a class, and not which declaration takes
// them. A class with a constructor that it cannot see and, beside it, another way to be made that
// static reflection does not count is made in that other way, and nothing is said. So the
// detection is not what a user of the frontend without static reflection gets: it is asked for.
// This file says for every class of detection_fixtures.hpp what each of the three does with it:
//
//   - static reflection makes it by the constructor that its rule names, or refuses it;
//   - the frontend without static reflection, with the macro, makes it by another constructor;
//   - the same frontend without the macro, which is what a user has, refuses it, and the message
//     names the ways out (the tests core.detection.not_asked_for.*).
//
// It is compiled for each of the three (detection.cmake): with the frontend of the build and the
// macro, as the rest of the suite; where the build has static reflection, a second time with
// DICXX_NO_REFLECTION; and under every preset with DICXX_NO_REFLECTION and without the macro.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <any>
#include <source_location>
#include <string>
#include <string_view>

#include "core/detection_fixtures.hpp"
#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;
using dicxx::detail::Construction;

// how_made is how the library decided to make a T: both frontends decide, and each keeps the
// decision in its own way.
template <class T> constexpr Construction how_made() {
#if DICXX_REFLECTION
    return dicxx::detail::construction_of<T>.how;
#else
    return dicxx::detail::construction_of<T>;
#endif
}

// call_of<T>() is the call by which a T is made from components, as a plan prints it, or
// "refused" when T does not compile as a component.
template <class T> std::string call_of() {
    if constexpr (dicxx::detail::constructible_from_components<T>()) {
        return constructor<T>().provider().to_string();
    } else {
        return "refused";
    }
}

// made_by<T>() makes a T in a locator, as an application does, and returns what the object says
// of the constructor that made it; "refused" when T does not compile as a component.
template <class T> std::string made_by() {
    if constexpr (dicxx::detail::constructible_from_components<T>()) {
        const Module components =
            module(make<unseen::Config>().from_value(unseen::Config{}), make<unseen::Logger>().from_value(unseen::Logger{}),
                   make<std::any>().from_value(std::any(1)), make<int>().from_value(0), make<T>());
        const auto how = Injector().run(components, Activation{}, [](T& made) { return std::string(made.how); });
        return how.has_value() ? *how : how.error().to_string();
    } else {
        return "refused";
    }
}

// Reading is what a frontend does with a class: the call that a plan shows, and the constructor
// that runs.
struct Reading {
    std::string_view call;
    std::string_view made_by;
};
constexpr Reading refused{"refused", "refused"};

// expect<T> holds the class to what the frontend of this program does with it: static reflection,
// the detection, or, where the detection is not asked for, a refusal.
template <class T>
void expect(Reading with_reflection, Reading with_the_detection, std::source_location where = std::source_location::current()) {
#if DICXX_REFLECTION
    const Reading expected = with_reflection;
    static_cast<void>(with_the_detection);
#elif defined(DICXX_CONSTRUCTOR_DETECTION)
    const Reading expected = with_the_detection;
    static_cast<void>(with_reflection);
#else
    const Reading expected = refused;
    static_cast<void>(with_reflection);
    static_cast<void>(with_the_detection);
#endif
    testing::check_eq(call_of<T>(), expected.call, "the call by which the class is made", where);
    testing::check_eq(made_by<T>(), expected.made_by, "the constructor that made the object", where);
}

#if !DICXX_REFLECTION && !defined(DICXX_CONSTRUCTOR_DETECTION)
// What a user has: no constructor is looked for, and none of these classes is a component by its
// type alone.
template <class... Ts> constexpr bool none_is_declared = ((how_made<Ts>() == Construction::constructor_not_declared) && ...);
static_assert(none_is_declared<unseen::Cached, unseen::BesideAPrivateOverload, unseen::BesideAProtectedOverload, unseen::Audited,
                               unseen::BehindADeletedTemplate, unseen::WithSeventeenParameters, unseen::Cache,
                               unseen::BesideAnEmptyPack, unseen::TwoOfWhichOneIsSeen, unseen::OnlyATemplate>);
static_assert(none_is_declared<plain::ByReference, plain::ByPointer, plain::ByValue, plain::ByHandle>);
#endif

}  // namespace

// ---- what the detection cannot see ----

TEST(a_constructor_that_is_ambiguous_with_a_deleted_overload_beside_an_inherited_one) {
    // the class of docs/reflection.md: made from a Config by its own constructor, and by the
    // detection from a Config and a Logger, by the constructor of its base
    expect<unseen::Cached>({"unseen::Cached(unseen::Config) -> unseen::Cached", "Cached(const Config&)"},
                           {"unseen::Cached(unseen::Config, unseen::Logger) -> unseen::Cached", "Repository(const Config&, Logger&)"});
}

TEST(a_constructor_that_is_ambiguous_with_a_private_or_protected_overload_beside_an_inherited_one) {
    expect<unseen::BesideAPrivateOverload>(
        {"unseen::BesideAPrivateOverload(unseen::Config) -> unseen::BesideAPrivateOverload", "BesideAPrivateOverload(const Config&)"},
        {"unseen::BesideAPrivateOverload(unseen::Config, unseen::Logger) -> unseen::BesideAPrivateOverload",
         "Repository(const Config&, Logger&)"});
    expect<unseen::BesideAProtectedOverload>(
        {"unseen::BesideAProtectedOverload(unseen::Config) -> unseen::BesideAProtectedOverload",
         "BesideAProtectedOverload(const Config&)"},
        {"unseen::BesideAProtectedOverload(unseen::Config, unseen::Logger) -> unseen::BesideAProtectedOverload",
         "Repository(const Config&, Logger&)"});
}

TEST(a_constructor_that_takes_a_std_any_by_value_beside_an_inherited_one) {
    // static reflection passes three components, the detection two: the std::any is not asked for
    expect<unseen::Audited>(
        {"unseen::Audited(unseen::Config, unseen::Logger, std::any) -> unseen::Audited", "Audited(const Config&, Logger&, std::any)"},
        {"unseen::Audited(unseen::Config, unseen::Logger) -> unseen::Audited", "Repository(const Config&, Logger&)"});
}

TEST(a_constructor_behind_a_deleted_template_beside_an_inherited_one) {
    expect<unseen::BehindADeletedTemplate>(
        {"unseen::BehindADeletedTemplate(unseen::Config) -> unseen::BehindADeletedTemplate", "BehindADeletedTemplate(const Config&)"},
        {"unseen::BehindADeletedTemplate(unseen::Config, unseen::Logger) -> unseen::BehindADeletedTemplate",
         "Repository(const Config&, Logger&)"});
}

TEST(a_constructor_with_seventeen_parameters_beside_an_inherited_one) {
    expect<unseen::WithSeventeenParameters>(
        {"unseen::WithSeventeenParameters(unseen::Config, unseen::Logger, int, int, int, int, int, int, int, int, int, int, int, "
         "int, int, int, int) -> unseen::WithSeventeenParameters",
         "WithSeventeenParameters(const Config&, Logger&, fifteen times int&)"},
        {"unseen::WithSeventeenParameters(unseen::Config, unseen::Logger) -> unseen::WithSeventeenParameters",
         "Repository(const Config&, Logger&)"});
}

TEST(a_constructor_that_is_not_seen_beside_a_template_whose_parameters_all_convert) {
    // no inheritance: a template of which no parameter is deduced, and a pack that is empty
    expect<unseen::Cache>({"unseen::Cache(std::any) -> unseen::Cache", "Cache(std::any)"},
                          {"unseen::Cache(unseen::Config, unseen::Logger) -> unseen::Cache", "the template Cache(Config&, Logger&)"});
    expect<unseen::BesideAnEmptyPack>(
        {"unseen::BesideAnEmptyPack(std::any) -> unseen::BesideAnEmptyPack", "BesideAnEmptyPack(std::any)"},
        {"unseen::BesideAnEmptyPack() -> unseen::BesideAnEmptyPack", "the template BesideAnEmptyPack(References&...)"});
}

TEST(a_class_that_static_reflection_refuses_and_the_detection_reads) {
#if DICXX_REFLECTION
    // static reflection says why: several constructors, and no constructor that is no template
    static_assert(how_made<unseen::TwoOfWhichOneIsSeen>() == Construction::several_constructors);
    static_assert(how_made<unseen::OnlyATemplate>() == Construction::no_public_constructor);
#endif
    expect<unseen::TwoOfWhichOneIsSeen>(
        refused, {"unseen::TwoOfWhichOneIsSeen(unseen::Config) -> unseen::TwoOfWhichOneIsSeen", "TwoOfWhichOneIsSeen(Config&)"});
    expect<unseen::OnlyATemplate>(
        refused, {"unseen::OnlyATemplate(unseen::Config) -> unseen::OnlyATemplate", "the template OnlyATemplate(Config&)"});
}

// ---- the way out, which is the same for every frontend and needs no detection ----

TEST(a_class_that_declares_its_constructor_is_made_by_it) {
    static_assert(how_made<unseen::CachedAndDeclared>() == Construction::declared);
    CHECK_EQ(call_of<unseen::CachedAndDeclared>(), "unseen::CachedAndDeclared(unseen::Config) -> unseen::CachedAndDeclared");
    CHECK_EQ(made_by<unseen::CachedAndDeclared>(), "CachedAndDeclared(const Config&)");
}

TEST(a_binding_that_names_the_parameter_types_makes_the_class_by_that_constructor) {
    // for a class that cannot be changed: constructor_with, or a closure that calls the constructor
    const auto by_types = constructor_with<unseen::Cached, const unseen::Config&>();
    CHECK_EQ(by_types.provider().to_string(), "unseen::Cached(unseen::Config) -> unseen::Cached");
    const Module components = module(make<unseen::Config>().from_value(unseen::Config{}), make<unseen::Cached>().from(by_types),
                                     make<unseen::Audited>().from([](const unseen::Config& config, unseen::Logger& log) {
                                         return unseen::Audited(config, log, std::any(1));
                                     }),
                                     make<unseen::Logger>().from_value(unseen::Logger{}));
    const auto cached = Injector().run(components, Activation{}, [](unseen::Cached& made) { return std::string(made.how); });
    REQUIRE(cached.has_value());
    CHECK_EQ(*cached, "Cached(const Config&)");
    const auto audited = Injector().run(components, Activation{}, [](unseen::Audited& made) { return std::string(made.how); });
    REQUIRE(audited.has_value());
    CHECK_EQ(*audited, "Audited(const Config&, Logger&, std::any)");
}

// ---- what the detection reads as static reflection does ----

TEST(a_class_with_one_constructor_is_read_alike_by_static_reflection_and_by_the_detection) {
#if DICXX_REFLECTION || defined(DICXX_CONSTRUCTOR_DETECTION)
    CHECK_EQ(call_of<plain::ByReference>(), "plain::ByReference(plain::Config, plain::Logger) -> plain::ByReference");
    CHECK_EQ(call_of<plain::ByPointer>(), "plain::ByPointer(plain::Config, plain::Logger) -> plain::ByPointer");
    CHECK_EQ(call_of<plain::ByValue>(), "plain::ByValue(plain::Config, std::optional<int>) -> plain::ByValue");
    CHECK_EQ(call_of<plain::ByHandle>(), "plain::ByHandle(plain::Config*) -> plain::ByHandle");
    CHECK(constructor<plain::ByHandle>().provider().params().front().key == key_of<plain::Config*>());
    CHECK(constructor<plain::ByPointer>().provider().params().front().key == key_of<plain::Config>());
#else
    // without the macro none of them is read
    CHECK_EQ(call_of<plain::ByReference>(), "refused");
    CHECK_EQ(call_of<plain::ByPointer>(), "refused");
    CHECK_EQ(call_of<plain::ByValue>(), "refused");
    CHECK_EQ(call_of<plain::ByHandle>(), "refused");
#endif
}

TEST(an_aggregate_is_read_by_every_frontend_and_needs_no_detection) {
    static_assert(how_made<plain::Wiring>() == Construction::aggregate);
    CHECK_EQ(call_of<plain::Wiring>(), "plain::Wiring(plain::Config, plain::Logger, int) -> plain::Wiring");
}
