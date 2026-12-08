// One source for both frontends: what docs/api.md and README.md show of an application that a
// compiler with static reflection and one without both compile, and that means the same to both.
// The pieces are the files of doc/ that the documents quote word for word (the build checks that:
// the tests docs.api.quotes and readme.quotes.portable); they are compiled here, by whichever
// frontend the build has, and every expectation of this file is one text for both.
//
// The program is built as a reader of the documents builds it, without
// DICXX_CONSTRUCTOR_DETECTION (CMakeLists.txt): without static reflection no constructor is looked
// for, and every class of this file that is no aggregate declares the constructor that receives
// components. What the library reads when it is asked to look for a constructor, and where that
// differs from static reflection, is the subject of detection_test.cpp.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/dicxx.hpp"

namespace portable {

struct Config {
    std::string url = "db.internal";
};
struct Logger {
    std::string prefix = "log";
};
struct Repository {
    virtual ~Repository() = default;
    virtual std::string describe() const = 0;
};

#include "core/doc/portable_axis.inc"

#include "core/doc/portable_classes.inc"

struct Service {
    using dicxx_inject = void(Repository&, Mailer&, Limits);

    Service(Repository& repository, Mailer& mailer, Limits limits)
        : repository(&repository), mailer(&mailer), retries(limits.retries) {}
    std::string describe() const { return repository->describe() + "; " + mailer->text; }
    Repository* repository;
    Mailer* mailer;
    int retries;
};

#include "core/doc/portable_module.inc"

}  // namespace portable

// what README.md shows
namespace brief {

struct Database {
    std::string url;
};

#include "core/doc/portable_short.inc"

}  // namespace brief

// what README.md and docs/reflection.md show of a class with a constructor: the alias and the
// constructor, two lines
namespace declared {

struct Config {
    std::string url = "db.internal";
};
struct Logger {
    std::vector<std::string> lines;
};

#include "core/doc/portable_constructor.inc"

inline Postgres::Postgres(const Config& config, Logger& log) { log.lines.push_back("postgres at " + config.url); }

}  // namespace declared

namespace {

using namespace dicxx;
using namespace portable;

std::vector<std::string> names_of(std::span<const char* const> names) {
    std::vector<std::string> out;
    for (const char* name : names) {
        out.emplace_back(name);
    }
    return out;
}

}  // namespace

TEST(a_class_with_a_constructor_declares_it_beside_the_constructor) {
    CHECK_EQ(constructor<declared::Postgres>().provider().to_string(),
             "declared::Postgres(declared::Config, declared::Logger) -> declared::Postgres");
    const Module components = module(make<declared::Config>().from_value(declared::Config{}),
                                     make<declared::Logger>().from_value(declared::Logger{}), make<declared::Postgres>());
    const auto lines = Injector().run(components, Activation{}, [](declared::Postgres&, declared::Logger& log) { return log.lines; });
    REQUIRE(lines.has_value());
    CHECK(*lines == std::vector<std::string>({"postgres at db.internal"}));
}

TEST(the_axes_mean_the_same_to_both_frontends) {
    CHECK_EQ(Axis<Mode>().name(), "Mode");
    CHECK(names_of(Axis<Mode>().choice_names()) == std::vector<std::string>({"test", "live"}));
    CHECK_EQ(Axis<Repo>().name(), "repo");
    CHECK(names_of(Axis<Repo>().choice_names()) == std::vector<std::string>({"prod", "memory"}));
    CHECK(!Choice(Repo::count).valid());
    CHECK_EQ((Activation{Repo::dummy, Mode::live}).to_string(), "Mode:live, repo:memory");
    const auto read = parse_activation<Repo, Mode>("repo:memory Mode:test");
    REQUIRE(read.has_value());
    CHECK(*read == (Activation{Repo::dummy, Mode::test}));
}

TEST(the_plan_is_the_same_for_both_frontends) {
    const auto planned = plan(app(), Activation{Repo::prod, Mode::live}, roots<Service>());
    REQUIRE(planned.has_value());
    std::string text = planned->to_string();
    // the positions of the bindings are lines of doc/portable_module.inc; the test is about the rest
    const std::string_view position = " (doc/portable_module.inc:";
    for (std::size_t at = text.find(position); at != std::string::npos; at = text.find(position)) {
        text.erase(at, text.find(')', at) - at + 1);
    }
    CHECK_EQ(text, "plan for portable::Service under the activation Mode:live, repo:prod\n"
                   "  make portable::Config := value() -> portable::Config\n"
                   "  make portable::Logger := value() -> portable::Logger\n"
                   "  make portable::Repository := portable::Postgres(portable::Config, portable::Logger) -> portable::Postgres "
                   "{repo:prod}\n"
                   "  make std::string@host := value() -> std::string\n"
                   "  make std::string@sender := portable::sender_of(portable::Config, std::string@host) -> std::string\n"
                   "  make int@retries := value() -> int {Mode:live}\n"
                   "  make int := value() -> int\n"
                   "  make portable::Mailer := portable::Mailer(portable::Logger, std::string@sender, int) -> portable::Mailer\n"
                   "  make portable::Limits := portable::Limits(int@retries, portable::Config) -> portable::Limits\n"
                   "  make portable::Service := portable::Service(portable::Repository, portable::Mailer, portable::Limits) -> "
                   "portable::Service");
}

TEST(the_application_runs_the_same_with_both_frontends) {
#include "core/doc/portable_run.inc"
    REQUIRE(described.has_value());
    CHECK_EQ(*described, "memory; log mail from shop@db.internal, 2 tries, 5 retries");
}

TEST(the_short_application_of_the_readme) {
    CHECK_EQ(Axis<brief::Repo>().name(), "repo");
    CHECK_EQ(constructor<brief::Replication>().provider().to_string(),
             "brief::Replication(brief::Database, brief::Database@replica) -> brief::Replication");
    auto told = Injector().run(brief::app(), Activation{brief::Repo::prod}, [](const std::string& text) { return text; });
    REQUIRE(told.has_value());
    CHECK_EQ(*told, "primary -> standby (standby)");
    told = Injector().run(brief::app(), Activation{brief::Repo::dummy}, [](const std::string& text) { return text; });
    REQUIRE(told.has_value());
    CHECK_EQ(*told, "primary -> memory (memory)");
    CHECK(brief::wiring.ok);
}

TEST(the_report_of_the_compiler_is_the_report_of_the_program) {
    CHECK(wiring.ok);
    CHECK_EQ(std::string(wiring.message), verify(app(), Verification().roots<Service>()).to_string());
    CHECK_EQ(std::string_view(wiring.message),
             "verification passed: every permitted activation gives a plan (14 pairs of a key and a partial activation "
             "examined)");
}
