// The launcher of a role application: one launch runs the roles that its command line names.
//
// After roles/launcher.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal
// Mind) at revision 742f5dd. The launcher uses the library as an application does: module, make,
// many, Injector, plan and Locator. Of what is internal to the library it uses only the helpers
// that render texts, positions and errors.
#pragma once

#include <algorithm>
#include <concepts>
#include <condition_variable>
#include <expected>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <ranges>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "dicxx/cli/cli.hpp"
#include "dicxx/dicxx.hpp"
#include "dicxx/roles/activation.hpp"
#include "dicxx/roles/bundled.hpp"
#include "dicxx/roles/info.hpp"
#include "dicxx/roles/logger.hpp"
#include "dicxx/roles/role.hpp"

namespace dicxx::roles {

namespace detail {

struct ShutdownState {
    std::mutex mutex;
    std::condition_variable_any changed;
    bool initiated = false;
    // cause is why the application gave up, if it said so
    std::optional<std::string> cause;
};

struct ShutdownAccess;

}  // namespace detail

// ShutdownInitiator ends the application from the inside. The launcher makes it available as a
// component.
//
// It is a handle: copies ask the same launcher, and a copy may be kept and used by a thread for
// as long as the thread likes. One that is made by default is connected to no launcher and only
// remembers that it was asked, which is what a test of a single role needs.
class ShutdownInitiator {
  public:
    ShutdownInitiator() : state_(std::make_shared<detail::ShutdownState>()) {}

    // initiate asks the application to stop: the launcher stops waiting, stops the services and
    // ends the components, as it does when it is asked from outside. With a cause the launch fails,
    // and the cause is the reason. Only the first call counts; it does not wait.
    void initiate() const { request(std::nullopt); }
    void initiate(std::string cause) const { request(std::move(cause)); }

    // initiated tells whether the end was asked for.
    bool initiated() const {
        const std::lock_guard lock(state_->mutex);
        return state_->initiated;
    }

  private:
    friend struct detail::ShutdownAccess;

    void request(std::optional<std::string> cause) const {
        {
            const std::lock_guard lock(state_->mutex);
            if (state_->initiated) {
                return;
            }
            state_->initiated = true;
            state_->cause = std::move(cause);
        }
        state_->changed.notify_all();
    }

    std::shared_ptr<detail::ShutdownState> state_;
};

namespace detail {

struct ShutdownAccess {
    // wait returns when the application asked for its end, with true, or when a stop was
    // requested from outside, with false.
    static bool wait(const ShutdownInitiator& shutdown, const std::stop_token& stop) {
        std::unique_lock lock(shutdown.state_->mutex);
        return shutdown.state_->changed.wait(lock, stop, [&] { return shutdown.state_->initiated; });
    }

    // reason returns the cause of a shutdown that was initiated with one.
    static std::optional<std::string> reason(const ShutdownInitiator& shutdown) {
        const std::lock_guard lock(shutdown.state_->mutex);
        return shutdown.state_->cause;
    }
};

}  // namespace detail

// RunOptions says where a launch prints and how it ends.
struct RunOptions {
    // out is where the roles print; in a program, the standard output.
    std::ostream& out;
    // log is where the launcher logs; in a program, the standard error.
    std::ostream& log;
    // colors tells that out is a terminal that shows colors.
    bool colors = false;
    // exit_immediately makes the launcher stop the services as soon as all of them have started,
    // without waiting for a request to stop. It is for tests of the startup and the shutdown.
    bool exit_immediately = false;
};

// LaunchError tells why a launch did not end well. Several things can go wrong in one launch: a
// task fails, and the release of what it had acquired fails after it. Each is a part.
struct LaunchError {
    struct Part {
        // message says what went wrong, as it is printed.
        std::string message;
        // cause is the value behind the message, for a caller that wants more than the text: the
        // error of planning or of provisioning, a release that failed, or what a role returned as
        // an error or threw.
        std::variant<std::monostate, PlanningError, ProvisioningError, ReleaseError, Failure> cause;
    };

    std::vector<Part> parts;

    // to_string renders the parts, each on a line of its own.
    std::string to_string() const {
        std::vector<std::string> messages;
        for (const Part& part : parts) {
            messages.push_back(part.message);
        }
        return detail::join(messages, "\n");
    }

    // cause returns the first cause of the given type, or nullptr.
    template <class T> const T* cause() const {
        for (const Part& part : parts) {
            if (const T* found = std::get_if<T>(&part.cause)) {
                return found;
            }
        }
        return nullptr;
    }
};

struct CheckConfig;

// App describes a role application to the launcher. It is a value that a constexpr function
// builds, so that the compiler can check it too; see check_static.
//
//     constexpr roles::App shop() {
//         return roles::App{.name = "shop", .module = shop_module(), .roles = shop_roles()};
//     }
//
//     int main(int argc, char** argv) { return roles::main(shop(), argc, argv); }
//
//     shop -u repo:dummy :migrate :api --listen=:8080
struct App {
    // name and version are shown in the log at startup and in the help. Both may be empty.
    std::string name = {};
    std::string version = {};
    // module holds the components of the application, those of its roles among them.
    Module module;
    // roles are the roles of the application.
    Roles roles;
    // default_activation gives the choices on the axes that the command line leaves open. A choice
    // given with -u replaces the default on its axis.
    Activation default_activation = {};
    // required_roles are launched in every run, after the roles of the command line. A role that
    // the command line names as well is launched once, with the arguments from there.
    std::vector<cli::RoleArgs> required_roles = {};
    // options declares further options of the application itself: they precede the first role on
    // the command line, and components read them from the parsed command line, cli::RoleAppArgs.
    cli::ParserDef options = {};

    // run launches the roles that the command line names. `arguments` is the command line without
    // the name of the program.
    //
    // The roles and everything they need are planned as a whole and constructed. Then the tasks
    // run, one after another, in the order of the command line, and after them the services are
    // started in that order. If there are services, run waits until a stop is requested through
    // the token or a component asks for the end through the ShutdownInitiator; then it stops the
    // services in the reverse order and ends the components, in the reverse order of their
    // construction.
    //
    // run returns nothing when all that went well and the application was asked to stop while it
    // was waiting. It returns an error for a command line it does not accept, for a plan that
    // cannot be made, and when a constructor, a task, the start or the stop of a service, or a
    // release fails; what was started before the failure is stopped and released first. A stop
    // that is requested before the tasks are done is such a failure as well. What a role throws is
    // caught and reported like an error that it returned.
    template <std::ranges::input_range Arguments>
        requires std::convertible_to<std::ranges::range_reference_t<Arguments>, std::string_view>
    std::expected<void, LaunchError> run(Arguments&& arguments, std::stop_token stop,
                                         const RunOptions& run_options) const;
    std::expected<void, LaunchError> run(std::initializer_list<std::string_view> arguments, std::stop_token stop,
                                         const RunOptions& run_options) const;

    // check verifies, without constructing anything, that the roles of the application can be
    // assembled under every activation; see dicxx/roles/check.hpp.
    constexpr Report check(const CheckConfig& config) const;
};

namespace detail {

// The options of the launcher.
constexpr cli::ArgDef log_level_option() {
    return cli::arg("log-level-root", "ll", "root log level", "{trace|debug|info|warn|error|critical}");
}
constexpr cli::ArgDef log_format_option() { return cli::arg("log-format", "lf", "log format", "{text|json}"); }
constexpr cli::ArgDef use_option() {
    return cli::arg("use", "u", "activate a choice on functionality axis", "<axis>:<choice>");
}

inline constexpr std::string_view try_help = "Try ':help' to get application specific help";
inline constexpr std::string_view unnamed_application = "launcher";

// merged_options returns the options of the launcher followed by those of the application.
constexpr cli::ParserDef merged_options(const cli::ParserDef& application) {
    cli::ParserDef merged = cli::options(log_level_option(), log_format_option(), use_option());
    for (const cli::ArgDef& option : application.enumerate()) {
        merged = merged.with(option);
    }
    return merged;
}

// schema_of describes the command line of the application for the help.
inline cli::ParserSchema schema_of(const App& app, const cli::ParserDef& options, const std::vector<Role>& available,
                                   const std::vector<Choice>& axes) {
    const std::string program = app.name.empty() ? std::string(unnamed_application) : app.name;
    std::string title = "role application launcher";
    if (!app.name.empty()) {
        title = app.version.empty() ? app.name : app.name + " " + app.version;
    }
    cli::ParserSchema schema;
    schema.global.parser = options;
    schema.global.doc = title + "\n\nGeneral commandline format:\n\n  * " + program +
                        " [launcher options] [:role-name [role options] -- <role-args>]";
    schema.global.notes = "Notes:\n\n  * Example:\n\n    " + program + " :help :my-role -- my-role-arg :role2";
    if (!axes.empty()) {
        schema.global.notes += "\n\nAvailable functionality choices:\n";
        for (const Choice& axis : axes) {
            schema.global.notes += "\n  - " + std::string(axis.axis_name()) + ": " + join(axis.choice_names(), ", ");
        }
    }
    for (const Role& role : available) {
        schema.descriptors.push_back(role.descriptor().schema());
    }
    return schema;
}

// with_required adds the required roles that the command line does not name.
inline std::vector<cli::RoleArgs> with_required(std::vector<cli::RoleArgs> roles,
                                                const std::vector<cli::RoleArgs>& required) {
    std::vector<std::string> named;
    for (const cli::RoleArgs& role : roles) {
        named.push_back(role.role);
    }
    for (const cli::RoleArgs& role : required) {
        if (std::ranges::find(named, role.role) == named.end()) {
            named.push_back(role.role);
            roles.push_back(role);
        }
    }
    return roles;
}

// Borrowed provides a component that lives elsewhere: an object of the launch, which outlives the
// components. In a check there is no launch and no object; nothing calls the provider then.
template <class T> struct Borrowed {
    T* object;

    constexpr T& operator()() const { return *object; }
};

// Parts are the objects of a launch that the launcher puts into the module of the application. In
// a check they are absent.
struct Parts {
    cli::RoleAppArgs* args = nullptr;
    Info* info = nullptr;
    ActivationInfo* activation = nullptr;
    AppInfo* app = nullptr;
    ShutdownInitiator* shutdown = nullptr;
    Logger* logger = nullptr;
    Output* output = nullptr;
    cli::ParserSchema* schema = nullptr;
    std::stop_token* stop = nullptr;
};

// launcher_module returns the module that is planned: what the launcher provides, overridden by
// the application.
constexpr Module launcher_module(const Parts& parts, const std::vector<Role>& declared, const Module& application) {
    // The sets of all roles of the application, for ":all-tasks" and ":all-roles", in the order of
    // their declaration. A role has an element for every binding of its component, under the
    // condition of that binding: the role is in the set when the activation gives it a component.
    // A role whose component nothing binds has an element all the same, so that the hole is
    // reported where the set is needed.
    Module entries = dicxx::module(many<TaskEntry>(), many<ServiceEntry>());
    for (const Role& role : declared) {
        if (role.bundled()) {
            continue;
        }
        bool bound = false;
        for (const Binding& binding : application.bindings()) {
            if (binding.kind() != BindingKind::make || binding.key() != role.key() || !binding.defects().empty()) {
                continue;
            }
            bound = true;
            entries = dicxx::module(entries, RoleAccess::ops(role).entry(role, binding.tags()));
        }
        if (!bound) {
            entries = dicxx::module(entries, RoleAccess::ops(role).entry(role, {}));
        }
    }
    const Module provided = dicxx::module(
        make<cli::RoleAppArgs>().from(Borrowed<cli::RoleAppArgs>{parts.args}),
        make<Info>().from(Borrowed<Info>{parts.info}),
        make<ActivationInfo>().from(Borrowed<ActivationInfo>{parts.activation}),
        make<AppInfo>().from(Borrowed<AppInfo>{parts.app}),
        make<ShutdownInitiator>().from(Borrowed<ShutdownInitiator>{parts.shutdown}),
        make<Logger>().from(Borrowed<Logger>{parts.logger}),
        make<Output>().from(Borrowed<Output>{parts.output}),
        make<cli::ParserSchema>().from(Borrowed<cli::ParserSchema>{parts.schema}),
        make<std::stop_token>().from(Borrowed<std::stop_token>{parts.stop}),
        // the components of the bundled roles; they are roles only where an application declares them
        make<Help>(), make<RunAllTasks>(), make<RunAllRoles>(), entries);
    return provided.overridden_by(application);
}

// Launch is what is decided before anything is constructed.
struct Launch {
    // args is the parsed command line, with the required roles.
    cli::RoleAppArgs args;
    Logger logger;
    Info info;
    Activation activation;
    std::vector<Choice> axes;
    cli::ParserSchema schema;
    // declared are the roles of the application in the order of their declaration.
    std::vector<Role> declared;
    std::vector<Key> roots;
};

// prepare decides what a launch does, without constructing anything. The error is the message
// that refuses the command line or the declarations of the application.
inline std::expected<Launch, std::string> prepare(const App& app, const std::vector<std::string>& arguments,
                                                  const RunOptions& run_options) {
    auto parsed_line = cli::parse(arguments);
    if (!parsed_line.has_value()) {
        return std::unexpected(parsed_line.error().to_string() + "\n\n" + std::string(cli::example));
    }
    cli::RoleAppArgs parsed = std::move(*parsed_line);
    const cli::ParserDef options = merged_options(app.options);
    if (!options.defects().empty()) {
        return std::unexpected("the options of the application are declared wrongly: " + join(options.defects(), "\n"));
    }
    if (auto checked = options.check(parsed.global_parameters, false); !checked.has_value()) {
        return std::unexpected("the arguments before the first role: " + checked.error().to_string() + "\n\n" +
                               std::string(try_help));
    }
    Level level = Level::info;
    Format format = Format::text;
    if (const auto given = parsed.global_parameters.find_value(log_level_option())) {
        const auto read = parse_level(given->value);
        if (!read.has_value()) {
            return std::unexpected(read.error());
        }
        level = *read;
    }
    if (const auto given = parsed.global_parameters.find_value(log_format_option())) {
        const auto read = parse_format(given->value);
        if (!read.has_value()) {
            return std::unexpected(read.error());
        }
        format = *read;
    }

    Discovered discovered = discover(app.roles);
    if (!discovered.mistakes.empty()) {
        return std::unexpected(join(discovered.mistakes, "\n"));
    }
    parsed.roles = with_required(std::move(parsed.roles), app.required_roles);
    Info info{std::move(discovered.available), {}};
    std::vector<std::string> unknown;
    for (const cli::RoleArgs& asked : parsed.roles) {
        if (const Role* role = info.find(asked.role)) {
            info.required.push_back(*role);
        } else {
            unknown.push_back(asked.role);
        }
    }
    if (!unknown.empty()) {
        return std::unexpected("unknown roles: " + join(unknown, ", ") + "\n\n" + role_list(info.available));
    }
    if (info.required.empty()) {
        return std::unexpected("no roles selected to launch, please select roles with the syntax `:roleName` on the "
                               "command line\n\n" +
                               role_list(info.available));
    }
    std::vector<Key> roots;
    for (std::size_t i = 0; i < info.required.size(); ++i) {
        const Descriptor& descriptor = info.required[i].descriptor();
        const auto checked = descriptor.options.check(parsed.roles[i].role_parameters, descriptor.free_args);
        if (!checked.has_value()) {
            return std::unexpected("the arguments of the role :" + descriptor.id + ": " + checked.error().to_string() +
                                   "\n\n" + std::string(try_help));
        }
        roots.push_back(info.required[i].key());
    }

    std::vector<Choice> axes = app.module.axes();
    std::vector<std::string> uses;
    for (const cli::RawValue& use : parsed.global_parameters.find_values(use_option())) {
        uses.push_back(use.value);
    }
    const auto choices = parse_choices(uses, axes);
    if (!choices.has_value()) {
        return std::unexpected(choices.error());
    }
    Activation activation = app.default_activation;
    for (const Choice& choice : *choices) {
        activation = activation.with(choice);
    }
    cli::ParserSchema schema = schema_of(app, options, info.available, axes);
    return Launch{std::move(parsed),
                  Logger(run_options.log, level, format),
                  std::move(info),
                  std::move(activation),
                  std::move(axes),
                  std::move(schema),
                  std::move(discovered.declared),
                  std::move(roots)};
}

inline std::vector<std::string> ids_of(const std::vector<Role>& roles) {
    std::vector<std::string> out;
    for (const Role& role : roles) {
        out.push_back(role.descriptor().id);
    }
    return out;
}

// run_roles runs the tasks and the services of a launch whose components exist, and returns what
// went wrong.
inline std::vector<LaunchError::Part> run_roles(const Launch& launch, const Locator& locator,
                                                const ShutdownInitiator& shutdown, const std::stop_token& stop,
                                                const RunOptions& run_options) {
    const Logger& log = launch.logger;
    std::vector<LaunchError::Part> problems;
    struct Entrypoint {
        const Role* role;
        const cli::EntrypointArgs* args;
        void* component;
    };
    std::vector<Entrypoint> tasks;
    std::vector<Entrypoint> services;
    for (std::size_t i = 0; i < launch.info.required.size(); ++i) {
        const Role& role = launch.info.required[i];
        void* component = RoleAccess::ops(role).component(locator, role.key());
        if (component == nullptr) {
            problems.push_back({"the role :" + role.descriptor().id + " was planned but is not in the locator", {}});
            return problems;
        }
        (role.kind() == Kind::task ? tasks : services)
            .push_back(Entrypoint{&role, &launch.args.roles[i].role_parameters, component});
    }

    log.info("Going to run tasks", {{"tasks", tasks.size()}});
    for (const Entrypoint& task : tasks) {
        const std::string& id = task.role->descriptor().id;
        if (stop.stop_requested()) {
            problems.push_back({"interrupted before the task :" + id, {}});
            return problems;
        }
        log.info("Task is about to start", {{"task", id}});
        if (Started started = RoleAccess::ops(*task.role).start(task.component, *task.args); !started.has_value()) {
            problems.push_back({"the task :" + id + " failed: " + started.error().message, std::move(started.error())});
            return problems;
        }
        log.info("Task finished", {{"task", id}});
    }
    if (services.empty()) {
        log.info("No services to run, exiting...");
        if (std::optional<std::string> reason = ShutdownAccess::reason(shutdown)) {
            problems.push_back({std::move(*reason), {}});
        }
        return problems;
    }

    log.info("Going to run services", {{"services", services.size()}});
    struct Running {
        std::string id;
        Stop stop;
    };
    std::vector<Running> running;
    std::optional<LaunchError::Part> failure;
    for (const Entrypoint& service : services) {
        const std::string& id = service.role->descriptor().id;
        if (stop.stop_requested()) {
            // asked to stop while starting: stop what runs
            break;
        }
        log.info("Role is about to initialize", {{"role", id}});
        Started started = RoleAccess::ops(*service.role).start(service.component, *service.args);
        if (!started.has_value()) {
            failure = LaunchError::Part{"the service :" + id + " failed to start: " + started.error().message,
                                        std::move(started.error())};
            break;
        }
        running.push_back(Running{id, std::move(*started)});
        log.info("Role initialized", {{"role", id}});
    }
    if (!failure.has_value() && !run_options.exit_immediately) {
        log.info("Waiting for termination...");
        if (ShutdownAccess::wait(shutdown, stop)) {
            log.info("Shutdown initiated by the application");
        } else {
            log.warn("Termination requested");
        }
    }
    log.info("Going to shut down...");
    if (failure.has_value()) {
        problems.push_back(std::move(*failure));
    }
    if (std::optional<std::string> reason = ShutdownAccess::reason(shutdown)) {
        problems.push_back({std::move(*reason), {}});
    }
    for (std::size_t i = running.size(); i-- > 0;) {
        if (!running[i].stop) {
            continue;
        }
        if (auto stopped = running[i].stop(); !stopped.has_value()) {
            log.error("Role failed to stop", {{"role", running[i].id}, {"error", stopped.error().message}});
            problems.push_back({"the service :" + running[i].id + " failed to stop: " + stopped.error().message,
                                std::move(stopped.error())});
            continue;
        }
        log.info("Role stopped", {{"role", running[i].id}});
    }
    return problems;
}

// launch is App::run for a command line that is a list of texts.
inline std::expected<void, LaunchError> launch(const App& app, const std::vector<std::string>& arguments,
                                               std::stop_token stop, const RunOptions& run_options) {
    auto failed = [](std::string message, auto cause) {
        LaunchError error;
        error.parts.push_back(LaunchError::Part{std::move(message), std::move(cause)});
        return std::unexpected(std::move(error));
    };
    auto prepared = prepare(app, arguments, run_options);
    if (!prepared.has_value()) {
        return failed(std::move(prepared.error()), std::monostate());
    }
    Launch& decided = *prepared;
    const Logger& log = decided.logger;
    log.info("Application is about to start", {{"name", app.name}, {"version", app.version}});
    log.info("Roles", {{"launching", ids_of(decided.info.required)}, {"available", ids_of(decided.info.available)}});

    ActivationInfo activation_info{decided.axes};
    AppInfo app_info{app.name, app.version};
    ShutdownInitiator shutdown;
    Output output{run_options.out, run_options.colors};
    const Parts parts{
        .args = &decided.args,
        .info = &decided.info,
        .activation = &activation_info,
        .app = &app_info,
        .shutdown = &shutdown,
        .logger = &decided.logger,
        .output = &output,
        .schema = &decided.schema,
        .stop = &stop,
    };
    const Module assembled = launcher_module(parts, decided.declared, app.module);
    if (const std::vector<Choice> unset = unset_axes(assembled.axes(), decided.activation); !unset.empty()) {
        log.warn("Some axes have no choice, neither on the command line nor by default",
                 {{"axes", format_axes(unset)}});
    }

    const Injector injector;
    auto plan = injector.plan(assembled, decided.activation, decided.roots);
    if (!plan.has_value()) {
        std::string message = plan.error().to_string();
        return failed(std::move(message), std::move(plan.error()));
    }
    log.info("Planning finished", {{"activation", decided.activation.to_string()}, {"steps", plan->steps().size()}});
    log.debug("Plan", {{"plan", plan->to_string()}});

    if (stop.stop_requested()) {
        return failed("interrupted before anything was constructed", std::monostate());
    }
    auto locator = injector.produce(*plan);
    if (!locator.has_value()) {
        std::string message = locator.error().to_string();
        return failed(std::move(message), std::move(locator.error()));
    }
    LaunchError error;
    error.parts = run_roles(decided, *locator, shutdown, stop, run_options);
    for (ReleaseError& release : locator->close()) {
        std::string message = release.to_string();
        error.parts.push_back(LaunchError::Part{std::move(message), std::move(release)});
    }
    log.info("Application finished");
    if (error.parts.empty()) {
        return {};
    }
    return std::unexpected(std::move(error));
}

}  // namespace detail

template <std::ranges::input_range Arguments>
    requires std::convertible_to<std::ranges::range_reference_t<Arguments>, std::string_view>
std::expected<void, LaunchError> App::run(Arguments&& arguments, std::stop_token stop,
                                          const RunOptions& run_options) const {
    std::vector<std::string> copied;
    for (auto&& argument : arguments) {
        copied.emplace_back(std::string_view(argument));
    }
    return detail::launch(*this, copied, std::move(stop), run_options);
}

inline std::expected<void, LaunchError> App::run(std::initializer_list<std::string_view> arguments,
                                                 std::stop_token stop, const RunOptions& run_options) const {
    return run<const std::initializer_list<std::string_view>&>(arguments, std::move(stop), run_options);
}

}  // namespace dicxx::roles
