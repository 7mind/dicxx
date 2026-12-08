// A static plan joined with a module at run time: for the module it was made from, thaw gives the
// plan that planning gives; a module of any other shape is refused.
//
// The fixtures and the list of one-difference variants come from an independent review of
// static_plan.hpp, which found two shapes that thaw did not tell apart: a binding that stands in
// the module of a subcontext instead of the module around it, and a binding that both contain.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;
using namespace std::string_view_literals;

// An enumerator that is no choice and the names of two components are said by annotations.
// Without static reflection an AxisDeclaration and the member alias dicxx_inject say the same.
enum class Mode { test, prod };
#if DICXX_REFLECTION
enum class Region { eu, us, asia [[=dicxx::no_choice]] };
#else
enum class Region { eu, us, asia };
constexpr auto dicxx_axis(Region) { return dicxx::AxisDeclaration<Region>().no_choice(Region::asia); }
#endif

struct Config {
    int port = 80;
};
struct Logger {
    std::string prefix = "log";
};
struct Repository {
    virtual ~Repository() = default;
    virtual std::string name() const = 0;
};
struct Postgres : Repository {
#if DICXX_REFLECTION
    explicit Postgres([[=dicxx::named("dsn")]] const std::string& dsn) : dsn(dsn) {}
#else
    using dicxx_inject = void(dicxx::NamedParameter<const std::string&, "dsn">);
    explicit Postgres(const std::string& dsn) : dsn(dsn) {}
#endif
    std::string dsn;
    std::string name() const override { return "postgres:" + dsn; }
};
struct Memory : Repository {
    std::string name() const override { return "memory"; }
};
struct Check {
    virtual ~Check() = default;
    virtual std::string name() const = 0;
};
struct RepoCheck : Check {
    explicit RepoCheck(Repository& r) : repo(&r) {}
    Repository* repo;
    std::string name() const override { return "check:" + repo->name(); }
};
struct DiskCheck : Check {
    std::string name() const override { return "disk"; }
};
struct Letter {
    Letter(Logger& log, std::string to) : text(log.prefix + ">" + to) {}
    std::string text;
};
using LetterWriter = std::function<Letter(std::string)>;
struct Request {
    std::string path;
};
struct Step2 {
    Step2(const Request& request, Repository& repo, const LetterWriter& write)
        : text(write(request.path).text + "@" + repo.name()) {}
    std::string text;
};
struct Inner {
    explicit Inner(Step2& s) : text("inner(" + s.text + ")") {}
    std::string text;
};
struct Handler {
    Handler(const Request& request, Subcontext<Inner>& inner, const Set<Check>& checks) {
        text = request.path + ":" + inner.run([](Inner& i) { return i.text; }).value();
        for (const Check& c : checks) {
            text += "," + c.name();
        }
    }
    std::string text;
};
struct Summary {
    std::string text;
};
struct Server {
#if DICXX_REFLECTION
    Server(Subcontext<Summary>& handlers, [[=dicxx::named("alias")]] Repository& repo) : handlers(&handlers), repo(&repo) {}
#else
    using dicxx_inject = void(Subcontext<Summary>&, dicxx::NamedParameter<Repository&, "alias">);
    Server(Subcontext<Summary>& handlers, Repository& repo) : handlers(&handlers), repo(&repo) {}
#endif
    Subcontext<Summary>* handlers;
    Repository* repo;
};

inline Logger default_logger() { return Logger{}; }

// variant 0 is the module; every other variant differs from it in one thing, at the same positions
constexpr Module app(int variant = 0) {
    const auto step2 = make<Step2>();
    const auto inner = make<Inner>();
    const Module innermost = variant == 9 ? module(step2, inner) : module(inner, step2);
    const auto handler = make<Handler>();
    const Module requests = module(handler, make_subcontext<Inner>(innermost));
    const auto subcontext = make_subcontext<Summary>(requests);
    const auto with_locals = variant == 7 ? subcontext.local<Request>().local<Config>() : subcontext.local<Request>();
    const auto summarised = variant == 8 ? with_locals.extract_with([](Handler& h, const Config&) { return Summary{h.text}; })
                                         : with_locals.extract_with([](Handler& h) { return Summary{h.text}; });
    const auto postgres = make<Postgres>();
    const auto memory = make<Memory>();
    // variant 10: the same key and the same parameters, another type of what is produced
    const auto config = variant == 10 ? make<Config>().from([] { return std::make_unique<Config>(8080); })
                                      : make<Config>().from([] { return Config{8080}; });
    return module(
        variant == 1 ? module(memory, postgres) : module(postgres, memory), config,
        make<Repository>().tagged(variant == 2 ? Mode::test : Mode::prod).use<Postgres>(),
        make<Repository>().tagged(variant == 2 ? Mode::prod : Mode::test).use<Memory>(),
        make<Repository>().named(variant == 3 ? "other" : "alias").use<Repository>(),
        make<std::string>().named("dsn").tagged(Region::eu).from_value("eu-db"),
        make<std::string>().named(variant == 4 ? "dsn2" : "dsn").tagged(Region::us).from_value("us-db"),
        // variant 11: a function that is null, which is a defect of the definition at run time
        make<Logger>().from(variant == 11 ? static_cast<Logger (*)()>(nullptr) : &default_logger),
        variant == 5 ? modify<Logger>().by([](Logger& log) { log.prefix += ":80"; })
                     : modify<Logger>().by([](Logger& log, const Config& c) { log.prefix += ":" + std::to_string(c.port); }),
        many<Check>().add<RepoCheck>().add<DiskCheck>().tagged(variant == 6 ? Mode::test : Mode::prod),
        make<LetterWriter>().from(factory_of<Letter(std::string), Letter>()), summarised, make<Server>());
}
constexpr int variants = 12;
template <int V> constexpr Module variant() { return app(V); }

constexpr StaticPlan prod_eu = plan_static(app(), {Mode::prod, Region::eu}, roots<Server>());
static_assert(prod_eu.ok(), prod_eu.message());
constexpr StaticPlan test_any = plan_static(app(), {Mode::test}, roots<Server, Config, Set<Check>>());
static_assert(test_any.ok(), test_any.message());
constexpr StaticPlan prod_us_repo = plan_static(app(), {Region::us, Mode::prod}, {key_of<Repository>("alias"), key_of<LetterWriter>()});
static_assert(prod_us_repo.ok(), prod_us_repo.message());
// production without a region: two bindings of the dsn are left, and neither wins
constexpr StaticPlan prod_open = plan_static(app(), {Mode::prod}, roots<Server>());
static_assert(!prod_open.ok());

bool same_steps(const Plan& a, const Plan& b) {
    if (a.steps().size() != b.steps().size() || a.roots() != b.roots() || a.activation() != b.activation()) {
        return false;
    }
    for (std::size_t i = 0; i < a.steps().size(); ++i) {
        const Step& x = a.steps()[i];
        const Step& y = b.steps()[i];
        if (x.key != y.key || x.kind != y.kind || x.binding != y.binding || x.modifications != y.modifications ||
            x.elements != y.elements || x.dependencies != y.dependencies || x.subplan.has_value() != y.subplan.has_value()) {
            return false;
        }
        if (x.subplan.has_value() && !same_steps(*x.subplan, *y.subplan)) {
            return false;
        }
    }
    return true;
}


// --- where a binding stands ---

struct Session {
    static inline int made = 0;
    Session() : id(++made) {}
    int id;
};
struct SessionHandler {
    explicit SessionHandler(Session& session) : session(&session) {}
    Session* session;
};
struct SessionServer {
    explicit SessionServer(Subcontext<SessionHandler>& handlers) : handlers(&handlers) {}
    Subcontext<SessionHandler>* handlers;
};

// one function, two modules: a session for every request, or one session for the application
constexpr Module sessions(bool session_per_request) {
    const auto session = make<Session>();
    const auto handler = make<SessionHandler>();
    return module(make_subcontext<SessionHandler>(session_per_request ? module(handler, session) : module(handler)),
                  session_per_request ? module() : module(session), make<SessionServer>());
}
constexpr Module one_session() { return sessions(false); }
constexpr Module session_per_request() { return sessions(true); }
constexpr StaticPlan one_session_plan = plan_static(one_session, {}, roots<SessionServer>());
static_assert(one_session_plan.ok(), one_session_plan.message());

struct Counter {
    int id = 0;
};
struct Job {
    explicit Job(Counter& counter) : counter(&counter) {}
    Counter* counter;
};
struct Runner {
    Runner(Subcontext<Job>& jobs, Counter& counter) : jobs(&jobs), counter(&counter) {}
    Subcontext<Job>* jobs;
    Counter* counter;
};

// the definition of the counter is in the module, and in the second module also in the module of
// the subcontext
constexpr Module counters(bool own_counter_per_job) {
    const auto counter = make<Counter>().from([] { return Counter{}; });
    const auto job = make<Job>();
    return module(counter, make_subcontext<Job>(own_counter_per_job ? module(counter, job) : module(job)), make<Runner>());
}
constexpr Module shared_counter() { return counters(false); }
constexpr Module counter_per_job() { return counters(true); }
constexpr StaticPlan counter_per_job_plan = plan_static(counter_per_job, {}, roots<Runner>());
static_assert(counter_per_job_plan.ok(), counter_per_job_plan.message());

// --- what a provider takes and what it produces ---

struct Width {
    int value = 3;
};
struct Height {
    int value = 4;
};
struct Area {
    int value = 0;
};

// One place in the file for the binding of the area, whatever provides it: two modules that this
// function builds differ in the signature of one provider and in nothing else.
template <class Provide> constexpr Module measured(Provide provide) {
    return module(make<Width>().from_value(Width{}), make<Height>().from_value(Height{}), make<Area>().from(provide));
}
constexpr Module area_of_width() {
    return measured([](const Width& w) { return Area{w.value * w.value}; });
}
// as many parameters, of another component
constexpr Module area_of_height() {
    return measured([](const Height& h) { return Area{h.value * h.value}; });
}
// the same parameters, and the area comes in another form
constexpr Module area_by_pointer() {
    return measured([](const Width& w) { return std::make_unique<Area>(w.value * w.value); });
}
constexpr StaticPlan area_of_width_plan = plan_static(area_of_width, {}, roots<Area>());
static_assert(area_of_width_plan.ok(), area_of_width_plan.message());

// --- a name with a NUL in it ---

struct Port {
    int value;
};
struct Listener {
    explicit Listener(const Port& p) : port(p.value) {}
    int port;
};
constexpr Module odd_name() {
    return module(make<Port>().named("a\0b"sv).from_value(Port{1}), make<Listener>().annotate_arg(0, "a\0b"sv));
}
constexpr StaticPlan odd_name_plan = plan_static(odd_name, {}, roots<Listener>());
static_assert(odd_name_plan.ok(), odd_name_plan.message());

}  // namespace

TEST(the_thawed_plan_is_the_plan_of_planning) {
    const Module module = app();
    struct Case {
        const char* name;
        const StaticPlan* frozen;
        Activation activation;
        std::vector<Key> roots;
    };
    const Case cases[] = {{"prod, eu", &prod_eu, {Mode::prod, Region::eu}, roots<Server>()},
                          {"test", &test_any, {Mode::test}, roots<Server, Config, Set<Check>>()},
                          {"us, prod", &prod_us_repo, {Region::us, Mode::prod}, {key_of<Repository>("alias"), key_of<LetterWriter>()}}};
    for (const Case& c : cases) {
        const auto thawed = c.frozen->thaw(module);
        const auto planned = plan(module, c.activation, c.roots);
        REQUIRE(thawed.has_value());
        REQUIRE(planned.has_value());
        CHECK(same_steps(*thawed, *planned));
        CHECK_EQ(thawed->to_string(), planned->to_string());
        // the compiler makes the plan, not its text
        CHECK(c.frozen->message().empty());
        CHECK_EQ(thawed->dot(), planned->dot());
        auto locator = Injector().produce(*thawed);
        REQUIRE(locator.has_value());
        if (Server* server = locator->find<Server>()) {
            Request request{"/orders"};
            auto served = server->handlers->run([](Summary& s) { return s.text; }, local(request));
            REQUIRE(served.has_value());
            CHECK(served->starts_with("/orders:inner(log:8080>/orders@"));
        }
    }
    // a plan that cannot be made fails in the words of planning
    const auto planned = plan(module, {Mode::prod}, roots<Server>());
    REQUIRE(!planned.has_value());
    CHECK_EQ(planned.error().to_string(), std::string(prod_open.message()));
}

TEST(a_module_that_differs_in_one_thing_is_refused) {
    const Module others[] = {variant<1>(), variant<2>(), variant<3>(), variant<4>(), variant<5>(), variant<6>(),
                             variant<7>(), variant<8>(), variant<9>(), variant<10>(), variant<11>()};
    const char* what[] = {"two bindings in the other order",
                          "conditions exchanged",
                          "another name of a key",
                          "another name of a key that has a condition",
                          "a modification with other parameters",
                          "an element with another condition",
                          "another local key of the subcontext",
                          "an extractor with other parameters",
                          "the module of the inner subcontext in another order",
                          "another type of what a provider produces",
                          "a function that is null"};
    for (int v = 0; v < variants - 1; ++v) {
        const auto thawed = prod_eu.thaw(others[v]);
        // the name of the variant is in the failure
        CHECK_EQ(thawed.has_value() ? std::string(what[v]) + ": not refused" : std::string(), "");
    }
    // the control: the module itself, built again
    CHECK(prod_eu.thaw(app()).has_value());
}

TEST(a_binding_in_another_scope_is_another_module) {
    // one session for the application against one for every request
    const auto moved = one_session_plan.thaw(session_per_request());
    CHECK(!moved.has_value());
    CHECK(one_session_plan.thaw(one_session()).has_value());
    // a definition that the module of the subcontext contains as well
    const auto doubled = counter_per_job_plan.thaw(shared_counter());
    CHECK(!doubled.has_value());
    const auto own = counter_per_job_plan.thaw(counter_per_job());
    REQUIRE(own.has_value());
    CHECK_EQ(own->to_string(), plan(counter_per_job(), {}, roots<Runner>()).value().to_string());
}

// The signature of a provider belongs to the shape by itself, apart from the place of the binding
// in its file. A module whose binding at the same place takes another component, or produces its
// component in another form, is another module: the plan was not made for it.
TEST(a_provider_of_another_signature_at_the_same_place_is_another_module) {
    const auto planned = plan(area_of_width(), {}, roots<Area>());
    const auto thawed = area_of_width_plan.thaw(area_of_width());
    REQUIRE(planned.has_value());
    REQUIRE(thawed.has_value());
    CHECK_EQ(thawed->to_string(), planned->to_string());
    // the plan makes the width before the area, and this module needs the height
    CHECK(!area_of_width_plan.thaw(area_of_height()).has_value());
    CHECK(!area_of_width_plan.thaw(area_by_pointer()).has_value());
}

TEST(a_name_keeps_all_its_characters) {
    const Module module = odd_name();
    const auto planned = plan(module, {}, roots<Listener>());
    const auto thawed = odd_name_plan.thaw(module);
    REQUIRE(planned.has_value());
    REQUIRE(thawed.has_value());
    CHECK_EQ(thawed->steps()[0].key.name.size(), std::size_t{3});
    CHECK(thawed->steps()[0].key == planned->steps()[0].key);
    const auto produced = Injector().produce(*thawed);
    CHECK_EQ(produced.has_value() ? std::string() : produced.error().to_string(), "");
}

namespace alike {

// Two types that print alike and are declared at one place: every use of the template makes a new
// closure type.
template <class T, class Unique = decltype([] {})> struct Strong {
    T value;
};
using Host = Strong<std::string>;
using DataDir = Strong<std::string>;

template <class Text> struct Greeting {
    explicit Greeting(const Text& text) : text(text.value) {}
    std::string text;
};

template <class Text> constexpr Module app() {
    return module(make<Text>().from([] { return Text{"a text"}; }), make<Greeting<Text>>());
}
constexpr Module of_host() { return app<Host>(); }
constexpr Module of_data_dir() { return app<DataDir>(); }

constexpr StaticPlan host_plan = plan_static(of_host, {}, roots<Greeting<Host>>());
static_assert(host_plan.ok(), host_plan.message());

// one place of definition, two definitions of one key, of which the subcontext's module has one
struct Limit {
    int value;
};
struct Job {
    explicit Job(const Limit& limit) : limit(limit.value) {}
    int limit;
};
struct Runner {
    explicit Runner(Subcontext<Job>& jobs) : jobs(&jobs) {}
    Subcontext<Job>* jobs;
};

constexpr Module limits(bool high_inside) {
    const auto limit = [](int value) { return make<Limit>().from_value(Limit{value}); };
    const auto low = limit(1);
    const auto high = limit(100);
    const auto job = make<Job>();
    return module(low, high, make_subcontext<Job>(high_inside ? module(high, job) : module(low, job)), make<Runner>());
}
constexpr Module with_low() { return limits(false); }
constexpr Module with_high() { return limits(true); }

constexpr StaticPlan low_plan = plan_static(with_low, {}, roots<Runner>());
static_assert(low_plan.ok(), low_plan.message());

int limit_of(const Plan& plan) {
    auto locator = Injector().produce(plan);
    return locator.has_value() ? locator->get<Runner>().jobs->run([](Job& job) { return job.limit; }).value_or(-1) : -2;
}

}  // namespace alike

// Found by review: the shape of a module was made of hashes of printed names, so the plan of a
// module of one type was joined with the module of another type that prints alike, and the
// locator held a DataDir under the key Host.
TEST(types_that_print_alike_are_different_modules) {
    CHECK_EQ(key_of<alike::Host>().to_string(), key_of<alike::DataDir>().to_string());
    CHECK(alike::host_plan.thaw(alike::of_host()).has_value());
    CHECK(!alike::host_plan.thaw(alike::of_data_dir()).has_value());
}

// Found by review: which of two definitions that look alike stands in the module of a subcontext
// was not part of what is compared, and the joined plan ran jobs with the other limit.
TEST(which_definition_stands_where_is_part_of_the_shape) {
    const Module same = alike::with_low();
    const auto own = alike::low_plan.thaw(same);
    REQUIRE(own.has_value());
    CHECK_EQ(alike::limit_of(*own), 1);
    CHECK_EQ(alike::limit_of(plan(same, {}, roots<alike::Runner>()).value()), 1);

    const Module other = alike::with_high();
    CHECK_EQ(alike::limit_of(plan(other, {}, roots<alike::Runner>()).value()), 100);
    const auto joined = alike::low_plan.thaw(other);
    // refused; were it joined, it would have to run jobs with the limit that planning gives
    CHECK(!joined.has_value());
    if (joined.has_value()) {
        CHECK_EQ(alike::limit_of(*joined), 100);
    }
}

namespace elsewhere {

struct Port {
    int value;
};
struct Listener {
    explicit Listener(const Port& port) : port(port.value) {}
    int port;
};

// two functions, written at two places, that build modules of one shape
constexpr Module first() { return module(make<Port>().from_value(Port{80}), make<Listener>()); }
constexpr Module second() {
    const auto listener = make<Listener>();
    const auto port = make<Port>().from_value(Port{8080});
    return module(port, listener);
}

constexpr StaticPlan first_plan = plan_static(first, {}, roots<Listener>());
static_assert(first_plan.ok(), first_plan.message());

}  // namespace elsewhere

// Where a definition stands in its file is no part of the shape: planning does not read it. The
// plan is the plan of any module with these bindings, and what the providers do is the module's.
TEST(a_module_of_the_same_shape_from_other_source_code_is_joined) {
    const Module other = elsewhere::second();
    const auto thawed = elsewhere::first_plan.thaw(other);
    REQUIRE(thawed.has_value());
    const auto planned = plan(other, {}, roots<elsewhere::Listener>());
    REQUIRE(planned.has_value());
    CHECK_EQ(thawed->to_string(), planned->to_string());
    auto locator = Injector().produce(*thawed);
    REQUIRE(locator.has_value());
    CHECK_EQ(locator->get<elsewhere::Listener>().port, 8080);
}
