// AxisDeclaration (dicxx/axis.hpp): what an enumeration says about itself as an axis without an
// annotation, by a function dicxx_axis that is declared beside it. Both frontends read it, and
// every case of this file means the same with and without static reflection, except where it
// says otherwise.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <string>
#include <string_view>
#include <vector>

#include "dicxx/dicxx.hpp"

namespace shop {

// another name for the axis, another name for one choice, and an enumerator that is no choice
enum class Repo { prod, dummy, count };
constexpr auto dicxx_axis(Repo) {
    return dicxx::AxisDeclaration<Repo>().named("repo").choice(Repo::dummy, "fake").no_choice(Repo::count);
}

// an enumeration without a declaration has the names of its identifiers
enum class Mode { test, live };

// a declaration that says nothing changes nothing
enum class Quiet { on, off };
constexpr auto dicxx_axis(Quiet) { return dicxx::AxisDeclaration<Quiet>(); }

// an enumeration without a scope
enum Colour { red, green };
constexpr auto dicxx_axis(Colour) { return dicxx::AxisDeclaration<Colour>().named("colour"); }

// an enumeration of a class: the function is a friend of the class
struct Settings {
    enum class Level { low, high };
    friend constexpr auto dicxx_axis(Level) { return dicxx::AxisDeclaration<Level>().named("level").choice(Level::high, "max"); }
};

// what is said twice about one enumerator: the name that is said last, and no choice once it is
// said to be none
enum class Twice { first, second, third };
constexpr auto dicxx_axis(Twice) {
    return dicxx::AxisDeclaration<Twice>()
        .choice(Twice::first, "one")
        .choice(Twice::first, "uno")
        .no_choice(Twice::third)
        .choice(Twice::third, "three");
}

#if DICXX_REFLECTION
// With static reflection the declaration comes before the annotations: its names replace theirs,
// and an enumerator is no choice when either says so.
enum class [[=dicxx::named("annotated")]] Both {
    first [[=dicxx::named("one")]],
    second [[=dicxx::named("two")]],
    third [[=dicxx::no_choice]],
    fourth,
};
constexpr auto dicxx_axis(Both) {
    return dicxx::AxisDeclaration<Both>().named("declared").choice(Both::first, "uno").no_choice(Both::fourth);
}
#endif

struct Store {
    std::string kind;
};

}  // namespace shop

namespace {

using namespace dicxx;
using namespace shop;

std::vector<std::string> names_of(std::span<const char* const> names) {
    std::vector<std::string> out;
    for (const char* name : names) {
        out.emplace_back(name);
    }
    return out;
}

// the declaration is read during constant evaluation
static_assert(Axis<Repo>().name() == "repo");
static_assert(Axis<Repo>().choices().size() == 2);
static_assert(Choice(Repo::dummy).to_string() == "repo:fake");
static_assert(!Choice(Repo::count).valid());
static_assert(Axis<Mode>().name() == "Mode");
static_assert(Axis<Quiet>().name() == "Quiet");

constexpr Module app() {
    return module(make<Store>().tagged(Repo::prod).from_value(Store{"postgres"}),
                  make<Store>().tagged(Repo::dummy, Mode::test).from_value(Store{"memory"}),
                  make<Store>().tagged(Repo::dummy, Mode::live).from_value(Store{"file"}));
}
// the enumerator that is no choice does not widen the space: with it the module had a hole
static_assert(verify(app(), Verification().roots<Store>()).ok());

}  // namespace

TEST(the_declaration_names_the_axis_and_its_choices) {
    const Axis<Repo> repo;
    CHECK_EQ(repo.name(), "repo");
    CHECK(names_of(repo.choice_names()) == std::vector<std::string>({"prod", "fake"}));
    CHECK_EQ(Choice(Repo::prod).to_string(), "repo:prod");
    CHECK_EQ(Choice(Repo::dummy).to_string(), "repo:fake");
    CHECK(repo.parse("fake") == Choice(Repo::dummy));
    // the identifier is no longer the name of the choice
    CHECK(!repo.parse("dummy").has_value());
    CHECK_EQ((Activation{Repo::dummy, Mode::live}).to_string(), "Mode:live, repo:fake");
}

TEST(an_enumerator_that_is_declared_no_choice_is_none) {
    CHECK(!Choice(Repo::count).valid());
    CHECK(!Axis<Repo>().parse("count").has_value());
    CHECK_EQ(Axis<Repo>().choices().size(), std::size_t{2});
    const auto read = parse_activation<Repo>("repo:count");
    REQUIRE(!read.has_value());
    CHECK(read.error().find("count") != std::string::npos);
}

TEST(an_enumeration_without_a_declaration_and_one_whose_declaration_says_nothing) {
    CHECK_EQ(Axis<Mode>().name(), "Mode");
    CHECK(names_of(Axis<Mode>().choice_names()) == std::vector<std::string>({"test", "live"}));
    CHECK_EQ(Axis<Quiet>().name(), "Quiet");
    CHECK(names_of(Axis<Quiet>().choice_names()) == std::vector<std::string>({"on", "off"}));
}

TEST(an_enumeration_without_a_scope_and_an_enumeration_of_a_class) {
    CHECK_EQ(Axis<Colour>().name(), "colour");
    CHECK(names_of(Axis<Colour>().choice_names()) == std::vector<std::string>({"red", "green"}));
    CHECK_EQ(Choice(green).to_string(), "colour:green");

    CHECK_EQ(Axis<Settings::Level>().name(), "level");
    CHECK(names_of(Axis<Settings::Level>().choice_names()) == std::vector<std::string>({"low", "max"}));
}

TEST(what_a_declaration_says_twice) {
    CHECK(names_of(Axis<Twice>().choice_names()) == std::vector<std::string>({"uno", "second"}));
    CHECK(!Choice(Twice::third).valid());
}

TEST(a_declared_axis_is_read_from_text_and_planned) {
    const auto activation = parse_activation<Repo, Mode>("repo:fake Mode:live");
    REQUIRE(activation.has_value());
    CHECK(*activation == (Activation{Repo::dummy, Mode::live}));
    const auto planned = plan(app(), *activation, roots<Store>());
    REQUIRE(planned.has_value());
    const auto locator = Injector().produce(*planned);
    REQUIRE(locator.has_value());
    CHECK_EQ(locator->get<Store>().kind, "file");
    // a report names the choices as the declaration names them
    const Report report = verify(module(make<Store>().tagged(Repo::prod).from_value(Store{"postgres"})),
                                 Verification().roots<Store>());
    CHECK(!report.ok());
    CHECK(report.to_string().find("repo:fake") != std::string::npos);
}

TEST(where_an_axis_is_declared) {
    const Position& where = Choice(Repo::prod).axis_origin();
    CHECK(std::string_view(where.file_name()).ends_with("axis_declaration_test.cpp"));
#if DICXX_REFLECTION
    // the enumeration itself
    CHECK_EQ(where.line(), 17u);
    CHECK(std::string_view(Choice(Mode::test).axis_origin().file_name()).ends_with("axis_declaration_test.cpp"));
    CHECK_EQ(Choice(Mode::test).axis_origin().line(), 23u);
#else
    // Without static reflection the place of an enumeration is not known: that of its
    // declaration as an axis stands in, and an enumeration without one has no place.
    CHECK_EQ(where.line(), 19u);
    CHECK_EQ(std::string_view(Choice(Mode::test).axis_origin().file_name()), "");
    CHECK_EQ(Choice(Mode::test).axis_origin().line(), 0u);
#endif
}

#if DICXX_REFLECTION
TEST(the_declaration_comes_before_the_annotations) {
    CHECK_EQ(Axis<Both>().name(), "declared");
    // first: the name of the declaration; second: the name of the annotation; third and fourth:
    // no choices, by the annotation and by the declaration
    CHECK(names_of(Axis<Both>().choice_names()) == std::vector<std::string>({"uno", "two"}));
    CHECK(!Choice(Both::third).valid());
    CHECK(!Choice(Both::fourth).valid());
}
#endif
