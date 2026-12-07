// When a subcontext may be run, and what a run sees. The three cases were found by an independent
// review of the code that owns components; each failed before it was corrected.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <atomic>
#include <expected>
#include <stdexcept>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;

// --- a run while the application is still being produced, on another thread ---

struct Config {
    int base = 100;
};
struct Request {
    int id = 0;
};
struct Handler {
    Handler(const Config& c, const Request& r) : config(&c), request(&r) {}
    int serve() const { return config->base + request->id; }
    const Config* config;
    const Request* request;
};

struct Counts {
    std::atomic<int> served = 0;
    std::atomic<int> refused = 0;
};

// Server handles requests on a thread of its own from the moment it exists, as a server does.
struct Server {
    Server(Subcontext<Handler>& handlers, Counts& counts)
        : worker([&handlers, &counts, this](std::stop_token stop) {
              started = true;
              int id = 0;
              while (!stop.stop_requested()) {
                  Request request{++id};
                  auto ran = handlers.run([](Handler& h) { return h.serve(); }, local(request));
                  if (ran.has_value() && *ran == 100 + id) {
                      ++counts.served;
                  } else {
                      ++counts.refused;
                  }
              }
          }) {
        // the server is up before its constructor returns
        while (!started) {
            std::this_thread::yield();
        }
    }
    std::atomic<bool> started = false;
    std::jthread worker;
};

// Late is made after the server, like everything that depends on it.
struct Late {
    explicit Late(Server&) {}
};

// The same with a subcontext inside the subcontext: a batch handles its requests one by one.
struct Batch {
    explicit Batch(Subcontext<Handler>& handlers) : handlers(&handlers) {}
    int serve(int id) const {
        Request request{id};
        auto ran = handlers->run([](Handler& h) { return h.serve(); }, local(request));
        return ran.has_value() ? *ran : -1;
    }
    Subcontext<Handler>* handlers;
};
struct BatchServer {
    BatchServer(Subcontext<Batch>& batches, Counts& counts)
        : worker([&batches, &counts, this](std::stop_token stop) {
              started = true;
              int id = 0;
              while (!stop.stop_requested()) {
                  ++id;
                  auto ran = batches.run([id](Batch& batch) { return batch.serve(id); });
                  if (ran.has_value() && *ran == 100 + id) {
                      ++counts.served;
                  } else {
                      ++counts.refused;
                  }
              }
          }) {
        while (!started) {
            std::this_thread::yield();
        }
    }
    std::atomic<bool> started = false;
    std::jthread worker;
};
struct LateBatch {
    explicit LateBatch(BatchServer&) {}
};

// --- a run from the destructor of a component ---

struct Journal {
    std::vector<std::string> lines;
};
struct Job {
    explicit Job(const Config& c) : base(c.base) {}
    int base;
};
// Drainer uses the subcontext it depends on once more when it ends.
struct Drainer {
    Drainer(Subcontext<Job>& jobs, Journal& journal) : jobs(&jobs), journal(&journal) {}
    ~Drainer() {
        auto ran = jobs->run([](Job& job) { return job.base; });
        journal->lines.push_back(ran.has_value() ? "drained " + std::to_string(*ran) : "refused: " + ran.error().to_string());
    }
    Subcontext<Job>* jobs;
    Journal* journal;
};

// --- what an extractor makes is for the function of the run only ---

struct Visitor;
struct Session {
    std::string who;
    Subcontext<Visitor>* visitors = nullptr;
    // what a Visitor received while the run of the outer subcontext was being provisioned
    std::string early = {};
};
struct Visitor {
    explicit Visitor(const Session& s) : session(&s) {}
    const Session* session;
};
// Early runs the inner subcontext while the run of the outer one is still being provisioned.
struct Early {
    explicit Early(Subcontext<Visitor>& visitors) {
        auto ran = visitors.run([](Visitor& v) { return v.session->who; });
        seen = ran.has_value() ? *ran : "error: " + ran.error().to_string();
    }
    std::string seen;
};

}  // namespace

TEST(a_subcontext_is_run_from_another_thread_while_the_application_is_produced) {
    Counts counts;
    Module app = module(make<Config>().from_value(Config{}), make<Counts>().from_reference(counts),
                        make_subcontext<Handler>(module(make<Handler>())).local<Request>(), make<Server>(), make<Late>());
    std::vector<Key> wanted = roots<Late>();
    // further components of the application, made after the server and while it serves
    for (int i = 0; i < 300; ++i) {
        const std::string name = "late" + std::to_string(i);
        app = module(app, make<int>().named(name).from(functoid([i] { return i; }).add_dependency<Late>()));
        wanted.push_back(key_of<int>(name));
    }
    const auto planned = plan(app, Activation{}, wanted);
    REQUIRE(planned.has_value());
    auto produced = Injector().produce(*planned);
    REQUIRE(produced.has_value());
    // some requests after the application is complete as well
    const int before = counts.served;
    while (counts.served < before + 50 && counts.refused == 0) {
        std::this_thread::yield();
    }
    // the application stops its server before it closes the locator
    produced->get<Server>().worker.request_stop();
    produced->get<Server>().worker.join();
    CHECK(produced->close().empty());
    CHECK_EQ(counts.refused.load(), 0);
    CHECK(counts.served.load() >= 50);
}

TEST(a_nested_subcontext_is_run_from_another_thread_while_the_application_is_produced) {
    Counts counts;
    const Module requests = module(make<Handler>());
    const Module batches = module(make<Batch>(), make_subcontext<Handler>(requests).local<Request>());
    Module app = module(make<Config>().from_value(Config{}), make<Counts>().from_reference(counts),
                        make_subcontext<Batch>(batches), make<BatchServer>(), make<LateBatch>());
    std::vector<Key> wanted = roots<LateBatch>();
    for (int i = 0; i < 300; ++i) {
        const std::string name = "late" + std::to_string(i);
        app = module(app, make<int>().named(name).from(functoid([i] { return i; }).add_dependency<LateBatch>()));
        wanted.push_back(key_of<int>(name));
    }
    const auto planned = plan(app, Activation{}, wanted);
    REQUIRE(planned.has_value());
    auto produced = Injector().produce(*planned);
    REQUIRE(produced.has_value());
    const int before = counts.served;
    while (counts.served < before + 50 && counts.refused == 0) {
        std::this_thread::yield();
    }
    produced->get<BatchServer>().worker.request_stop();
    produced->get<BatchServer>().worker.join();
    CHECK(produced->close().empty());
    CHECK_EQ(counts.refused.load(), 0);
    CHECK(counts.served.load() >= 50);
}

TEST(a_component_runs_the_subcontext_it_depends_on_in_its_destructor) {
    Journal journal;
    const Module app = module(make<Journal>().from_reference(journal), make<Config>().from_value(Config{7}),
                              make_subcontext<Job>(module(make<Job>())), make<Drainer>());
    {
        auto locator = Injector().produce(plan(app, Activation{}, roots<Drainer>()).value());
        REQUIRE(locator.has_value());
        CHECK(journal.lines.empty());
    }
    REQUIRE_EQ(journal.lines.size(), std::size_t{1});
    CHECK_EQ(journal.lines[0], "drained 7");
}

TEST(a_run_after_the_subcontext_ended_is_refused) {
    const Module app = module(make<Config>().from_value(Config{7}), make_subcontext<Job>(module(make<Job>())));
    auto locator = Injector().produce(plan(app, Activation{}, roots<Subcontext<Job>>()).value());
    REQUIRE(locator.has_value());
    Subcontext<Job>& jobs = locator->get<Subcontext<Job>>();
    CHECK(jobs.run([](Job& job) { return job.base; }).has_value());
    CHECK(locator->close().empty());
    const auto late = jobs.run([](Job& job) { return job.base; });
    REQUIRE(!late.has_value());
    CHECK_EQ(late.error().to_string(), "the parent locator is closed");
}

TEST(what_an_extractor_makes_is_not_the_component_of_the_key) {
    const Module requests = module(make<Visitor>());
    // the module of the outer subcontext binds Session, and the extractor makes another one
    {
        const Module sessions = module(make<Session>().from_value(Session{"the Session bound by the module"}),
                                       make_subcontext<Visitor>(requests), make<Early>());
        const Module app = module(make_subcontext<Session>(sessions).extract_with(
            [](const Session& bound, Subcontext<Visitor>& visitors, Early& early) {
                return Session{"the Session made by extract_with from '" + bound.who + "'", &visitors, early.seen};
            }));
        auto produced = Injector().produce(plan(app, Activation{}, roots<Subcontext<Session>>()).value());
        REQUIRE(produced.has_value());
        std::string early;
        std::string received;
        auto ran = produced->get<Subcontext<Session>>().run([&](Session& session) {
            received = session.who;
            early = session.early;
            auto inner = session.visitors->run([](Visitor& v) { return v.session->who; });
            return inner.has_value() ? *inner : "error: " + inner.error().to_string();
        });
        REQUIRE(ran.has_value());
        // the function of the run receives what the extractor made
        CHECK_EQ(received, "the Session made by extract_with from 'the Session bound by the module'");
        // a Visitor receives the Session that the module binds, whenever it is made
        CHECK_EQ(early, "the Session bound by the module");
        CHECK_EQ(*ran, "the Session bound by the module");
    }
    // the module of the outer subcontext does not bind Session; the application does
    {
        const Module sessions = module(make_subcontext<Visitor>(requests));
        const Module app = module(make<Session>().from_value(Session{"the Session of the application"}),
                                  make_subcontext<Session>(sessions).extract_with([](Subcontext<Visitor>& visitors) {
                                      return Session{"the Session made by extract_with", &visitors};
                                  }));
        auto produced = Injector().produce(plan(app, Activation{}, roots<Subcontext<Session>>()).value());
        REQUIRE(produced.has_value());
        auto ran = produced->get<Subcontext<Session>>().run([](Session& session) {
            auto inner = session.visitors->run([](Visitor& v) { return v.session->who; });
            return inner.has_value() ? *inner : "error: " + inner.error().to_string();
        });
        REQUIRE(ran.has_value());
        CHECK_EQ(*ran, "the Session of the application");
    }
}

namespace {

struct Tray {
    int cups = 0;
};
struct Kitchen {
    explicit Kitchen(Journal& journal) : journal(&journal) { journal.lines.push_back("+kitchen"); }
    ~Kitchen() { journal->lines.push_back("-kitchen"); }
    Journal* journal;
};
// a component of a run whose end throws
struct Leaky {
    Leaky() = default;
    ~Leaky() noexcept(false) { throw std::runtime_error("the tap drips"); }
};

}  // namespace

// What a list of deliberate defects showed untested about extractors.
TEST(an_extractor_that_throws_fails_the_run_and_nothing_is_left) {
    Journal journal;
    const Module app = module(make<Journal>().from_reference(journal),
                              make_subcontext<Tray>(module(make<Kitchen>())).extract_with([](Kitchen&) -> Tray {
                                  throw std::runtime_error("no cups");
                              }));
    auto locator = Injector().produce(plan(app, Activation{}, roots<Subcontext<Tray>>()).value());
    REQUIRE(locator.has_value());
    bool called = false;
    const auto ran = locator->get<Subcontext<Tray>>().run([&called](Tray&) { called = true; });
    REQUIRE(!ran.has_value());
    CHECK(!called);
    CHECK(ran.error().to_string().find("no cups") != std::string::npos);
    // what the run had made is gone
    CHECK_EQ(journal.lines.size(), std::size_t{2});
    CHECK_EQ(journal.lines.back(), "-kitchen");
}

// What an extractor threw is kept in the failure, as it is for every provider: the caller of the
// run can throw it again, and so tell one kind of failure from another.
TEST(what_an_extractor_threw_can_be_thrown_again) {
    const Module app =
        module(make_subcontext<Tray>(module()).extract_with([]() -> Tray { throw std::out_of_range("no cups"); }));
    auto locator = Injector().produce(plan(app, Activation{}, roots<Subcontext<Tray>>()).value());
    REQUIRE(locator.has_value());
    const auto ran = locator->get<Subcontext<Tray>>().run([](Tray&) {});
    REQUIRE(!ran.has_value());
    const ProvisioningError* failed = std::get_if<ProvisioningError>(&ran.error().cause);
    REQUIRE(failed != nullptr);
    CHECK(failed->key == key_of<Tray>());
    CHECK_EQ(failed->cause.message, "no cups");
    REQUIRE(failed->cause.exception != nullptr);
    bool thrown_again = false;
    try {
        std::rethrow_exception(failed->cause.exception);
    } catch (const std::out_of_range& thrown) {
        thrown_again = std::string(thrown.what()) == "no cups";
    } catch (...) {
    }
    CHECK(thrown_again);
}

TEST(a_failed_extractor_comes_back_with_what_the_releases_threw) {
    const Module app = module(
        make_subcontext<Tray>(module(make<Leaky>())).extract_with([](Leaky&) -> std::expected<Tray, std::string> {
            return std::unexpected("no cups");
        }));
    auto locator = Injector().produce(plan(app, Activation{}, roots<Subcontext<Tray>>()).value());
    REQUIRE(locator.has_value());
    const auto ran = locator->get<Subcontext<Tray>>().run([](Tray&) {});
    REQUIRE(!ran.has_value());
    const ProvisioningError* failed = std::get_if<ProvisioningError>(&ran.error().cause);
    REQUIRE(failed != nullptr);
    CHECK_EQ(failed->cause.message, "no cups");
    REQUIRE_EQ(failed->cleanup.size(), std::size_t{1});
    CHECK(failed->cleanup[0].key == key_of<Leaky>());
    CHECK_EQ(failed->cleanup[0].message, "the tap drips");
}

TEST(what_an_extractor_acquired_is_released_under_the_key_of_the_run) {
    const Module app = module(make_subcontext<Tray>(module()).extract_with([] {
        return Resource<Tray>{Tray{3}, [](Tray&) { throw std::runtime_error("the tray falls"); }};
    }));
    auto locator = Injector().produce(plan(app, Activation{}, roots<Subcontext<Tray>>()).value());
    REQUIRE(locator.has_value());
    const auto ran = locator->get<Subcontext<Tray>>().run([](Tray& tray) { return tray.cups; });
    // the function ran, and the release failed afterwards
    REQUIRE(!ran.has_value());
    const auto* releases = std::get_if<std::vector<ReleaseError>>(&ran.error().cause);
    REQUIRE(releases != nullptr);
    REQUIRE_EQ(releases->size(), std::size_t{1});
    CHECK((*releases)[0].key == key_of<Tray>());
    CHECK_EQ((*releases)[0].message, "the tray falls");
}
