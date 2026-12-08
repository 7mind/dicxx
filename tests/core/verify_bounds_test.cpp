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
#if DICXX_DEFINE_STATIC
constexpr StaticReport vacuous_at_compile_time = verify_static(app, nothing_left());
static_assert(!vacuous_at_compile_time.ok);
static_assert(vacuous_at_compile_time.message.starts_with("verification is vacuous"));
#else
// verify_static keeps its report in static storage, which the frontend without static reflection
// cannot: the verification runs during constant evaluation all the same
static_assert(!verify(app(), nothing_left()).ok());
static_assert(verify(app(), nothing_left()).to_string().starts_with("verification is vacuous"));
#endif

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
    // a search that did not finish has not found that nothing is left
    CHECK(!cut.vacuous);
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

namespace bounds {

enum class A { a0, a1 };
enum class B { b0, b1 };
enum class C { c0, c1 };
struct K1 {
    int v;
};
struct K2 {
    int v;
};
struct Root {
    Root(const K1&, const K2&) {}
};

// each key has a default that the two tagged bindings always override: two unused bindings
constexpr Module overridden_defaults() {
    return module(make<Root>(), make<K1>().from_value(K1{0}), make<K1>().tagged(A::a0).from_value(K1{1}),
                  make<K1>().tagged(A::a1).from_value(K1{2}), make<K2>().from_value(K2{0}),
                  make<K2>().tagged(A::a0).from_value(K2{1}), make<K2>().tagged(A::a1).from_value(K2{2}));
}

}  // namespace bounds

// Found by review: the budget of the search can run out while the unused bindings are listed, and
// what was listed until then stayed in a report that says that nothing is proved.
TEST(an_incomplete_report_lists_no_unused_bindings) {
    const Verification base = Verification().roots<bounds::Root>().exclude(bounds::B::b0, bounds::C::c0);
    const Report whole = verify(bounds::overridden_defaults(), base);
    CHECK(!whole.incomplete);
    CHECK_EQ(whole.unused.size(), std::size_t{2});
    int incomplete = 0;
    for (int steps = 1; steps <= 30; ++steps) {
        const Report report = verify(bounds::overridden_defaults(), base.search_budget(steps));
        if (report.incomplete) {
            ++incomplete;
            CHECK_EQ(report.unused.size(), std::size_t{0});
            CHECK(report.failures.empty() || !report.ok());
        }
    }
    // the budgets tried must include some that are too small, or the test proves nothing
    CHECK(incomplete > 0);
}

namespace blame {

enum class Gate { open, shut };
enum class Lane { left, right };
struct Toll {
    int fee;
};

// the toll depends on the gate; the lane matters to the exclusion only
constexpr Module tolls() {
    return module(make<Toll>().tagged(Gate::open).from_value(Toll{0}),
                  make<Toll>().tagged(Gate::shut).from_value(Toll{1}));
}

}  // namespace blame

// A report names the budget that ran out, because that is the one to raise. When the budget of
// pairs ends a verification, nothing is searched for afterwards: the budget of the search, which
// was enough until then, cannot run out over a list of unused bindings that the report would not
// carry anyway.
TEST(a_verification_that_the_budget_of_pairs_ends_does_not_blame_the_search) {
    using namespace blame;
    // The exclusion names the second choice of both axes, so the first choice that a search tries
    // settles it. Whether any activation is left takes one step, whether one with the shut gate is
    // left takes another, and with the open gate nothing is to be searched.
    const Verification all = Verification().roots<Toll>().exclude(Gate::shut, Lane::right);
    const Report whole = verify(tolls(), all);
    CHECK_EQ(whole.ok() ? std::string() : whole.to_string(), "");
    // three pairs: the toll under no choice, with the open gate, and with the shut gate
    CHECK_EQ(whole.examined, 3);

    // The whole verification takes two steps of the search, one for the first pair and one for
    // the third: a budget of two steps allows them, and a budget of one step allows one.
    const Report enough_steps = verify(tolls(), all.search_budget(2));
    CHECK_EQ(enough_steps.ok() ? std::string() : enough_steps.to_string(), "");
    const Report short_of_steps = verify(tolls(), all.search_budget(1));
    CHECK(short_of_steps.incomplete);
    CHECK(short_of_steps.search_exhausted);

    // two pairs, and the same single step: the pairs run out first, and the report says so
    const Report short_of_pairs = verify(tolls(), all.budget(2).search_budget(1));
    CHECK(short_of_pairs.incomplete);
    CHECK(!short_of_pairs.search_exhausted);
    CHECK_EQ(short_of_pairs.examined, 2);
    CHECK(short_of_pairs.unused.empty());
    CHECK(short_of_pairs.to_string().starts_with("verification is incomplete: the budget was exhausted after 2 pairs"));
}

// Found by review: the verdict of the solver called itself fine when nothing was verified.
TEST(a_vacuous_verdict_of_the_solver_is_not_ok) {
    using namespace dicxx::solver;
    Problem p;
    p.axes = {2};
    p.keys = 1;
    p.is_set = {false};
    p.provided = {false};
    p.fallback = {none};
    p.roots = {0};
    const Compiled compiled = compile(p).value();
    VerifyOptions options;
    options.excluded = {{Point{0, 0}}, {Point{0, 1}}};
    const Verdict verdict = dicxx::solver::verify(compiled, options).value();
    CHECK(verdict.vacuous);
    CHECK(!verdict.ok());
}

// The solver is used without the library around it as well, and refuses a bound that is none
// itself: a negative budget of the search would end every search at its first step, and the
// verdict would only say that it is incomplete.
TEST(the_solver_refuses_a_negative_budget_of_the_search) {
    using namespace dicxx::solver;
    Problem p;
    p.axes = {2, 2};
    p.keys = 1;
    p.is_set = {false};
    p.provided = {true};
    p.fallback = {none};
    p.roots = {0};
    const Compiled compiled = compile(p).value();
    VerifyOptions options;
    options.excluded = {{Point{0, 1}, Point{1, 1}}};
    CHECK(dicxx::solver::verify(compiled, options).value().ok());
    options.search_budget = -1;
    const auto refused = dicxx::solver::verify(compiled, options);
    REQUIRE(!refused.has_value());
    CHECK_EQ(refused.error(), "the search budget is negative");
}
