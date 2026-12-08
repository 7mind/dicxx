// What the compiler computed, kept without static storage: the frontend without static reflection
// has no std::define_static_string and no std::define_static_array (P3491), so a StaticReport
// keeps the text of its report in itself, and a StaticPlan its tables. Both have a fixed capacity.
// A report that is longer is cut and says so; a plan that is larger is not made, and says what it
// needs.
//
// This program is always compiled with DICXX_NO_REFLECTION, and with capacities that are small
// enough for an ordinary report and an ordinary plan to exceed them:
// DICXX_STATIC_REPORT_CAPACITY=256 and DICXX_STATIC_PLAN_CAPACITY=96.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <string>
#include <string_view>

#include "dicxx/dicxx.hpp"

#if DICXX_REFLECTION
#error "this test is about the frontend without static reflection: compile it with DICXX_NO_REFLECTION"
#endif

namespace app {

struct Config {
    int port = 80;
};
struct Logger {
    explicit Logger(const Config&) {}
};
struct Database {
    Database(const Config&, Logger&) {}
};
struct Cache {
    Cache(Database&, Logger&) {}
};
struct Server {
    Server(Database&, Cache&, Logger&) {}
};

enum class Mode { test, prod };

// a module that verifies
constexpr dicxx::Module whole() {
    using namespace dicxx;
    return module(make<Config>().from_value(Config{}), make<Logger>(), make<Database>(), make<Cache>(), make<Server>());
}

// the same without the configuration: every component lacks it, and the report of that is long
constexpr dicxx::Module without_config() {
    using namespace dicxx;
    return module(make<Logger>(), make<Database>(), make<Cache>(), make<Server>());
}

// two bindings: a plan that fits the small tables
constexpr dicxx::Module small() {
    using namespace dicxx;
    return module(make<Config>().from_value(Config{}), make<Logger>());
}

}  // namespace app

namespace {

using namespace dicxx;
using dicxx::detail::FixedText;
using dicxx::detail::static_text;

// the capacities are what the macros say
static_assert(dicxx::detail::static_report_capacity == 256);
static_assert(dicxx::detail::static_plan_capacity == 96);

constexpr Verification of_the_server() { return Verification().roots<app::Server>(); }

// ---- a report that fits ----

constexpr StaticReport passed = verify_static(app::whole, of_the_server());
static_assert(passed.ok, passed.message);
static_assert(!passed.message.cut());
static_assert(passed.message == verify(app::whole(), of_the_server()).to_string());
static_assert(std::string_view(passed.message).starts_with("verification passed: every permitted activation gives a plan"));

// ---- a report that is cut ----

constexpr StaticReport failed = verify_static(app::without_config, of_the_server());
static_assert(!failed.ok);
static_assert(failed.message.cut());
static_assert(failed.message.size() == 256);

// the whole report, which the running program still has
constexpr std::size_t whole_size = verify(app::without_config(), of_the_server()).to_string().size();
static_assert(whole_size > 256);

constexpr bool the_cut_report_is_the_start_of_the_report_and_a_line_that_says_so() {
    const std::string whole = verify(app::without_config(), of_the_server()).to_string();
    const std::string mark =
        "\n[...] the report is cut: it has " + detail::decimal(whole.size()) + " characters, and DICXX_STATIC_REPORT_CAPACITY is 256";
    const std::string_view kept = failed.message;
    return kept.ends_with(mark) && kept.substr(0, 256 - mark.size()) == std::string_view(whole).substr(0, 256 - mark.size());
}
static_assert(the_cut_report_is_the_start_of_the_report_and_a_line_that_says_so());

// ---- the text itself ----

// The dots are appended: with the standard library of GCC 13, Clang cannot evaluate the constructor
// std::string(size, '.') during constant evaluation (probes/constant_string_of_characters.cpp).
constexpr std::string dots(std::size_t size) {
    std::string out;
    out.append(size, '.');
    return out;
}

// a text of exactly the capacity is kept whole, and one character more is cut
static_assert(!static_text(dots(256)).cut() && static_text(dots(256)) == dots(256));
static_assert(!static_text(dots(255)).cut() && static_text(dots(255)).size() == 255);
static_assert(static_text(dots(257)).cut() && static_text(dots(257)).size() == 256);
static_assert(static_text("").empty() && !static_text("").cut());
static_assert(std::string_view(static_text(dots(257))).ends_with("the report is cut: it has 257 characters, and DICXX_STATIC_REPORT_CAPACITY is 256"));
// a text is compared with a text, with a std::string_view and with a std::string
static_assert(static_text("abc") == static_text("abc") && static_text("abc") != static_text("abd"));
static_assert(static_text("abc") == std::string_view("abc") && static_text("abc") == std::string("abc") && static_text("abc") == "abc");
static_assert(std::string_view("abc") == static_text("abc"));
// A text that is appended to and does not fit ends with the general mark: the diagnostics of the
// library are such texts.
constexpr FixedText<16> appended() {
    FixedText<16> text;
    text.append("0123456789");
    text.append("abcdefghij");
    text.append("more");
    return text;
}
static_assert(appended().cut() && appended() == "0123456789 [...]");
static_assert(FixedText<16>::fitted("0123456789abcdefghij", "!cut") == "0123456789ab!cut");
static_assert(FixedText<16>::fitted("0123456789abcdef", "!cut") == "0123456789abcdef");

// ---- a plan that fits, and one that does not ----

constexpr StaticPlan small_plan = plan_static(app::small, {}, roots<app::Logger>());
static_assert(small_plan.ok(), small_plan.message());
static_assert(small_plan.message().empty());

constexpr StaticPlan large_plan = plan_static(app::whole, {app::Mode::prod}, roots<app::Server>());
static_assert(!large_plan.ok());
// what it needs comes first in the message, which is itself kept in a text of the small capacity
static_assert(large_plan.message().starts_with("the plan does not fit a StaticPlan: it needs 114 numbers, 33 types and 0 "
                                               "characters of names, and DICXX_STATIC_PLAN_CAPACITY is 96 of each"));
// planning itself succeeds: it is the tables that are too small
static_assert(plan(app::whole(), {app::Mode::prod}, roots<app::Server>()).has_value());

}  // namespace

TEST(a_report_that_fits_is_the_report) {
    CHECK(passed.ok);
    CHECK_EQ(std::string(passed.message), verify(app::whole(), of_the_server()).to_string());
    CHECK(!passed.message.cut());
}

TEST(a_report_that_does_not_fit_is_cut_and_says_so) {
    const std::string whole = verify(app::without_config(), of_the_server()).to_string();
    const std::string_view kept = failed.message;
    CHECK(!failed.ok);
    CHECK_EQ(kept.size(), std::size_t{256});
    REQUIRE(whole.size() > 256);
    const std::string mark = "\n[...] the report is cut: it has " + std::to_string(whole.size()) +
                             " characters, and DICXX_STATIC_REPORT_CAPACITY is 256";
    CHECK(kept.ends_with(mark));
    CHECK_EQ(kept.substr(0, 256 - mark.size()), std::string_view(whole).substr(0, 256 - mark.size()));
    // the start of the report is what a reader needs first: the verdict and the first failure
    CHECK(kept.starts_with("verification failed: "));
    CHECK(kept.find("missing binding: app::Config") != std::string_view::npos);
}

TEST(a_plan_that_fits_is_joined_with_its_module) {
    const auto thawed = small_plan.thaw(app::small());
    REQUIRE(thawed.has_value());
    const auto planned = plan(app::small(), {}, roots<app::Logger>());
    REQUIRE(planned.has_value());
    CHECK_EQ(thawed->to_string(), planned->to_string());
    const auto locator = Injector().produce(*thawed);
    CHECK(locator.has_value());
}

TEST(a_plan_that_does_not_fit_is_not_made_and_says_what_it_needs) {
    CHECK(!large_plan.ok());
    const std::string message(large_plan.message());
    CHECK(message.find(" numbers, ") != std::string::npos);
    CHECK(message.find(" types and ") != std::string::npos);
    // a plan that was not made is joined with nothing
    const auto thawed = large_plan.thaw(app::whole());
    REQUIRE(!thawed.has_value());
    CHECK_EQ(thawed.error(), message);
}
