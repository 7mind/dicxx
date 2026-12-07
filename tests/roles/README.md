# The tests of the role launcher, and where the tests of Gore went

The tests of this directory port the tests of the package `roles` of
[Gore](https://github.com/7mind/gore) (MIT licence, Copyright (c) 2026 Septimal Mind) at revision
`742f5ddd085f180423e81632705de8c88a2724f4`; `tests/cli/cli_test.cpp` ports those of its package
`cli`, and the tests of `examples/shop/launcher*` those of its example. This file says for every
Go test where it is, what changed on the way, and what could not be ported.

A case has the name of the Go test it ports, in lower case. `fixtures.hpp` has what the Go tests
share: the journal, the roles that record what they do, and the helpers that declare a role and
launch an application.

## What changes in every test

- A role is declared beside its binding: `task_role(journal, "t")` returns the binding and the
  role, and `app_of(...)` sorts them into `App::module` and `App::roles`. In Gore the binding is
  the role.
- A type prints as the compiler prints it, and a position names the C++ file: `fixtures::Task@t`,
  `roles/fixtures.hpp:12`, where Gore has `*roles_test.task@t` and `roles/roles_test.go:12`.
- Where Gore asks `errors.Is` or `errors.As`, the test asks the `LaunchError` for the cause of a
  type and looks at it.
- A panic is an exception here. The message has no "panic: " in it, and there is no stack.
- A context is a `std::stop_token`. Nothing is stopped or released "with a context".

## `roles/roles_test.go` in `roles_test.cpp`

| Go test | Fate |
| --- | --- |
| `TestStartRoles`, `TestOrderAndArguments`, `TestRoleReadsItsOptions`, `TestRequiredRoles` | ported |
| `TestRejectedCommandLines` | ported; also checks that a refused command line logs nothing |
| `TestRoleNameClash` | ported; the second half has one role over two conditional bindings, and a role that is declared twice |
| `TestDescriptorMistakes` | ported; the message names the field as it is spelt here: `the id of its descriptor is empty` |
| `TestActivation`, `TestActivationMistakes` | ported |
| `TestLogOptions` | ported; a reader of JSON that the test brings (`json.hpp`) stands in for `encoding/json` |
| `TestLoggerComponent` | ported for `roles::Logger`, which is what the launcher provides instead of `*slog.Logger` |
| `TestLauncherComponents` | ported; also takes the `std::stop_token`, which is a component here |
| `TestOriginOfARole` | ported for the positions of the role declarations: a role is not a binding here |
| `TestServicesRunUntilTheContextEnds` | ported as `services_run_until_the_stop_is_requested`. Not portable: that the stop function and the release run with a context that has not ended. Neither takes a context |
| `TestShutdownInitiator` | ported; a cause is a text |
| `TestInterruptedBeforeTheWorkIsDone` | ported; the messages have no `context canceled` at their end, and the launch that was stopped before it began ends with `interrupted before anything was constructed` |
| `TestFailures` | ported |
| `TestRunAll`, `TestRunAllWithConditionsAndFailures` | ported |
| `TestHelp` | ported; the help is the same text, byte for byte |
| `TestBundledRolesAreOptIn` | ported |
| `TestOverridingARole` | first half ported. Not portable: "replaced by a plain binding, the component is no longer a role". That follows from the annotation on Gore's binding; here the role stays, and the test asserts that the replaced component runs |
| `TestAnAppIsAValue` | ported |

Without a counterpart in Gore: `a_role_without_a_component` (cannot be written there),
`one_component_is_one_role` (refuses what Gore accepts: see "Differences from Gore" in
`docs/roles.md`), `a_bundled_role_under_another_name` (the components of Gore's bundled roles are
not exported), `the_stop_token_is_a_component`, `stop`, `a_shutdown_initiator_of_its_own`,
`log_levels_and_formats`.

## `roles/check_test.go` and the examples

| Go test | Where | Fate |
| --- | --- | --- |
| `TestCheck` | `check_test.cpp` | ported; the path of the failure starts at the role of the application, because its roots come before those of the bundled roles |
| `TestCheckRefusesWhatItCannotUnderstand` | `check_test.cpp` | ported; a refusal is in `Report::invalid_options` |
| `TestCheckFindsBindingsThatAreNeverUsed` | `check_test.cpp` | ported |
| `TestTheExampleIsWired` | `docs_test.cpp`, `the_example_is_wired` | ported, at run time and in a `static_assert` |
| `Example` | `docs_test.cpp`, `example` | ported; the components print to `roles::Output`, so that the test can compare |
| `ExampleApp_Check` | `check_test.cpp`, `example_app_check` | ported |
| `ExampleShutdownInitiator` | `docs_test.cpp`, `example_shutdown_initiator` | ported |

Without a counterpart in Gore: `the_static_check_is_the_check` and the static assertions above it,
`the_selected_roles_are_verified_together`, `the_example_refuses_what_its_roles_refuse`, the tests
of `main_test.cpp` (Gore tests its `Main` only through the program of its example), and the
programs of `fail/`, which must not compile.

## `examples/shop/launcher_test.go` and `examples/shop/cmd/shop/main_test.go`

| Go test | Where | Fate |
| --- | --- | --- |
| `TestWiring`, `TestSeed`, `TestProvidedScene`, `TestCommandLineMistakes`, `TestAllTasks` | `examples/shop/launcher_test.cpp` | ported |
| `TestHealth` | `examples/shop/launcher_test.cpp` | ported; the test plays the payment service with the HTTP server of the example. The shop of this repository reports `the payment service answered 500`, without the words of the status |
| `TestHelp` | `examples/shop/launcher_test.cpp` | ported; the whole text is also compared with `launcher_help.txt`, which is the text that Gore's program prints |
| `TestSeedServeAndSignal` | `examples/shop/launcher_process_test.cpp`, one case per signal | ported; the build of the program is the business of CMake, and an order is kept in `seed-1.order` |
| `TestExitStatus` | `examples/shop/launcher_process_test.cpp` | ported |

## `cli/cli_test.go` in `tests/cli/cli_test.cpp`

| Go test | Fate |
| --- | --- |
| `TestUpstreamCliParserTest`, `TestParseRules`, `TestCorpus`, `TestHelpIsUpstreamsByteForByte`, `TestHelpColors`, `TestParserDefMistakes`, `TestCheck` | ported |
| `TestDuplicatedRoles` | ported; the arguments that were parsed all the same are in the error |
| `TestParserDef` | ported. Not portable: that `Enumerate` returns a copy (here it returns a reference to a constant), and what a nil definition does (the default `ParserDef` declares nothing, and `cli::flag` declares an option without a definition) |

Without a counterpart in Gore: `parse_takes_any_range_of_texts`, `example_of_the_format`,
`quoting`, and three functions that parse, check and render inside a `static_assert`.
