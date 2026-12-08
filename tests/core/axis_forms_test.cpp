// Axes beyond the short form: an axis as a named object, enumerators that are no choices, and an
// activation read from text, as a program reads it from its command line.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <string>

#include "dicxx/dicxx.hpp"

namespace forms {

// Names and the enumerator that is no choice are said by annotations. Without static reflection,
// where an annotation cannot be written, an AxisDeclaration says the same.
#if DICXX_REFLECTION
enum class [[=dicxx::named("repo")]] Repo { prod, dummy [[=dicxx::named("fake")]] };
// the last enumerator counts the others and is no choice
enum class Mode { test, prod, count [[=dicxx::no_choice]] };
#else
enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo").choice(Repo::dummy, "fake"); }
// the last enumerator counts the others and is no choice
enum class Mode { test, prod, count };
constexpr auto dicxx_axis(Mode) { return dicxx::AxisDeclaration<Mode>().no_choice(Mode::count); }
#endif
enum class World { real, mock };

inline constexpr dicxx::Axis<Repo> repo;
inline constexpr dicxx::Axis<Mode> mode;

struct Store {
    std::string kind;
};

}  // namespace forms

namespace {

using namespace dicxx;
using namespace forms;

constexpr Module app() {
    return module(make<Store>().tagged(repo.is(Repo::prod)).from_value(Store{"postgres"}),
                  make<Store>().tagged(repo.is(Repo::dummy), mode.is(Mode::test)).from_value(Store{"memory"}),
                  make<Store>().tagged(repo.is(Repo::dummy), mode.is(Mode::prod)).from_value(Store{"file"}));
}

// the explicit form and the short form are one choice
static_assert(repo.is(Repo::prod) == Choice(Repo::prod));
static_assert(repo.name() == "repo");
static_assert(mode.name() == "Mode");
// an enumerator that is no choice does not widen the axis: two choices, not three
static_assert(mode.choices().size() == 2);
static_assert(mode.choice_names().size() == 2);
static_assert(!Choice(Mode::count).valid());
static_assert(Choice(Mode::prod).valid());

// The whole space is verified with two choices of Mode. With the counting enumerator as a third
// choice the module would have a hole there.
#if DICXX_DEFINE_STATIC
constexpr StaticReport wiring = verify_static(app, Verification().roots<Store>());
static_assert(wiring.ok, wiring.message);
#else
// verify_static keeps its report in static storage, which the frontend without static reflection
// cannot: the verification runs during constant evaluation all the same
static_assert(verify(app(), Verification().roots<Store>()).ok());
#endif

constexpr bool parsed_during_constant_evaluation() {
    const auto activation = parse_activation<Repo, Mode>("repo:fake, Mode:test");
    return activation.has_value() && *activation == Activation{Repo::dummy, Mode::test};
}
static_assert(parsed_during_constant_evaluation());

std::string error_of(std::string_view text) {
    const auto parsed = parse_activation<Repo, Mode>(text);
    return parsed.has_value() ? "parsed: " + parsed->to_string() : parsed.error();
}

}  // namespace

TEST(an_axis_object_names_its_enumeration) {
    CHECK_EQ(repo.is(Repo::dummy).to_string(), "repo:fake");
    REQUIRE_EQ(repo.choices().size(), std::size_t{2});
    CHECK(repo.choices()[0] == Choice(Repo::prod));
    CHECK(repo.choices()[1] == Choice(Repo::dummy));
    CHECK(repo.parse("fake") == std::optional<Choice>(Choice(Repo::dummy)));
    CHECK(!repo.parse("dummy").has_value());
    CHECK(!mode.parse("count").has_value());
}

TEST(an_enumerator_that_is_no_choice_is_refused_where_it_is_used) {
    const Module m = module(make<Store>().tagged(Mode::count).from_value(Store{"x"}));
    const std::vector<DefinitionError> errors = m.validate();
    REQUIRE_EQ(errors.size(), std::size_t{1});
    CHECK(errors[0].to_string().ends_with(
        "an enumerator that is marked dicxx::no_choice was given as a choice of the axis \"Mode\""));

    const auto planned = plan(app(), Activation{Mode::count}, roots<Store>());
    REQUIRE(!planned.has_value());
    CHECK(planned.error().to_string().find("dicxx::no_choice") != std::string::npos);
}

TEST(an_activation_is_read_from_text) {
    const auto both = parse_activation<Repo, Mode>("repo:prod,Mode:prod");
    REQUIRE(both.has_value());
    CHECK(*both == (Activation{Repo::prod, Mode::prod}));

    auto read = [](std::string_view text) { return parse_activation<Repo, Mode>(text).value(); };
    // separated by commas, by blanks, or by both; a partial activation; nothing at all
    CHECK(read("  Mode:test   repo:fake ") == (Activation{Mode::test, Repo::dummy}));
    CHECK(read("repo:fake") == (Activation{Repo::dummy}));
    CHECK(read("") == Activation());
    // the same choice twice is one choice
    CHECK(read("repo:prod, repo:prod") == (Activation{Repo::prod}));

    // what was read plans
    const auto planned = plan(app(), parse_activation<Repo, Mode>("repo:fake Mode:prod").value(), roots<Store>());
    REQUIRE(planned.has_value());
    const auto locator = Injector().produce(*planned);
    REQUIRE(locator.has_value());
    CHECK_EQ(locator->get<Store>().kind, "file");
}

// An activation may come from a file that has one choice on a line. Every kind of whitespace ends
// an item, not only the blank: which is why no name of an axis or of a choice may contain any.
TEST(an_activation_is_read_from_several_lines) {
    const Activation wanted{Repo::dummy, Mode::prod};
    for (std::string_view text : {"repo:fake\nMode:prod\n", "repo:fake\r\nMode:prod\r\n", "\trepo:fake\tMode:prod",
                                  "repo:fake\vMode:prod", "repo:fake\fMode:prod", "\n\nrepo:fake,\n\tMode:prod\n\n"}) {
        CHECK_EQ(error_of(text), "parsed: " + wanted.to_string());
    }
    // the word for the empty activation may stand on a line of its own as well
    CHECK_EQ(error_of("\n(empty)\r\n"), "parsed: (empty)");
}

TEST(what_cannot_be_read_is_said_with_what_could_be) {
    CHECK_EQ(error_of("world:real"), "unknown axis \"world\" in \"world:real\": the axes are repo, Mode");
    CHECK_EQ(error_of("repo:dummy"), "unknown choice \"dummy\" of the axis \"repo\": its choices are prod, fake");
    CHECK_EQ(error_of("Mode:count"), "unknown choice \"count\" of the axis \"Mode\": its choices are test, prod");
    CHECK_EQ(error_of("repo"), "\"repo\" is not of the form axis:choice");
    CHECK_EQ(error_of("repo:"), "\"repo:\" is not of the form axis:choice");
    CHECK_EQ(error_of(":prod"), "\":prod\" is not of the form axis:choice");
    CHECK_EQ(error_of("repo:prod:x"), "\"repo:prod:x\" is not of the form axis:choice");
    CHECK_EQ(error_of("repo:prod repo:fake"), "two choices of the axis \"repo\": \"prod\" and \"fake\"");
}

namespace one {
enum class Mode { test, prod };
}
namespace two {
enum class Mode { slow, fast };
}

// Found by review: the empty activation prints as "(empty)", which was not read back; and of two
// axes with one name only the first was ever read, without a word.
TEST(what_is_printed_is_read_back_and_two_axes_of_one_name_are_refused) {
    CHECK_EQ(Activation().to_string(), "(empty)");
    using Both = std::expected<Activation, std::string>;
    const Both empty = parse_activation<Repo, Mode>(Activation().to_string());
    REQUIRE(empty.has_value());
    CHECK(*empty == Activation());
    // the word stands for nothing only when it stands alone
    const Both mixed = parse_activation<Repo, Mode>("(empty) repo:prod");
    CHECK(!mixed.has_value());

    const Both clash = parse_activation<one::Mode, two::Mode>("Mode:prod");
    REQUIRE(!clash.has_value());
    CHECK_EQ(clash.error(), "the axis name \"Mode\" is used by two enumerations: one::Mode and two::Mode");
}
