// Roles: the entrypoints of an application, declared beside the module that binds them.
//
// After roles/role.go and roles/info.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c)
// 2026 Septimal Mind) at revision 742f5dd. Gore marks the binding of a role with an annotation; here
// a role is a value of its own, see Role.
#pragma once

#include <algorithm>
#include <any>
#include <concepts>
#include <cstdint>
#include <exception>
#include <expected>
#include <functional>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "dicxx/cli/cli.hpp"
#include "dicxx/dicxx.hpp"

namespace dicxx::roles {

// Descriptor names a role and describes its command line.
struct Descriptor {
    // id is the name of the role on the command line: the role is launched with ":id".
    std::string id;
    // doc describes the role in the help; notes follow its options there. Both may be empty.
    std::string doc = {};
    std::string notes = {};
    // options are the options the role accepts.
    cli::ParserDef options = {};
    // free_args tells that the role accepts free arguments.
    bool free_args = false;

    // schema is the description of the role for the help.
    constexpr cli::RoleParserSchema schema() const { return cli::RoleParserSchema{id, options, doc, notes, free_args}; }
};

// Kind tells a task from a service.
enum class Kind : std::uint8_t {
    // task: a role that does its work and ends, such as a migration or a report.
    task = 1,
    // service: a role that keeps running until the application is stopped.
    service,
};

constexpr std::string_view to_string(Kind kind) {
    switch (kind) {
    case Kind::task:
        return "task";
    case Kind::service:
        return "service";
    }
    return "unknown";
}

namespace detail {

using cli::detail::join;
using cli::detail::quote;
using cli::detail::text;
using dicxx::detail::describe_error;
using dicxx::detail::describe_exception;
using dicxx::detail::describe_origin;

// failure_of_error turns the error that a role returned into the form in which the launcher
// reports it: described as the error of a provider is, and kept as a value when it can be copied.
template <class E> Failure failure_of_error(const E& error) {
    if constexpr (std::same_as<E, Failure>) {
        return error;
    } else {
        Failure out;
        out.message = describe_error(error);
        if constexpr (std::copy_constructible<E>) {
            out.error = error;
        }
        return out;
    }
}

// failure_of_exception turns what a role threw into the same form.
inline Failure failure_of_exception(const std::exception_ptr& exception) {
    return Failure{describe_exception(exception), {}, exception};
}

template <class R> struct ExpectedParts {
    static constexpr bool is_expected = false;
};
template <class V, class E> struct ExpectedParts<std::expected<V, E>> {
    static constexpr bool is_expected = true;
    using Value = V;
};

// stop_result tells whether R is what a function that stops a service may return: nothing, or a
// std::expected<void, E>.
template <class R> inline constexpr bool stop_result = std::is_void_v<R>;
template <class E> inline constexpr bool stop_result<std::expected<void, E>> = true;

}  // namespace detail

// stop_function is satisfied by what stops a service: a function without parameters that returns
// nothing or a std::expected<void, E>.
template <class F>
concept stop_function = std::invocable<F&> && detail::stop_result<std::remove_cv_t<std::invoke_result_t<F&>>>;

// Stop is what the start of a service returns: the function that stops the service. The launcher
// calls it once, when the application ends, after the services that were started later have been
// stopped. The default Stop stops nothing: a service with nothing to stop returns it.
//
// What the function returns as an error, and what it throws, is reported by the call as a value.
class Stop {
  public:
    Stop() = default;

    template <class F>
        requires(!std::same_as<std::remove_cvref_t<F>, Stop>) && stop_function<std::remove_cvref_t<F>>
    Stop(F&& function) : function_(wrap(std::forward<F>(function))) {}

    Stop(Stop&&) noexcept = default;
    Stop& operator=(Stop&&) noexcept = default;

    // The conversion to bool tells whether there is anything to stop.
    explicit operator bool() const noexcept { return static_cast<bool>(function_); }

    // The call stops the service. A second call does nothing.
    std::expected<void, Failure> operator()() {
        if (!function_) {
            return {};
        }
        Stopping function = std::exchange(function_, nullptr);
        try {
            return function();
        } catch (...) {
            return std::unexpected(detail::failure_of_exception(std::current_exception()));
        }
    }

  private:
    // Stopping is the function as it is kept: a std::move_only_function where the standard
    // library has one.
    using Stopping = dicxx::detail::MoveOnlyFunction<std::expected<void, Failure>()>;

    template <class F> static Stopping wrap(F&& function) {
        using Function = std::remove_cvref_t<F>;
        return [stop = Function(std::forward<F>(function))]() mutable -> std::expected<void, Failure> {
            if constexpr (std::is_void_v<std::invoke_result_t<Function&>>) {
                stop();
                return {};
            } else {
                auto outcome = stop();
                if (!outcome.has_value()) {
                    return std::unexpected(detail::failure_of_error(outcome.error()));
                }
                return {};
            }
        };
    }

    Stopping function_;
};

namespace detail {

// start_result_t is what the member function start of T returns for the arguments of a role.
template <class T>
using start_result_t = std::remove_cv_t<decltype(std::declval<T&>().start(std::declval<const cli::EntrypointArgs&>()))>;

// task_result tells whether R is what the start of a task may return: nothing, or a
// std::expected<void, E>.
template <class R> inline constexpr bool task_result = stop_result<R>;

// service_result tells whether R is what the start of a service may return: what stops the
// service, or a std::expected of it.
template <class R> inline constexpr bool service_result = !std::is_void_v<R> && std::constructible_from<Stop, R>;
template <class S, class E>
inline constexpr bool service_result<std::expected<S, E>> = !std::is_void_v<S> && std::constructible_from<Stop, S>;

}  // namespace detail

// startable is satisfied by a class that has a member function start which takes the arguments
// that followed the name of the role on the command line.
template <class T>
concept startable = component_type<T> && requires(T& role, const cli::EntrypointArgs& args) { role.start(args); };

// task_type is satisfied by the classes that can be tasks. A task does its work in start and
// ends: start returns nothing, or a std::expected<void, E> whose error ends the application. E is
// any type that a provider may return as an error.
//
//     class Migration {
//       public:
//         explicit Migration(Database& database);
//         std::expected<void, std::string> start(const dicxx::cli::EntrypointArgs& args);
//     };
template <class T>
concept task_type = startable<T> && detail::task_result<detail::start_result_t<T>>;

// service_type is satisfied by the classes that can be services. A service keeps running until
// the application is stopped: start returns once the service runs, what takes long belongs in a
// thread, and what start returns stops the service: a Stop, or a function a Stop is made from, or
// a std::expected of either.
//
//     class ApiServer {
//       public:
//         explicit ApiServer(Database& database);
//         std::expected<dicxx::roles::Stop, std::string> start(const dicxx::cli::EntrypointArgs& args);
//     };
template <class T>
concept service_type = startable<T> && detail::service_result<detail::start_result_t<T>>;

class Role;

namespace detail {

// Started is what starting a role gives: for a service what stops it, for a task a Stop that stops
// nothing.
using Started = std::expected<Stop, Failure>;

// StartFn starts the role whose component is at the given address. It reports what the role
// returns as an error, and what it throws, as a value.
using StartFn = Started (*)(void* component, const cli::EntrypointArgs& args);

template <class T> Started start_role(void* component, const cli::EntrypointArgs& args) {
    T& role = *static_cast<T*>(component);
    using Result = start_result_t<T>;
    try {
        if constexpr (std::is_void_v<Result>) {
            role.start(args);
            return Stop();
        } else if constexpr (ExpectedParts<Result>::is_expected) {
            Result outcome = role.start(args);
            if (!outcome.has_value()) {
                return std::unexpected(failure_of_error(outcome.error()));
            }
            if constexpr (std::is_void_v<typename ExpectedParts<Result>::Value>) {
                return Stop();
            } else {
                return Stop(std::move(*outcome));
            }
        } else {
            return Stop(role.start(args));
        }
    } catch (...) {
        return std::unexpected(failure_of_exception(std::current_exception()));
    }
}

// TaskEntry and ServiceEntry are the elements of the sets of all tasks and of all services of an
// application, which the launcher binds for the roles ":all-tasks" and ":all-roles". A role whose
// component is bound under several conditions has an element per binding, so the same name can
// occur more than once.
struct TaskEntry {
    std::string id;
    void* component = nullptr;
    StartFn start = nullptr;
};

struct ServiceEntry {
    std::string id;
    void* component = nullptr;
    StartFn start = nullptr;
};

// RoleOps is what a role knows about the type of its component.
struct RoleOps {
    // component returns the address of the component of the role in a locator, or nullptr.
    void* (*component)(const Locator& locator, const Key& key) = nullptr;
    StartFn start = nullptr;
    // entry defines the element that stands for the role in the set of all tasks or of all
    // services, under a condition.
    Module (*entry)(const Role& role, const std::vector<Choice>& condition) = nullptr;
};

template <class T> void* component_of(const Locator& locator, const Key& key) {
    return key.name.empty() ? locator.find<T>() : locator.find<T>(key.name.view());
}

template <class T, class Entry> constexpr Module entry_of(const Role& role, const std::vector<Choice>& condition);

// of_the_launcher tells the components of the roles that come with the launcher from those of an
// application. A role over such a component is a bundled role, under whatever name it is declared.
template <class T> inline constexpr bool of_the_launcher = false;

struct RoleAccess;

}  // namespace detail

// Role is a role that an application declares: a component that is started from the command line
// under the name of its descriptor.
//
//     roles::task<Migration>(roles::Descriptor{.id = "migrate"})
//     roles::service<ApiServer>(api_role()).named("public")
//
// The component is bound in the module of the application in the ordinary way, also under several
// conditions; the role says which key it is, and what the launcher needs to know to start it. A
// Role is a value: named returns a new one.
class Role {
  public:
    constexpr const Descriptor& descriptor() const noexcept { return descriptor_; }
    constexpr Kind kind() const noexcept { return kind_; }
    // key is the key of the component that is the role.
    constexpr const Key& key() const noexcept { return key_; }
    // origin is where the role was declared.
    constexpr const std::source_location& origin() const noexcept { return origin_; }
    // bundled tells the roles of this library from those of the application: it is true for a
    // role whose component comes with the launcher, see bundled().
    constexpr bool bundled() const noexcept { return bundled_; }

    // named makes the role the component of its type with the given name.
    constexpr Role named(std::string_view name) const {
        Role out = *this;
        out.key_ = key_.named(name);
        return out;
    }

    // to_string renders the role as "name, kind key, defined at position".
    constexpr std::string to_string() const {
        return descriptor_.id + ", " + detail::text(roles::to_string(kind_)) + " " + key_.to_string() +
               ", defined at " + detail::describe_origin(origin_);
    }

  private:
    friend struct detail::RoleAccess;

    constexpr Role(Descriptor descriptor, Kind kind, Key key, std::source_location origin, bool bundled,
                   detail::RoleOps ops)
        : descriptor_(std::move(descriptor)), kind_(kind), key_(std::move(key)), origin_(origin), bundled_(bundled),
          ops_(ops) {}

    Descriptor descriptor_;
    Kind kind_;
    Key key_;
    std::source_location origin_;
    bool bundled_;
    detail::RoleOps ops_;
};

namespace detail {

// RoleAccess is how the launcher reaches what a role knows about its component.
struct RoleAccess {
    static constexpr Role make(Descriptor descriptor, Kind kind, Key key, std::source_location origin, bool bundled,
                               RoleOps ops) {
        return Role(std::move(descriptor), kind, std::move(key), origin, bundled, ops);
    }
    static constexpr const RoleOps& ops(const Role& role) noexcept { return role.ops_; }
};

template <class T, class Entry> constexpr Module entry_of(const Role& role, const std::vector<Choice>& condition) {
    const std::source_location origin = role.origin();
    const Functoid<T&> component =
        role.key().name.empty() ? identity<T>(origin) : identity<T>(role.key().name.view(), origin);
    auto entry = component.map([id = role.descriptor().id](T& started) {
        return Entry{id, std::addressof(started), &start_role<T>};
    });
    auto element = many<Entry>(origin).add(entry, origin);
    for (const Choice& choice : condition) {
        element = element.tagged(choice);
    }
    return module(element);
}

}  // namespace detail

// task declares a task: the component of type T is launched under the name of the descriptor.
template <class T>
constexpr Role task(Descriptor descriptor, std::source_location origin = std::source_location::current()) {
    static_assert(task_type<T>,
                  "dicxx: roles::task<T> needs a class T with a member function start(const "
                  "dicxx::cli::EntrypointArgs&) that returns nothing or a std::expected<void, E>; a start that "
                  "returns what stops it makes a service: declare it with roles::service<T>");
    return detail::RoleAccess::make(std::move(descriptor), Kind::task, key_of<T>(), origin, detail::of_the_launcher<T>,
                                    detail::RoleOps{&detail::component_of<T>, &detail::start_role<T>,
                                                    &detail::entry_of<T, detail::TaskEntry>});
}

// service declares a service; see task.
template <class T>
constexpr Role service(Descriptor descriptor, std::source_location origin = std::source_location::current()) {
    static_assert(service_type<T>,
                  "dicxx: roles::service<T> needs a class T with a member function start(const "
                  "dicxx::cli::EntrypointArgs&) that returns what stops the service: a dicxx::roles::Stop, a function "
                  "without parameters, or a std::expected of either; a start that returns nothing makes a task: "
                  "declare it with roles::task<T>");
    return detail::RoleAccess::make(std::move(descriptor), Kind::service, key_of<T>(), origin,
                                    detail::of_the_launcher<T>,
                                    detail::RoleOps{&detail::component_of<T>, &detail::start_role<T>,
                                                    &detail::entry_of<T, detail::ServiceEntry>});
}

// Roles are the roles that an application declares, in the order of their declaration. The value
// is built by a constexpr function, like the module beside which it stands:
//
//     constexpr roles::Roles shop_roles() {
//         return roles::Roles(roles::task<Migration>(migrate_role()), roles::service<ApiServer>(api_role()),
//                             roles::bundled());
//     }
//
// A role is identified by its name. Two declarations of one name for one key are one role, and
// the first of them counts; two components under one name, and one component under two names, are
// mistakes that every launch reports.
class Roles {
  public:
    constexpr Roles() = default;

    // Roles are made of roles and of other lists of roles, in the given order.
    template <class... Parts>
        requires(sizeof...(Parts) > 0) && ((std::same_as<Parts, Role> || std::same_as<Parts, Roles>) && ...)
    constexpr Roles(const Parts&... parts) {
        (add(parts), ...);
    }

    // declared returns the roles in the order of their declaration.
    constexpr const std::vector<Role>& declared() const noexcept { return declared_; }
    constexpr bool empty() const noexcept { return declared_.empty(); }
    constexpr std::size_t size() const noexcept { return declared_.size(); }

  private:
    constexpr void add(const Role& role) { declared_.push_back(role); }
    constexpr void add(const Roles& roles) {
        declared_.insert(declared_.end(), roles.declared_.begin(), roles.declared_.end());
    }

    std::vector<Role> declared_;
};

namespace detail {

// descriptor_defects tells what is wrong with a descriptor.
constexpr std::vector<std::string> descriptor_defects(const Descriptor& descriptor) {
    constexpr std::string_view blanks = " \t\n";
    std::vector<std::string> defects;
    const std::string& id = descriptor.id;
    if (id.empty()) {
        defects.push_back("a role needs a name: the id of its descriptor is empty");
    } else if (id.starts_with(':') || std::ranges::find_first_of(id, blanks) != id.end()) {
        defects.push_back("the role name " + quote(id) + " must not start with a colon or contain a space");
    }
    if (!descriptor.options.defects().empty()) {
        defects.push_back("the options of the role " + quote(id) + ": " + join(descriptor.options.defects(), "\n"));
    }
    return defects;
}

// Discovered are the roles of an application as the launcher sees them.
struct Discovered {
    // declared are the roles in the order of their declaration, each once.
    std::vector<Role> declared;
    // available are the same roles, sorted by name.
    std::vector<Role> available;
    // mistakes tells what is wrong with the declarations.
    std::vector<std::string> mistakes;
};

// discover lists the roles that an application declares and checks their declarations.
constexpr Discovered discover(const Roles& roles) {
    Discovered out;
    for (const Role& role : roles.declared()) {
        const std::vector<std::string> defects = descriptor_defects(role.descriptor());
        if (!defects.empty()) {
            out.mistakes.push_back("the role " + role.key().to_string() + " declared at " +
                                   describe_origin(role.origin()) + ": " + join(defects, "\n"));
            continue;
        }
        const auto first = std::ranges::find_if(
            out.declared, [&](const Role& known) { return known.descriptor().id == role.descriptor().id; });
        if (first != out.declared.end()) {
            if (first->key() != role.key()) {
                // Two components under one name would both be launched by it, or one of them
                // silently not at all.
                out.mistakes.push_back("role name clash: " + quote(role.descriptor().id) + " is declared by " +
                                       first->key().to_string() + " at " + describe_origin(first->origin()) +
                                       " and by " + role.key().to_string() + " at " + describe_origin(role.origin()) +
                                       "; every role needs a name of its own");
            }
            continue;
        }
        const auto same =
            std::ranges::find_if(out.declared, [&](const Role& known) { return known.key() == role.key(); });
        if (same != out.declared.end()) {
            // One component under two names would be started twice by a launch that names both.
            out.mistakes.push_back("the component " + role.key().to_string() + " is declared as the role " +
                                   quote(same->descriptor().id) + " at " + describe_origin(same->origin()) +
                                   " and as the role " + quote(role.descriptor().id) + " at " +
                                   describe_origin(role.origin()) +
                                   "; every role needs a component of its own, with a name if they are of one type");
            continue;
        }
        out.declared.push_back(role);
    }
    // sorted by name: the positions are sorted, so that no role is moved more than once
    std::vector<std::size_t> order(out.declared.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::ranges::sort(order, [&](std::size_t a, std::size_t b) {
        return out.declared[a].descriptor().id < out.declared[b].descriptor().id;
    });
    for (std::size_t position : order) {
        out.available.push_back(out.declared[position]);
    }
    return out;
}

}  // namespace detail

}  // namespace dicxx::roles
