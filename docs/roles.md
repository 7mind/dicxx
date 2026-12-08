# Roles and the launcher

`dicxx::roles` runs an application that has several entrypoints and lets every launch choose which
of them to run. `dicxx::cli` parses the command line that makes the choice. Together they are the
counterpart of the role launcher of distage-framework (`RoleAppMain`), ported from the packages
`roles` and `cli` of Gore, the Go port of distage. This document is written after `docs/roles.md`
of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal Mind) at revision
`742f5dd`; the differences from Gore are listed at the end.

Neither is part of `dicxx/dicxx.hpp`: an application that launches roles includes
`dicxx/roles/roles.hpp`, which brings `dicxx/cli/cli.hpp` with it. Both are built on the public
interface of the library, as an application is: `module`, `make`, `many`, `Injector`, `plan`,
`verify`, `Locator`. Of what is internal to the library they use only the helpers that render
texts, positions and errors.

The code in this document is the content of the files in `tests/roles/doc/`, word for word. The
build checks that (the test `docs.roles.quotes`), compiles the pieces into
`tests/roles/docs_test.cpp` and into the program `tests/roles/doc/program.cpp`, and runs both (the
tests `test_roles_docs` and `roles.doc.program`). The application that the code builds is that of
`roles/example_test.go` of Gore.

## Roles

A role is a component that is started from the command line. There are two kinds, and both are
ordinary classes: nothing is derived from, and the class says what it is by what its member
function `start` returns.

- A **task** does its work and ends: a migration, a report. `start` returns nothing, or a
  `std::expected<void, E>` whose error ends the launch.
- A **service** keeps running until the application is stopped: a server, a consumer. `start`
  returns once the service runs, and what it returns stops the service: a `roles::Stop`, or a
  `std::expected<roles::Stop, E>`. What takes long belongs in a thread. A service with nothing to
  stop returns an empty `Stop`.

`start` takes the arguments that followed the name of the role on the command line. `E` is any
type that a provider may return as an error; the launcher describes it as the library describes
the error of a provider. What a role throws is caught and reported like an error that it returned.

A class that the library constructs says with the member alias `dicxx_inject` which constructor
receives components. Without static reflection the library reads no constructor that is not
declared to it, unless the macro `DICXX_CONSTRUCTOR_DETECTION` asks it to look for one; with static
reflection the alias is optional ([api.md](api.md), "One source for both frontends"). The build
compiles the code of this document as a user compiles it, without the macro.

```cpp
// A component that both roles use.
struct Database {
    std::string name;
};

// Postgres is the database of production: it connects when it is made and disconnects when it
// ends.
class Postgres : public Database {
  public:
    using dicxx_inject = void(dicxx::roles::Output);

    explicit Postgres(dicxx::roles::Output out) : Database{"postgres"}, out_(out) {
        out_.print("connect to postgres\n");
    }
    ~Postgres() { out_.print("disconnect from postgres\n"); }
    Postgres(const Postgres&) = delete;
    Postgres& operator=(const Postgres&) = delete;

  private:
    dicxx::roles::Output out_;
};

// Migrate is a task: start does the work and returns.
class Migrate {
  public:
    using dicxx_inject = void(Database&, dicxx::roles::Output);

    Migrate(Database& database, dicxx::roles::Output out) : database_(database), out_(out) {}

    std::expected<void, std::string> start(const dicxx::cli::EntrypointArgs& args) {
        if (args.free_args.size() != 1) {
            return std::unexpected("one version expected");
        }
        out_.print("migrate " + database_.name + " to version " + args.free_args[0] + "\n");
        return {};
    }

  private:
    Database& database_;
    dicxx::roles::Output out_;
};

// The option of the role :api. The function that declares it is also what reads it.
constexpr dicxx::cli::ArgDef listen() {
    return dicxx::cli::arg("listen", "l", "the address to listen on", "<host:port>");
}

// Api is a service: start returns once the service runs, with what stops it.
class Api {
  public:
    using dicxx_inject = void(Database&, dicxx::roles::Output);

    Api(Database& database, dicxx::roles::Output out) : database_(database), out_(out) {}

    std::expected<dicxx::roles::Stop, std::string> start(const dicxx::cli::EntrypointArgs& args) {
        const auto address = args.find_value(listen());
        if (!address.has_value()) {
            return std::unexpected("no address to listen on: give --listen");
        }
        out_.print("serve " + database_.name + " on " + address->value + "\n");
        return dicxx::roles::Stop([out = out_] { out.print("stop serving\n"); });
    }

  private:
    Database& database_;
    dicxx::roles::Output out_;
};
```

The concepts are `roles::task_type` and `roles::service_type`. A class is one or the other, never
both, and it is declared as what it is: `roles::task<Api>(...)` does not compile, and the compiler
says in the words of the library which of the two the class is.

## Declaring roles

The component of a role is bound in the module of the application like any other component. The
role itself is a value that stands beside the module: `roles::task<T>(descriptor)` or
`roles::service<T>(descriptor)`, collected into a `roles::Roles`. The descriptor names the role
and describes its command line: its options, whether it takes free arguments, and what the help
says about it. A function builds each of these values, as a function builds the module, so that
the compiler can evaluate them too.

```cpp
// The axis of the application, and the name that it has on the command line: "-u repo:prod".
enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }

// The module binds the components, those of the roles among them.
constexpr dicxx::Module shop_module() {
    using namespace dicxx;
    return module(make<Migrate>(), make<Api>(),
                  make<Database>().tagged(Repo::prod).from<Postgres>(),
                  make<Database>().tagged(Repo::dummy).from_value(Database{"memory"}));
}

// A descriptor names a role and describes its command line.
constexpr dicxx::roles::Descriptor migrate_role() {
    return {.id = "migrate", .doc = "bring the schema to a version", .free_args = true};
}
constexpr dicxx::roles::Descriptor api_role() {
    return {.id = "api", .doc = "serve the API", .options = dicxx::cli::options(listen())};
}

// The roles are declared beside the module.
constexpr dicxx::roles::Roles shop_roles() {
    using namespace dicxx;
    return roles::Roles(roles::task<Migrate>(migrate_role()), roles::service<Api>(api_role()),
                        roles::bundled());  // :help, :all-tasks, :all-roles
}

constexpr dicxx::roles::App shop() {
    return dicxx::roles::App{
        .name = "shop",
        .module = shop_module(),
        .roles = shop_roles(),
        .default_activation = dicxx::Activation{Repo::dummy},
    };
}
```

- A role is identified by its name. Two components under one name are a mistake that every launch
  reports, with the positions of both declarations; so is one component under two names, which a
  launch that names both would start twice.
- The component of a role may be bound under several conditions, like any component. It is one
  role, and the activation decides which binding makes it. A role that is declared twice for the
  same component is one role too.
- A role whose component has a name says so: `roles::task<Migrate>(d).named("nightly")`.
- A role knows the key of its component, its descriptor, its kind, the position of its
  declaration and how to start its component from a locator. `Role::to_string` renders it as
  `migrate, task Migrate, defined at shop/roles.cpp:12`.
- A role whose component nothing binds is a hole that planning reports when the role is launched,
  and that the check below finds before.

`roles::App` has what an application sets: `name` and `version` for the log and the help,
`module`, `roles`, `default_activation` for the axes that the command line leaves open,
`required_roles` that every launch runs after those of the command line, and `options` of the
application itself.

## Launching

```cpp
int main(int argc, char** argv) { return dicxx::roles::main(shop(), argc, argv); }
```

`roles::main` launches the roles that the command line of the process names and returns the exit
status: 0, or 1 after the error was printed to the standard error. What the roles print goes to
the standard output and the log of the launcher to the standard error, so the output of a task can
be piped.

SIGINT and SIGTERM ask the application to stop. After the first signal the two signals have again
the effect that they had before the launch, so a second one ends the process at once. The handler
writes one byte to a pipe; a thread reads the pipe and requests the stop. The launcher keeps no
other mutable state of the program than what the handler needs: the descriptor of the pipe and the
count of handlers at work, both atomic integers. `roles::main` needs POSIX
(`dicxx/roles/main.hpp`); the other headers of the two libraries are standard C++.

A test launches the application as a user does, without a process: `App::run` takes the command
line, a `std::stop_token` that requests the stop, and the streams it writes to.

```cpp
std::ostringstream out;
std::ostringstream log;
const auto launched = shop().run({"-u", "repo:prod", ":migrate", "42", ":api", "--listen=:8080"}, std::stop_token(),
                                 dicxx::roles::RunOptions{.out = out, .log = log, .exit_immediately = true});
```

`out` then holds

```text
connect to postgres
migrate postgres to version 42
serve postgres on :8080
stop serving
disconnect from postgres
```

`exit_immediately` stops the services as soon as all of them have started; without it a launch
with services returns when the stop is requested. `run` returns
`std::expected<void, roles::LaunchError>`. A `LaunchError` has a part for everything that went
wrong, each with its message and, for a caller that wants more than text, its cause: the
`PlanningError`, the `ProvisioningError`, the `ReleaseError`, or the `Failure` that holds what a
role returned as an error or threw.

An `App` is a value. Running it does not change it, and the same value can be launched again, also
from several threads at once.

## The command line

```text
program [options of the application] :role [options of the role] [-- free arguments] :role ...
```

| Token | Meaning |
| --- | --- |
| `:name` | starts the section of the role `name`; before the first one come the options of the application |
| `--name=value`, `-name value` | an option with a value |
| `--name`, `-name` | a flag |
| `--` | what follows, up to the next `:name`, are free arguments |
| anything else | a free argument, or the value of the option before it |

The grammar and the parser are those of the distage role launcher: `tests/cli` replays 34,425
command lines that the released Scala parser answered, and `dicxx::cli::parse` gives the same
answer to each. Two consequences of the grammar deserve to be known: `:name` starts a role even
after `--`, and a flag that is followed by a plain word takes the word as its value, so a flag
before free arguments needs `--` after it.

The launcher has three options:

| Option | Meaning |
| --- | --- |
| `-u axis:choice`, `--use=axis:choice` | selects a choice on an axis of the application; repeatable |
| `-ll level`, `--log-level-root=level` | the level of the log: `trace`, `debug`, `info` (the default), `warn`, `error`, `critical` |
| `-lf format`, `--log-format=format` | the format of the log: `text` (the default) or `json` |

An application adds options of its own with `App::options`, and a role declares its options and
whether it takes free arguments in its descriptor. Options are declared with `cli::arg` and
`cli::flag` and collected with `cli::options`; the function that declares an option is what the
code that reads it calls, as `listen()` above.

A command line is refused, before anything is constructed, when

- it names a role twice, or a role that the application does not have;
- it names no role, and the application requires none;
- it has an option that nobody declared, a value for a flag, an option without its value, or free
  arguments for a role that takes none;
- a choice of `-u` is malformed, names an unknown axis or an unknown choice, or contradicts another
  choice on the same axis;
- the level or the format of the log is unknown.

The message names the role concerned and lists the roles or the choices there are.

## What a launch does

`App::run` does the following, in this order.

1. It parses the command line and checks it as described above. The roles of
   `App::required_roles` are added after those of the command line; a role that the command line
   names too is launched once, with the arguments from there.
2. It builds the activation: `App::default_activation`, with every choice of `-u` replacing the
   default on its axis.
3. It plans the roles of the launch as the roots of one plan, under that activation. What several
   roles need exists once; what none of them needs is not planned and not constructed. A plan that
   cannot be made ends the launch with the planning error, which lists every defect.
4. It constructs the components of the plan, the roles among them.
5. It runs the tasks, one after another, in the order of the command line.
6. It starts the services, in the order of the command line. A launch without services ends here.
7. It waits until the stop is requested through the token or a component asks for the end through
   the `ShutdownInitiator`.
8. It stops the services in the reverse order of their start.
9. It ends the components, in the reverse order of their construction.

Tasks come before services whatever the order on the command line: `:api :migrate` migrates first.

What happens when something fails:

| Failure | What the launcher does | `run` returns |
| --- | --- | --- |
| The stop was requested before step 4 | constructs nothing | `interrupted before anything was constructed` |
| A constructor fails or throws (step 4) | ends what was constructed | the `ProvisioningError`, with the key and the binding |
| A task fails or throws (step 5) | runs no further task, starts no service, ends the components | `the task :name failed: ...` |
| The stop is requested between two tasks | the same | `interrupted before the task :name` |
| A service fails to start or throws (step 6) | starts no further service, stops those that run, ends the components | `the service :name failed to start: ...` |
| The stop is requested while services start | starts no further service, stops those that run, ends the components | nothing: this is the normal end |
| A service fails to stop or throws (step 8) | stops the others all the same, ends the components | `the service :name failed to stop: ...`, for every such service |
| The end of a component throws (step 9) | ends the others all the same | `release of key: ...`, for every such component |
| `initiate(cause)` with a cause | steps 8 and 9 | the cause |

Several failures of one launch are the parts of one `LaunchError`.

## What the launcher provides

The launcher adds these components to the module of the application. A binding of the application
for the same key replaces the launcher's.

| Key | Content |
| --- | --- |
| `cli::RoleAppArgs` | the parsed command line, with the options of the application in `global_parameters` |
| `roles::Info` | the roles of the application and those of this launch |
| `roles::ActivationInfo` | the axes of the application with their choices |
| `roles::AppInfo` | the name and the version of the application |
| `roles::ShutdownInitiator` | ends the application from the inside |
| `roles::Logger` | the logger that `-ll` and `-lf` configure, which the launcher itself logs with |
| `roles::Output` | where roles print what they are asked for; the standard output in a program |
| `cli::ParserSchema` | the description of the command line that `:help` prints |
| `std::stop_token` | the request to stop: a task that takes long asks it between its steps |

`roles::Logger` is the small logger of the launcher and not a logging framework. It writes one line
per record, in the form of the structured logger of the Go standard library, which Gore uses:

```text
time=2026-12-07T19:34:04.259Z level=INFO msg="Task finished" task=seed
{"time":"2026-12-07T19:34:04.259Z","level":"INFO","msg":"Task finished","task":"seed"}
```

The time is in UTC. A record is written as a whole and handed on at once, with
`roles::write_whole`, so several threads may log at once. With the standard library of GCC that is
a `std::osyncstream`; with that of LLVM, whose `std::osyncstream` is experimental and does not
flush, the library does the same itself. An application with a logger of its own binds its own:
the launcher keeps logging with `roles::Logger`, and `Logger::stream()` tells the application
where that log goes. What is written there line by line with `roles::write_whole` does not mix
with the log (`examples/shop/launcher.hpp` sends the lines of the shop's logger there in that
way).

## Bundled roles

`roles::bundled()` returns three roles for an application to declare among its own. Their
components are bound by the launcher.

| Role | What it does |
| --- | --- |
| `:help` | prints the options of the launcher and of the application, every role with its options, and the axes with their choices |
| `:all-tasks` | runs every task of the application, in the order of their declaration |
| `:all-roles` | starts every service of the application, in the order of their declaration, and stops them in reverse |

`:all-tasks` and `:all-roles` hand their own arguments to every role they run, without comparing
them with what the role declares. As they declare no options themselves, only free arguments can be
handed on. A role that the command line names as well runs twice. The bundled roles are not among
the roles that `:all-tasks` and `:all-roles` run.

A role is among "all tasks" under an activation when the activation gives it a component: a role
whose component is bound only under `repo:dummy` is left out under `repo:prod`. With the axis open
it cannot be said which roles there are, and planning says so.

An application that wants only one of the three, or another name for it, declares that role itself
over the component of the launcher: `roles::task<roles::Help>(d)`, `roles::task<roles::RunAllTasks>(d)`,
`roles::service<roles::RunAllRoles>(d)`. Such a role is a bundled role under whatever name `d`
gives it.

## Ending from the inside

A component ends the application through the `ShutdownInitiator`, which is a handle that may be
copied and kept by a thread:

```cpp
// Worker is a service that does its work in a thread and then asks the application to end.
class Worker {
  public:
    using dicxx_inject = void(dicxx::roles::ShutdownInitiator, dicxx::roles::Output);

    Worker(dicxx::roles::ShutdownInitiator shutdown, dicxx::roles::Output out) : shutdown_(shutdown), out_(out) {}

    dicxx::roles::Stop start(const dicxx::cli::EntrypointArgs&) {
        thread_ = std::jthread([this] {
            out_.print("work\n");
            shutdown_.initiate();  // done: the application may end
        });
        return dicxx::roles::Stop([this] {
            thread_.join();
            out_.print("stop\n");
        });
    }

  private:
    dicxx::roles::ShutdownInitiator shutdown_;
    dicxx::roles::Output out_;
    std::jthread thread_;
};
```

The launcher stops waiting, stops the services and ends the components, as it does when the stop
is requested from outside. `initiate(cause)` with a text makes the launch fail with that text.
Only the first call counts. Asked for by a task, the end comes after the services have started:
they are stopped at once.

## Checking the wiring

`App::check` verifies, without constructing anything, that the roles can be assembled under every
activation. `roles::check_static` does the same inside the compiler:

```cpp
constexpr dicxx::StaticReport wiring = dicxx::roles::check_static(shop, dicxx::roles::CheckConfig{});
static_assert(wiring.ok, wiring.message);
```

A program with a role that cannot be assembled under some activation does not compile, and the
message is the report (`tests/roles/fail/unassemblable_role.cpp` is such a program):

```text
static assertion failed: verification failed: 1 failure, 0 unused bindings

missing binding: shop::Dsn
    path: shop::Migrate -> shop::Storage -> shop::Dsn
    needed by:
        make shop::Storage {repo:prod} := shop::Postgres(shop::Dsn) -> shop::Postgres (fail/unassemblable_role.cpp:47)
    under: repo:prod
    counterexample: repo:prod
```

At run time, in a test, the same check returns the `dicxx::Report` of the verification:

```cpp
const dicxx::Report report = shop().check(dicxx::roles::CheckConfig{
    .roles = "* -all-roles",               // every role but one
    .exclude_activations = "repo:dummy",   // nothing with the dummy repository
});
```

| Field of `CheckConfig` | Syntax |
| --- | --- |
| `roles` | `*` or empty: all roles. `role1 role2`: these. `* -role1 -role2`: all but these. |
| `exclude_activations` | combinations separated by `\|`; the choices of one combination separated by blanks. A combination of several choices forbids them together, not each of them. |
| `options` | a `dicxx::Verification`: keys that the surroundings provide, combinations excluded as choices (`exclude(Repo::dummy)`), the budgets, `allow_unused()`, and further roots |

The syntax of the two texts is that of upstream's `PlanCheckConfig`. A selection or an exclusion
that cannot be understood, and mistakes in the declaration of roles or options, make a report
that did not run, which is not a success. The default activation and the required roles play no
part: every activation is checked.

### What the check proves

The check builds the module that a launch plans: what the launcher provides (the table above, the
components of the bundled roles and the sets of all tasks and of all services), overridden by the
module of the application. It then calls `dicxx::verify` on that module with

- the keys of **all selected roles together** as the roots of one verification, and
- **every permitted activation**: every combination of one choice on each axis of the module,
  except the combinations that the configuration excludes.

A report that is ok says: planning those roots succeeds under each of those activations, and no
binding of a key that the roles need is never selected.

That covers every launch that names **a subset of the selected roles** under a permitted
activation with a choice on every axis. Such a launch plans the same module for fewer roots.
Planning walks from the roots: the keys that it reaches from a part of the roots are among those
that it reaches from all of them under the same activation, and which binding a key gets under an
activation does not depend on the roots. Everything planning can report (a missing binding,
conflicting bindings, a condition on an axis without a choice, a modification without a binding, a
cycle) is a defect of a key that was reached. So a defect that the launch would meet is one that
the verification of all the roles under the same activation meets too; when the check found none,
the launch gets its plan. The required roles of an application are covered when they are among
the selected ones.

### What the check does not cover

- **Activations that leave an axis open.** The check concerns activations with a choice on every
  axis. A launch whose default activation and `-u` options leave an axis open can fail to plan
  where every completion would succeed, because a decision may depend on the open axis; the
  launcher warns that some axes have no choice. An application that gives every axis a default
  stays inside what was checked.
- **What was left out.** Roles outside the selection and activations inside the exclusions are not
  looked at.
- **Provided keys.** A key that the options name as provided is taken as given. A launch has no
  surroundings that could give it: the application has to bind the key by the time it launches.
- **Another application.** `check_static(shop, ...)` checks the value that `shop()` returns. A
  program that launches a value with another module or other roles has not checked it.
- **What happens after planning.** A constructor that fails, the value of an option (a directory
  that does not exist, a port that is taken), a task that fails, a service that does not start.
  The command line of a launch is not part of the check either: it is refused or accepted before
  planning.
- **A verification that did not finish.** When a budget is exhausted the report is incomplete,
  which is not a success. Inside the compiler the limit on the operations of one constant
  evaluation applies as well (`docs/compiler-support.md`): the check of `examples/shop/launcher.hpp`
  (six roles over three axes) needs about 10 million of the 33.5 million operations that GCC 16.2.0
  allows by default. Its translation unit compiles with `-fconstexpr-ops-limit=11000000` and not
  with `9000000`, measured on 7 December 2026.

The check is stricter than a single launch: a defect of one role under one activation fails the
check of all of them. The selection and the exclusions are how an application says what it does
not support.

## Differences from Gore

| | Gore | Here | Why |
| --- | --- | --- | --- |
| Declaring a role | `roles.MakeTask[T](d)` returns the binding of the component, with an annotation that marks it | `roles::task<T>(d)` is a value beside the module; the component is bound in the ordinary way | bindings carry no annotations here, and a value of its own can be read by the compiler |
| A binding that replaces the binding of a role | the component is no longer a role unless the new binding is declared as one | the role stays a role, whatever binds its component | the declaration is not on the binding |
| A role without a component | cannot be written | planning reports the missing binding, for the role and for `:all-tasks` or `:all-roles`; the check finds it | the same reason |
| One component under two names | accepted where two conditional bindings of one key have different descriptors: either name launches the binding that the activation selects, and `:all-tasks` runs it once | a mistake of the declaration, reported by every launch and by the check | a role here names a component, not one of its bindings, so it cannot say under which condition a name holds; and a role that forgets the name of its component would run the component of another role without a word |
| The bundled roles | come with `roles.Bundled`, all three, under their names; their components are not exported | `roles::bundled()` declares the three, and an application may declare one of them itself, under a name of its choice | the components are classes that an application can name |
| What a role is | the interfaces `Task` and `Service` | the concepts `task_type` and `service_type` | a role derives from nothing |
| The request to stop, for a role | the `context.Context` that `Start` receives | the component `std::stop_token` | `start` takes the arguments of the role and nothing else; a role that wants the token asks for it like for any component |
| What a service returns | a `distage.Release`, a function of a context that may be nil | a `roles::Stop`, made from a function that returns nothing or a `std::expected<void, E>`; empty when there is nothing to stop | stopping takes no context: nothing here has one |
| Errors of a role | `error`; a panic is recovered and reported with its stack | `std::expected`; an exception is caught and kept as `std::exception_ptr`, without a stack | errors are values everywhere in this library, and a caught exception has no stack to show |
| The result of a launch | one `error` that joins the failures | `std::expected<void, LaunchError>` with a part per failure and the cause of each | the same information, typed |
| A stop that was requested before the launch | provisioning ends with the error of the context | `interrupted before anything was constructed`, before provisioning | provisioning has no cancellation here |
| `ShutdownInitiator` | an interface, `Initiate(cause error)` | a handle with `initiate()` and `initiate(text)`; one made by default is connected to no launcher and remembers that it was asked | a role can be tested with one of its own |
| The logger | `*slog.Logger` | `roles::Logger`, with lines of the same form | the brief of the port: no logging framework |
| The time of a log line | the local time with its offset; milliseconds in the text form, nanoseconds in the JSON form | UTC with milliseconds, in both forms | the standard library gives the time in UTC without a database of time zones |
| Options of a launch | `WithOutput`, `ExitImmediately` | the fields of `RunOptions`, which a caller always gives | no implicit standard streams outside `roles::main` |
| `Main` | ends the process | `roles::main` returns the exit status | `main` returns |
| The check | `App.Check` in a test | `App::check` in a test, and `check_static` in a `static_assert` | everything that the check reads is `constexpr` |
| The roots of the check | in the order of the names | the roles of the application before the bundled ones | a failure is reported with the path from the first root that reaches it: `Migrate -> Storage -> Dsn` says more than a path through the set of all tasks |
| Exclusions that forbid every activation | pass | the report is vacuous, which is not a success | the rule of `dicxx::verify` |
| Declaring options | `ParserDef` is built up by calls on a package-level variable; a nil definition declares nothing | `cli::options(...)` returns a value; the default `ParserDef` declares nothing | no mutable globals, and the value can be read by the compiler |
| The parser and a role that is named twice | the arguments are returned beside the error | the error carries them: `DuplicatedRolesError::parsed` | `std::expected` has either |

The same as in Gore, and through it as upstream: the grammar of the command line and its parse
results, the layout of the help text, the three options of the launcher, the bundled roles and
their names, tasks before services, each in the order of the command line, the reverse order of
stopping, the messages that refuse a command line, and the exit status 1 after a failure.
Undeclared options and unaccepted free arguments are errors, as in Gore and unlike upstream, which
ignores them.

## Limits

- `roles::main` needs POSIX signals and pipes. The signals of a process are one resource, so a
  process runs one `roles::main` at a time; `App::run` has no such limit.
- There are no configuration files: an application declares options of its command line and binds
  components that read them from `cli::RoleAppArgs`.
- An option cannot be declared as required or as repeatable: a role reads the first value with
  `find_value` or all of them with `find_values`.
- `:all-tasks` and `:all-roles` do not check the arguments they hand on.
- The recorded command lines are built from 24 ASCII tokens. The parser handles other arguments by
  the same rules, but no recording shows that upstream agrees on them.
- The launcher could not be compared with the Scala implementation by recording, as the parser
  was; its tests are those of Gore, ported.
- GCC 16.2.0 refuses, during constant evaluation, a `const` local variable of an aggregate type
  that is initialized with braces and has a short text in it, an empty one too:
  `const roles::Descriptor d{.id = "api"};` inside a function that a `static_assert` evaluates
  stops with "modifying a const object". Without `const`, or returned from a function as above, the
  same value is accepted. This is not particular to the types of this library.
