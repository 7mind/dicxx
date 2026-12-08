// What the tests of the role launcher share: roles that record what they do, and the helpers that
// declare them and launch an application.
//
// After the fixtures of roles/roles_test.go of Gore (github.com/7mind/gore, MIT licence, Copyright
// (c) 2026 Septimal Mind) at revision 742f5dd.
#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <expected>
#include <functional>
#include <future>
#include <initializer_list>
#include <mutex>
#include <sstream>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/roles/roles.hpp"

#include "support/testing.hpp"

namespace fixtures {

using namespace dicxx;

// The axes of the test applications. They have their names from annotations; without static
// reflection, where an annotation cannot be written, from an AxisDeclaration.
#if DICXX_REFLECTION
enum class [[=dicxx::named("repo")]] Repo { prod, dummy };
enum class [[=dicxx::named("world")]] World { real, mock };
#else
enum class Repo { prod, dummy };
enum class World { real, mock };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }
constexpr auto dicxx_axis(World) { return dicxx::AxisDeclaration<World>().named("world"); }
#endif

// patience bounds every wait of the tests. Nothing sleeps for it: a test waits for what the
// application does and gives up after this long.
inline constexpr std::chrono::seconds patience{20};

// Journal records what the roles and the resources of a test do, in order.
class Journal {
  public:
    void add(std::string event) {
        const std::lock_guard lock(mutex_);
        events_.push_back(std::move(event));
    }

    std::vector<std::string> list() const {
        const std::lock_guard lock(mutex_);
        return events_;
    }

    void clear() {
        const std::lock_guard lock(mutex_);
        events_.clear();
    }

  private:
    mutable std::mutex mutex_;
    std::vector<std::string> events_;
};

inline std::string joined(const std::vector<std::string>& parts, std::string_view separator) {
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        out += (i == 0 ? std::string() : std::string(separator)) + parts[i];
    }
    return out;
}

// want_events compares the journal with what a test expects, event by event.
inline void want_events(const Journal& journal, const std::vector<std::string>& want,
                        std::source_location where = std::source_location::current()) {
    ::testing::check_eq(joined(journal.list(), " | "), joined(want, " | "), "the events of the journal", where);
}

inline bool contains(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

// describe renders arguments compactly: free arguments, then values, then flags.
inline std::string describe(const cli::EntrypointArgs& args) {
    std::vector<std::string> parts = args.free_args;
    for (const cli::RawValue& value : args.values) {
        parts.push_back(value.name + "=" + value.value);
    }
    for (const cli::RawFlag& flag : args.flags) {
        parts.push_back("-" + flag.name);
    }
    return joined(parts, ",");
}

// The options that the roles of the tests accept.
constexpr cli::ArgDef port_option() { return cli::arg("port", "p", "the port", "<n>"); }
constexpr cli::ArgDef force_option() { return cli::flag("force", "f", "do it anyway"); }
constexpr cli::ParserDef role_options() { return cli::options(port_option(), force_option()); }

inline roles::Descriptor descriptor(const std::string& id) {
    return roles::Descriptor{.id = id, .doc = "the role " + id, .options = role_options(), .free_args = true};
}

using Outcome = std::expected<void, std::string>;

// Task is a task that records that it ran, and with which arguments.
struct Task {
    std::string id;
    Journal* journal = nullptr;
    // run, if set, is what the task does after it recorded its start.
    std::function<Outcome(const cli::EntrypointArgs&)> run = {};

    Outcome start(const cli::EntrypointArgs& args) {
        journal->add("task " + id + "(" + describe(args) + ")");
        return run ? run(args) : Outcome();
    }
};

// Service is a service that records its start and its stop.
struct Service {
    std::string id;
    Journal* journal = nullptr;
    // on_start and on_stop, if set, run after the event was recorded.
    std::function<Outcome()> on_start = {};
    std::function<Outcome()> on_stop = {};

    std::expected<roles::Stop, std::string> start(const cli::EntrypointArgs& args) {
        journal->add("start " + id + "(" + describe(args) + ")");
        if (on_start) {
            if (Outcome started = on_start(); !started.has_value()) {
                return std::unexpected(started.error());
            }
        }
        // the service is a component: it lives until after it was stopped
        return roles::Stop([this]() -> Outcome {
            journal->add("stop " + id);
            return on_stop ? on_stop() : Outcome();
        });
    }
};

// NothingToStop is a service that returns nothing to stop it with.
struct NothingToStop {
    Journal* journal = nullptr;

    roles::Stop start(const cli::EntrypointArgs&) {
        journal->add("start n");
        return {};
    }
};

static_assert(roles::task_type<Task> && !roles::service_type<Task>);
static_assert(roles::service_type<Service> && !roles::task_type<Service>);
static_assert(roles::service_type<NothingToStop>);

// Part is a piece of a test application: bindings, roles, or both.
struct Part {
    Module module;
    roles::Roles roles;
};

inline Key str(std::string_view name) { return key_of<std::string>(name); }

// task_role declares a task under the key Task@id that depends on the given keys. The role is
// declared here: that is its position.
inline Part task_role(Journal& journal, const std::string& id, const std::vector<Key>& needs = {}) {
    auto made = functoid([id, events = &journal] { return Task{id, events}; }).add_dependencies(needs);
    return Part{module(make<Task>().named(id).from(made)), roles::task<Task>(descriptor(id)).named(id)};
}

inline Part service_role(Journal& journal, const std::string& id, const std::vector<Key>& needs = {}) {
    auto made = functoid([id, events = &journal] { return Service{id, events}; }).add_dependencies(needs);
    return Part{module(make<Service>().named(id).from(made)), roles::service<Service>(descriptor(id)).named(id)};
}

// task_of and service_of declare a role for a component that is given as it is, under the key of
// its type with the name of its id.
inline Part task_of(Task task, std::source_location origin = std::source_location::current()) {
    const std::string id = task.id;
    return Part{module(make<Task>().named(id).from_value(std::move(task))),
                roles::task<Task>(descriptor(id), origin).named(id)};
}

inline Part service_of(Service service, std::source_location origin = std::source_location::current()) {
    const std::string id = service.id;
    return Part{module(make<Service>().named(id).from_value(std::move(service))),
                roles::service<Service>(descriptor(id), origin).named(id)};
}

// boom is what a role of the tests says when it fails.
inline const std::string boom = "boom";

// failing_task declares a task that fails.
inline Part failing_task(Journal& journal, const std::string& id,
                         std::source_location origin = std::source_location::current()) {
    const Task task{id, &journal, [](const cli::EntrypointArgs&) -> Outcome { return std::unexpected(boom); }};
    return task_of(task, origin);
}

// resource declares a text component that records when it is acquired and released.
inline Part resource(Journal& journal, const std::string& name, const std::vector<Key>& needs = {}) {
    auto open = functoid([name, events = &journal] {
        events->add("open " + name);
        return Resource<std::string>{name, [name, events](std::string&) { events->add("close " + name); }};
    }).add_dependencies(needs);
    return Part{module(make<std::string>().named(name).from(open)), {}};
}

namespace detail {

inline void add(roles::App& app, const Part& part) {
    app.module = module(app.module, part.module);
    app.roles = roles::Roles(app.roles, part.roles);
}
inline void add(roles::App& app, const roles::Role& role) { app.roles = roles::Roles(app.roles, role); }
inline void add(roles::App& app, const roles::Roles& declared) { app.roles = roles::Roles(app.roles, declared); }
template <definition Definition> void add(roles::App& app, const Definition& defined) {
    app.module = module(app.module, defined);
}

}  // namespace detail

// app_of puts an application together from parts, roles and definitions, in the given order.
template <class... Pieces> roles::App app_of(const Pieces&... pieces) {
    roles::App app{.module = {}, .roles = {}};
    (detail::add(app, pieces), ...);
    return app;
}

// Launched is what a launch left behind.
struct Launched {
    std::string out;
    std::string log;
    std::expected<void, roles::LaunchError> outcome;

    bool ok() const { return outcome.has_value(); }
    std::string error() const { return outcome.has_value() ? std::string() : outcome.error().to_string(); }
};

// run launches the application and stops it as soon as its services have started.
inline Launched run(const roles::App& app, const std::vector<std::string>& args) {
    std::ostringstream out;
    std::ostringstream log;
    auto outcome = app.run(args, std::stop_token(), roles::RunOptions{out, log, false, true});
    return Launched{out.str(), log.str(), std::move(outcome)};
}

// must_run launches an application that is expected to end well.
inline Launched must_run(const roles::App& app, const std::vector<std::string>& args,
                         std::source_location where = std::source_location::current()) {
    Launched launched = run(app, args);
    if (!::testing::check(launched.ok(), "the launch ends well", where)) {
        std::fprintf(stderr, "    error: %s\n    log:\n%s\n", launched.error().c_str(), launched.log.c_str());
        throw ::testing::Abort{};
    }
    return launched;
}

// want_error launches the application and expects a failure whose message has all the given
// parts.
inline Launched want_error(const roles::App& app, const std::vector<std::string>& args,
                           const std::vector<std::string_view>& parts,
                           std::source_location where = std::source_location::current()) {
    Launched launched = run(app, args);
    if (!::testing::check(!launched.ok(), "the launch fails", where)) {
        std::fprintf(stderr, "    log:\n%s\n", launched.log.c_str());
        throw ::testing::Abort{};
    }
    for (std::string_view part : parts) {
        if (!::testing::check(contains(launched.error(), part), "the error has the expected part", where)) {
            std::fprintf(stderr, "    the error lacks \"%.*s\":\n%s\n", static_cast<int>(part.size()), part.data(),
                         launched.error().c_str());
        }
    }
    return launched;
}

// Flag is raised by one thread and awaited by another.
class Flag {
  public:
    void raise() {
        {
            const std::lock_guard lock(mutex_);
            raised_ = true;
        }
        changed_.notify_all();
    }

    // await returns whether the flag was raised within the patience of the tests.
    bool await() {
        std::unique_lock lock(mutex_);
        return changed_.wait_for(lock, patience, [&] { return raised_; });
    }

  private:
    std::mutex mutex_;
    std::condition_variable changed_;
    bool raised_ = false;
};

// Background is a launch that runs in a thread of its own until it is stopped.
class Background {
  public:
    Background(const roles::App& app, std::vector<std::string> args)
        : done_(std::async(std::launch::async, [this, &app, args = std::move(args)] {
              return app.run(args, stop_.get_token(), roles::RunOptions{out_, log_, false, false});
          })) {}

    // The application is asked to stop if it still runs, so that a test that failed does not wait.
    ~Background() { stop_.request_stop(); }

    void request_stop() { stop_.request_stop(); }

    // still_running tells whether the launch has not ended after a short while.
    bool still_running() {
        constexpr std::chrono::milliseconds a_short_while{50};
        return done_.wait_for(a_short_while) == std::future_status::timeout;
    }

    // wait returns what the launch left behind; the test ends if it does not end in time.
    Launched wait(std::source_location where = std::source_location::current()) {
        if (!::testing::check(done_.wait_for(patience) == std::future_status::ready, "the application ends", where)) {
            stop_.request_stop();
            throw ::testing::Abort{};
        }
        auto outcome = done_.get();
        return Launched{out_.str(), log_.str(), std::move(outcome)};
    }

  private:
    std::ostringstream out_;
    std::ostringstream log_;
    std::stop_source stop_;
    std::future<std::expected<void, roles::LaunchError>> done_;
};

}  // namespace fixtures
