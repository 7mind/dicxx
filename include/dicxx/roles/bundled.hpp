// The roles that come with the launcher: ":help", ":all-tasks" and ":all-roles".
//
// After roles/bundled.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal
// Mind) at revision 742f5dd.
#pragma once

#include <algorithm>
#include <expected>
#include <string>
#include <utility>
#include <vector>

#include "dicxx/cli/cli.hpp"
#include "dicxx/dicxx.hpp"
#include "dicxx/roles/info.hpp"
#include "dicxx/roles/role.hpp"

namespace dicxx::roles {

// The descriptors of the roles of bundled().
constexpr Descriptor help_descriptor() { return Descriptor{.id = "help", .doc = "show commandline help"}; }
constexpr Descriptor all_tasks_descriptor() {
    return Descriptor{
        .id = "all-tasks",
        .doc = "run all tasks of the application (but not the bundled ones), each with these arguments",
        .free_args = true,
    };
}
constexpr Descriptor all_roles_descriptor() {
    return Descriptor{
        .id = "all-roles",
        .doc = "run all services of the application (but not the bundled ones), each with these arguments",
        .free_args = true,
    };
}

// Help is the task behind ":help": it prints the options of the launcher and of the application,
// the roles with their options, and the axes with their choices.
class Help {
  public:
    // Without static reflection the library reads no constructor that is not declared to it, also
    // not of its own classes: the three classes of this file declare theirs.
    using dicxx_inject = void(const cli::ParserSchema&, const Output&);

    Help(const cli::ParserSchema& schema, const Output& output) : schema_(schema), output_(output) {}

    std::expected<void, std::string> start(const cli::EntrypointArgs&) {
        output_.print(cli::make_docs(schema_, output_.colors) + "\n");
        if (!output_.stream) {
            return std::unexpected("the help could not be written to the output");
        }
        return {};
    }

  private:
    const cli::ParserSchema& schema_;
    Output output_;
};

// RunAllTasks is the task behind ":all-tasks": it runs every task of the application, in the order
// of their declaration, each with the arguments of ":all-tasks". The first failure ends it.
class RunAllTasks {
  public:
    using dicxx_inject = void(const Set<detail::TaskEntry>&);

    explicit RunAllTasks(const Set<detail::TaskEntry>& tasks) : tasks_(tasks) {}

    std::expected<void, Failure> start(const cli::EntrypointArgs& args) {
        std::vector<std::string> seen;
        for (const detail::TaskEntry& entry : tasks_) {
            if (std::ranges::find(seen, entry.id) != seen.end()) {
                continue;
            }
            seen.push_back(entry.id);
            if (auto started = entry.start(entry.component, args); !started.has_value()) {
                Failure failure = std::move(started.error());
                failure.message = "task :" + entry.id + ": " + failure.message;
                return std::unexpected(std::move(failure));
            }
        }
        return {};
    }

  private:
    const Set<detail::TaskEntry>& tasks_;
};

// RunAllRoles is the service behind ":all-roles": it starts every service of the application, in
// the order of their declaration, each with the arguments of ":all-roles", and stops them in the
// reverse order. When one of them fails to start, those that run are stopped at once.
class RunAllRoles {
  public:
    using dicxx_inject = void(const Set<detail::ServiceEntry>&);

    explicit RunAllRoles(const Set<detail::ServiceEntry>& services) : services_(services) {}

    std::expected<Stop, Failure> start(const cli::EntrypointArgs& args) {
        std::vector<Running> running;
        std::vector<std::string> seen;
        for (const detail::ServiceEntry& entry : services_) {
            if (std::ranges::find(seen, entry.id) != seen.end()) {
                continue;
            }
            seen.push_back(entry.id);
            auto started = entry.start(entry.component, args);
            if (!started.has_value()) {
                Failure failure = std::move(started.error());
                failure.message = "service :" + entry.id + ": " + failure.message;
                for (const std::string& unstopped : stop_all(running)) {
                    failure.message += "\n" + unstopped;
                }
                return std::unexpected(std::move(failure));
            }
            running.push_back(Running{entry.id, std::move(*started)});
        }
        return Stop([running = std::move(running)]() mutable -> std::expected<void, std::string> {
            const std::vector<std::string> unstopped = stop_all(running);
            if (unstopped.empty()) {
                return {};
            }
            return std::unexpected(detail::join(unstopped, "\n"));
        });
    }

  private:
    struct Running {
        std::string id;
        Stop stop;
    };

    // stop_all stops the services in the reverse order of their start, every one of them whatever
    // the others do, and returns what went wrong.
    static std::vector<std::string> stop_all(std::vector<Running>& running) {
        std::vector<std::string> unstopped;
        for (std::size_t i = running.size(); i-- > 0;) {
            if (auto stopped = running[i].stop(); !stopped.has_value()) {
                unstopped.push_back("service :" + running[i].id + ": " + stopped.error().message);
            }
        }
        return unstopped;
    }

    const Set<detail::ServiceEntry>& services_;
};

namespace detail {

template <> inline constexpr bool of_the_launcher<Help> = true;
template <> inline constexpr bool of_the_launcher<RunAllTasks> = true;
template <> inline constexpr bool of_the_launcher<RunAllRoles> = true;

}  // namespace detail

// bundled returns the roles that come with the launcher, for an application to include among its
// own:
//
//   - ":help" prints the options of the launcher and of the application, the roles with their
//     options, and the axes with their choices;
//   - ":all-tasks" runs every task of the application, in the order of their declaration;
//   - ":all-roles" starts every service of the application, in the order of their declaration.
//
// ":all-tasks" and ":all-roles" pass their own arguments to every role they run, and leave the
// bundled roles out. A role that is also named on the command line runs twice. The components of
// the three roles are bound by the launcher; an application declares the roles and nothing more.
//
// An application that wants one of them, or another name for it, declares that role itself over
// the component: roles::task<roles::Help>(usage()). It is a bundled role all the same.
constexpr Roles bundled() {
    return Roles(task<Help>(help_descriptor()), task<RunAllTasks>(all_tasks_descriptor()),
                 service<RunAllRoles>(all_roles_descriptor()));
}

}  // namespace dicxx::roles
