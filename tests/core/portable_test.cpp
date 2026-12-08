// One source for both frontends: what docs/api.md and README.md show of an application that a
// compiler with static reflection and one without both compile, and that means the same to both.
// The pieces are the files of doc/ that the documents quote word for word (the build checks that:
// the tests docs.api.quotes and readme.quotes.portable); they are compiled here, by whichever
// frontend the build has, and every expectation of this file is one text for both.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/dicxx.hpp"

// Classes that say nothing about themselves: one public constructor, or an aggregate. Both
// frontends read them as they are, each in its own way, and must read the same.
namespace plain {

struct Config {
    int port = 8080;
};
struct Logger {};

struct ByReference {
    ByReference(Config&, const Logger&) {}
};
struct ByPointer {
    ByPointer(Config*, const Logger*) {}
};
struct ByValue {
    ByValue(Config, std::optional<int>) {}
};
// a reference to a pointer: the component is the pointer itself
struct ByHandle {
    explicit ByHandle(Config* const&) {}
};
struct Wiring {
    Config& config;
    const Logger* log;
    int retries;
};

}  // namespace plain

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
struct InMemory : Repository {
    std::string describe() const override { return "memory"; }
};

#include "core/doc/portable_axis.inc"

#include "core/doc/portable_classes.inc"

struct Service {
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

TEST(a_class_that_says_nothing_is_read_alike_by_both_frontends) {
    using dicxx::constructor;
    using dicxx::key_of;
    CHECK_EQ(constructor<plain::ByReference>().provider().to_string(),
             "plain::ByReference(plain::Config, plain::Logger) -> plain::ByReference");
    CHECK_EQ(constructor<plain::ByPointer>().provider().to_string(),
             "plain::ByPointer(plain::Config, plain::Logger) -> plain::ByPointer");
    CHECK_EQ(constructor<plain::ByValue>().provider().to_string(),
             "plain::ByValue(plain::Config, std::optional<int>) -> plain::ByValue");
    CHECK_EQ(constructor<plain::ByHandle>().provider().to_string(), "plain::ByHandle(plain::Config*) -> plain::ByHandle");
    CHECK(constructor<plain::ByHandle>().provider().params().front().key == key_of<plain::Config*>());
    CHECK(constructor<plain::ByPointer>().provider().params().front().key == key_of<plain::Config>());
    CHECK_EQ(constructor<plain::Wiring>().provider().to_string(),
             "plain::Wiring(plain::Config, plain::Logger, int) -> plain::Wiring");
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
