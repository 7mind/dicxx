// Two things that verification must not pass over in silence: exclusions that leave no activation
// to verify, and a search for a permitted activation that is cut short.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <string>

#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;

enum class Mode { test, prod };
enum class Region { eu, us };

struct Config {
    int port = 80;
};
struct Server {
    explicit Server(const Config&) {}
};

constexpr Module app() {
    return module(make<Server>(), make<Config>().tagged(Mode::test).from_value(Config{1}),
                  make<Config>().tagged(Mode::prod, Region::eu).from_value(Config{2}),
                  make<Config>().tagged(Mode::prod, Region::us).from_value(Config{3}));
}

constexpr Verification everything() { return Verification().roots<Server>(); }

// every activation is forbidden, by exclusions of which none does it alone
constexpr Verification nothing_left() {
    return everything().exclude(Mode::test).exclude(Mode::prod, Region::eu).exclude(Mode::prod, Region::us);
}

// the same verdict inside the compiler
constexpr StaticReport vacuous_at_compile_time = verify_static(app, nothing_left());
static_assert(!vacuous_at_compile_time.ok);
static_assert(vacuous_at_compile_time.message.starts_with("verification is vacuous"));

}  // namespace

TEST(exclusions_that_forbid_every_activation_do_not_pass) {
    const Report report = verify(app(), nothing_left());
    CHECK(report.vacuous);
    CHECK(!report.ok());
    CHECK(report.failures.empty());
    CHECK_EQ(report.to_string(),
             "verification is vacuous: the exclusions forbid every activation, so nothing was verified");
}

TEST(one_activation_left_is_verified) {
    // only test remains: the module is fine there, and the verdict says that something was verified
    const Report narrowed = verify(app(), everything().exclude(Mode::prod).allow_unused());
    CHECK(!narrowed.vacuous);
    CHECK_EQ(narrowed.ok() ? std::string() : narrowed.to_string(), "");

    const Report whole = verify(app(), everything());
    CHECK(!whole.vacuous);
    CHECK_EQ(whole.ok() ? std::string() : whole.to_string(), "");
}

TEST(a_search_that_is_cut_short_is_an_incomplete_verification) {
    // Whether an activation is left takes a search as soon as several exclusions must be weighed
    // together. One step of it is not enough here.
    const Verification narrow = everything().exclude(Mode::prod, Region::eu).exclude(Mode::test, Region::us).allow_unused();
    const Report cut = verify(app(), narrow.search_budget(1));
    CHECK(cut.incomplete);
    CHECK(cut.search_exhausted);
    CHECK(!cut.ok());
    CHECK_EQ(cut.to_string(), "verification is incomplete: the search for an activation that the exclusions permit "
                              "exhausted its budget; nothing is proved");

    // the budget of pairs is another one, and says so
    const Report few = verify(app(), narrow.budget(1));
    CHECK(few.incomplete);
    CHECK(!few.search_exhausted);
    CHECK(few.to_string().starts_with("verification is incomplete: the budget was exhausted after 1 pairs"));

    // with the default bound the same question is answered
    const Report answered = verify(app(), narrow);
    CHECK(!answered.incomplete);
    CHECK_EQ(answered.ok() ? std::string() : answered.to_string(), "");

    // a bound that is no bound is refused
    const Report refused = verify(app(), narrow.search_budget(0));
    CHECK(!refused.ran());
    REQUIRE_EQ(refused.invalid_options.size(), std::size_t{1});
    CHECK_EQ(refused.invalid_options[0], "the search budget must be positive, got 0");
}

TEST(an_exclusion_is_given_as_arguments_or_as_a_list) {
    // a combination that is known only when the program runs, as when it is read from text
    const std::vector<Choice> combination{Choice(Mode::prod), Choice(Region::us)};
    const Report listed = verify(app(), everything().exclude(combination).allow_unused());
    const Report written = verify(app(), everything().exclude(Mode::prod, Region::us).allow_unused());
    CHECK_EQ(listed.to_string(), written.to_string());
    CHECK_EQ(listed.examined, written.examined);
    CHECK(listed.ok());
    // an empty list forbids nothing in particular and is refused, like an exclusion without choices
    const Report empty = verify(app(), everything().exclude(std::vector<Choice>{}));
    CHECK(!empty.ran());
    CHECK(!verify(app(), everything().exclude()).ran());
}

// the same during constant evaluation
constexpr bool listed_exclusions_at_compile_time() {
    const std::vector<Choice> one{Choice(Mode::test)};
    const std::vector<Choice> other{Choice(Mode::prod)};
    return verify(app(), everything().exclude(one).exclude(other)).vacuous;
}
static_assert(listed_exclusions_at_compile_time());
