// The tests of planning: which bindings an activation selects and what is pruned, the examples of
// the activation rule, the order of steps, sets and modifications in plans, imports from a parent
// locator, every kind of planning error with its path and its bindings, the refusal of faulty
// input, rendering, determinism, and roots as a set.
//
// A port of planner_test.go of Gore (github.com/7mind/gore, MIT licence) at revision 742f5dd,
// except TestCorpusThroughThePublicAPI. Every test names the Go test it comes from. Where a whole
// text is expected, it is what Gore prints for the same module, with the names of the types and
// of the functions of this file, a provider rendered as "name(parameters) -> result", a
// modification that changes its component in place and so produces nothing, and "(@)" for a
// position.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <initializer_list>
#include <random>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/module_fixtures.hpp"
#include "core/module_support.hpp"
#include "dicxx/dicxx.hpp"

// The providers of the planned modules. Planning works on declarations alone: none of them runs.
namespace wiring {

int constructors_run = 0;

std::string never() {
    ++constructors_run;
    return {};
}

std::string from_one(const std::string&) {
    ++constructors_run;
    return {};
}

fixtures::Logger no_logger() {
    ++constructors_run;
    return {};
}

fixtures::PgRepo dummy_repo() {
    ++constructors_run;
    return fixtures::PgRepo(fixtures::Dsn{});
}

int from_missing(const double&) {
    ++constructors_run;
    return 0;
}

int one() {
    ++constructors_run;
    return 1;
}

void keep(std::string&) { ++constructors_run; }

void append(std::string&, const std::string&) { ++constructors_run; }

void keep_service(fixtures::Service&) { ++constructors_run; }

int count(fixtures::Service&, const dicxx::Set<fixtures::Plugin>&) {
    ++constructors_run;
    return 0;
}

int measure(const dicxx::Set<std::string>&, const std::string&) {
    ++constructors_run;
    return 0;
}

}  // namespace wiring

namespace {

using namespace dicxx;
using namespace fixtures;
using namespace support;

constexpr Key str(std::string_view name) { return key_of<std::string>(name); }
constexpr Key str_set(std::string_view name) { return key_of<Set<std::string>>(name); }

// bind binds the named string key to a constructor that must not run and that depends on the
// given named string keys.
constexpr BoundDsl<std::string> bind(std::string_view name, std::initializer_list<std::string_view> dependencies,
                                     std::source_location origin = std::source_location::current()) {
    std::vector<Key> keys;
    for (std::string_view dependency : dependencies) {
        keys.push_back(str(dependency));
    }
    return make<std::string>(origin).named(name).from(functoid<&wiring::never>(origin).add_dependencies(keys), origin);
}

// val binds the string key "k" to a value under a condition.
template <class... Choices> constexpr BoundDsl<std::string> val(std::string_view value, const Choices&... tags) {
    return make<std::string>().named("k").tagged(tags...).from_value(std::string(value));
}

Plan must_plan(const Module& module, const Activation& activation, const std::vector<Key>& roots,
               std::source_location where = std::source_location::current()) {
    const auto planned = Injector().plan(module, activation, roots);
    require(planned.has_value(), planned.has_value() ? std::string("planned") : "planning failed: " + planned.error().to_string(),
            where);
    return *planned;
}

std::vector<Issue> plan_issues(const Module& module, const Activation& activation, const std::vector<Key>& roots,
                               std::source_location where = std::source_location::current()) {
    const auto planned = Injector().plan(module, activation, roots);
    require(!planned.has_value(), "planning succeeded where issues were expected", where);
    require(planned.error().definition_errors.empty() && planned.error().activation_errors.empty(),
            "issues expected, got: " + planned.error().to_string(), where);
    return planned.error().issues;
}

constexpr std::string step_names(const Plan& planned) {
    std::vector<std::string> names;
    for (const Step& step : planned.steps()) {
        names.push_back(step.key.name.str());
    }
    return joined(names, " ");
}

// steps_summary lists the steps as "kind key", joined with "|".
constexpr std::string steps_summary(const Plan& planned) {
    std::vector<std::string> steps;
    for (const Step& step : planned.steps()) {
        std::string line(to_string(step.kind));
        steps.push_back(line + " " + step.key.to_string());
    }
    return joined(steps, "|");
}

// without_positions replaces the position at the end of every line, "(dir/file:line)", by "(@)".
constexpr std::string without_positions(std::string_view text) {
    constexpr std::string_view position_start = " (core/";
    std::string out;
    while (true) {
        const std::size_t end = text.find('\n');
        const std::string_view line = text.substr(0, end);
        const std::size_t at = line.rfind(position_start);
        if (at != std::string_view::npos && line.ends_with(")")) {
            out += line.substr(0, at);
            out += " (@)";
        } else {
            out += line;
        }
        if (end == std::string_view::npos) {
            return out;
        }
        out += '\n';
        text.remove_prefix(end + 1);
    }
}

// produced makes the roots of a module, for an injector to inherit.
Locator produced(const Module& module, const std::vector<Key>& roots, std::source_location where = std::source_location::current()) {
    const Plan planned = must_plan(module, Activation(), roots, where);
    auto locator = Injector().produce(planned);
    require(locator.has_value(), locator.has_value() ? std::string("produced") : locator.error().to_string(), where);
    return std::move(*locator);
}

// not_an_enumerator is a value that no enumeration of the fixtures has an enumerator for.
constexpr int not_an_enumerator = 7;

}  // namespace

// ---- plans ----

// TestPlanSelectsByActivationAndPrunes of planner_test.go.
TEST(a_plan_selects_by_activation_and_prunes) {
    const Module m = module(
        make<Repository>().tagged(Repo::prod).from<&new_pg_repo>(),
        make<Repository>().tagged(Repo::dummy).from<&wiring::dummy_repo>(),
        make<Dsn>().from_value(Dsn{"dsn"}),
        make<Logger>().from<&wiring::no_logger>(),
        make<Service>().from<&new_service>(),
        // never reached: neither its missing dependency nor its conflict matter
        make<int>().from<&wiring::from_missing>(),
        make<int>().from<&wiring::one>());
    const Plan prod = must_plan(m, Activation{Repo::prod}, roots<Service>());
    CHECK_EQ(steps_summary(prod), "make fixtures::Dsn|make fixtures::Repository|make fixtures::Logger|make fixtures::Service");
    const Step* repo = prod.step(key_of<Repository>());
    REQUIRE(repo != nullptr);
    REQUIRE(repo->binding.has_value());
    CHECK_EQ(tag_string(*repo->binding), "repo:prod");
    CHECK(*repo->binding == m.bindings()[0]);
    CHECK(repo->dependencies == std::vector<Key>({key_of<Dsn>()}));
    CHECK_EQ(prod.position(key_of<Repository>()), 1);
    // an unreached key is not in the plan
    CHECK(prod.step(key_of<int>()) == nullptr);
    CHECK_EQ(prod.position(key_of<int>()), -1);

    const Plan dummy = must_plan(m, Activation{Repo::dummy}, roots<Service>());
    // the dependency of the other branch is pruned
    CHECK(dummy.step(key_of<Dsn>()) == nullptr);
    CHECK_EQ(steps_summary(dummy), "make fixtures::Repository|make fixtures::Logger|make fixtures::Service");
    CHECK(*dummy.step(key_of<Repository>())->binding == m.bindings()[1]);

    CHECK_EQ(prod.activation().to_string(), "repo:prod");
    CHECK(prod.roots() == roots<Service>());
    CHECK(prod.imports().empty());
    // no roots: nothing to do
    const Plan empty = must_plan(m, Activation(), {});
    CHECK(empty.steps().empty());
    CHECK_EQ(empty.to_string(), "plan for  under the activation (empty)");

    // what an activation or the roots leave out fails where it is reached, and only there
    const std::vector<Issue> open = plan_issues(m, Activation(), roots<Service>());
    REQUIRE_EQ(open.size(), std::size_t{1});
    CHECK(open[0].kind == IssueKind::conflicting_bindings);
    CHECK(open[0].key == key_of<Repository>());
    const std::vector<Issue> reached = plan_issues(m, Activation{Repo::prod}, roots<int>());
    REQUIRE_EQ(reached.size(), std::size_t{1});
    CHECK(reached[0].kind == IssueKind::conflicting_bindings);
    CHECK(reached[0].key == key_of<int>());
    CHECK_EQ(wiring::constructors_run, 0);
}

// TestActivationRuleExamples of planner_test.go, transcribed there from upstream's AxisTest, and
// the rows of the table "Selecting the definition of a key" of Gore's docs/activation-semantics.md
// that the Go test does not have.
TEST(the_examples_of_the_activation_rule) {
    // chosen names the binding that makes the key: by the value it was given, or by the kind of the
    // issue that prevents a plan
    const auto chosen = [](const Module& m, const Activation& a,
                           std::source_location where = std::source_location::current()) -> std::string {
        const auto planned = Injector().plan(m, a, {str("k")});
        if (!planned.has_value()) {
            require(!planned.error().issues.empty(), "unexpected error " + planned.error().to_string(), where);
            return std::string(to_string(planned.error().issues[0].kind));
        }
        const Step* step = planned->step(str("k"));
        require(step != nullptr && step->binding.has_value(), "the plan has no step for the key", where);
        Produced<std::string> value(step->binding->provider(), {}, where);
        require(value.ok(), "the selected binding gives its value", where);
        return value.value();
    };
    const Choice prod = Repo::prod;
    const Choice dummy = Repo::dummy;
    const Choice real = World::real;
    const Choice mock = World::mock;

    // "choose between dependency implementations"
    const Module two = module(val("prod", prod), val("dummy", dummy));
    // "remove the sole existing implementation if the opposite axis is the current choice"
    const Module sole = module(val("prod", prod));
    // "should choose more specific binding" and the default beside a tagged one
    const Module def = module(val("default"), val("prod", prod));
    // "#1221: choose set elements with expected axis" in the form of plain bindings on two axes
    const Module both = module(val("prod", prod), val("prod+mock", prod, mock), val("dummy", dummy));
    const Module cross = module(val("prod", prod), val("mock", mock));
    // the rows of the table of docs/activation-semantics.md that are not among the above
    const Module conjunction = module(val("prod+mock", prod, mock));
    const Module four = module(val("prod", prod), val("dummy", dummy), val("real", real), val("mock", mock));
    const Module untagged = module(val("first"), val("second"));

    struct Example {
        std::string_view name;
        const Module& module;
        Activation activation;
        std::string_view want;
    };
    const std::vector<Example> examples{
        {"two/prod", two, Activation{prod}, "prod"},
        {"two/dummy", two, Activation{dummy}, "dummy"},
        {"two/unset", two, Activation(), "conflicting bindings"},
        {"sole/prod", sole, Activation{prod}, "prod"},
        {"sole/unset: the only candidate is taken while its axis is open", sole, Activation(), "prod"},
        {"sole/dummy", sole, Activation{dummy}, "missing binding"},
        {"default/prod: the tagged binding is more specific", def, Activation{prod}, "prod"},
        {"default/dummy", def, Activation{dummy}, "default"},
        {"default/unset: it is not known whether the tagged one applies", def, Activation(), "conflicting bindings"},
        {"both/prod+mock: the superset of tags wins", both, Activation{prod, mock}, "prod+mock"},
        {"both/prod+real", both, Activation{prod, real}, "prod"},
        {"both/prod: the axis of the more specific one is open", both, Activation{prod}, "conflicting bindings"},
        {"cross/prod+mock: neither includes the other", cross, Activation{prod, mock}, "conflicting bindings"},
        {"cross/prod+real", cross, Activation{prod, real}, "prod"},
        {"cross/dummy+mock", cross, Activation{dummy, mock}, "mock"},
        {"cross/dummy+real", cross, Activation{dummy, real}, "missing binding"},
        // docs/activation-semantics.md
        {"conjunction/unset: the only candidate, on two open axes", conjunction, Activation(), "prod+mock"},
        {"conjunction/prod: one of its axes is open", conjunction, Activation{prod}, "prod+mock"},
        {"conjunction/mock: the other one is open", conjunction, Activation{mock}, "prod+mock"},
        {"conjunction/prod+mock", conjunction, Activation{prod, mock}, "prod+mock"},
        {"conjunction/prod+real: contradicted", conjunction, Activation{prod, real}, "missing binding"},
        {"both/real: no binding includes the others", both, Activation{real}, "conflicting bindings"},
        {"both/dummy+mock", both, Activation{dummy, mock}, "dummy"},
        {"four/dummy+mock: two satisfied bindings, neither includes the other", four, Activation{dummy, mock},
         "conflicting bindings"},
        {"untagged/unset: two untagged bindings", untagged, Activation(), "conflicting bindings"},
        {"untagged/prod+mock: under any activation", untagged, Activation{prod, mock}, "conflicting bindings"},
    };
    for (const Example& example : examples) {
        const std::string got = chosen(example.module, example.activation);
        expect(got == example.want, std::format("{}: {}, want {}", example.name, got, example.want),
               std::source_location::current());
    }
    // an activation may choose on axes the module does not use
    CHECK_EQ(chosen(two, Activation{prod, Mode::fast}), "prod");
}

// TestStepsFollowDependenciesThenDeclarationOrder of planner_test.go.
TEST(steps_follow_dependencies_and_then_the_order_of_definition) {
    // defined: a b c d e root; root needs e, d, c in that order; c needs b; a is not needed by
    // anything but root
    const Module m = module(bind("a", {}), bind("b", {}), bind("c", {"b"}), bind("d", {}), bind("e", {"d"}),
                            bind("root", {"e", "d", "c", "a"}));
    CHECK_EQ(step_names(must_plan(m, Activation(), {str("root")})), "a b c d e root");
    // a dependency defined later comes as late as it may
    const Module late = module(bind("root", {"x", "y"}), bind("y", {"z"}), bind("x", {}), bind("z", {}));
    CHECK_EQ(step_names(must_plan(late, Activation(), {str("root")})), "x z y root");
    // several roots, one plan; a root may depend on another
    CHECK_EQ(step_names(must_plan(m, Activation(), {str("e"), str("c"), str("d")})), "b c d e");
    CHECK_EQ(wiring::constructors_run, 0);
}

// TestSetsAndModificationsInPlans of planner_test.go.
TEST(sets_and_modifications_in_plans) {
    const Module m = module(
        many<std::string>().named("set")
            .add(functoid<&wiring::from_one>().annotate_arg(0, "dep"))
            .add_value("b").tagged(Repo::prod)
            .add_value("c").tagged(Repo::dummy),
        bind("dep", {}),
        bind("k", {}),
        modify<std::string>().named("k").by<&wiring::keep>(),
        modify<std::string>().named("k").tagged(Repo::prod).by(functoid<&wiring::append>().annotate_arg(1, "extra")),
        modify<std::string>().named("k").tagged(Repo::dummy).by<&wiring::keep>(),
        bind("extra", {}),
        make<int>().from(functoid<&wiring::measure>().annotate_arg(0, "set").annotate_arg(1, "k")),
        many<std::string>().named("empty"));
    const Plan p = must_plan(m, Activation{Repo::prod}, {key_of<int>(), str_set("empty")});
    const Step* set = p.step(str_set("set"));
    REQUIRE(set != nullptr);
    CHECK(set->kind == StepKind::set);
    REQUIRE_EQ(set->elements.size(), std::size_t{2});
    CHECK_EQ(tag_string(set->elements[1]), "repo:prod");
    CHECK(set->elements[0] == m.bindings()[1]);
    CHECK(set->elements[1] == m.bindings()[2]);
    CHECK(set->dependencies == std::vector<Key>({str("dep")}));
    CHECK(set->modifications.empty());
    // the step of a set carries its declaration
    REQUIRE(set->binding.has_value());
    CHECK(*set->binding == m.bindings()[0]);

    const Step* k = p.step(str("k"));
    REQUIRE(k != nullptr);
    CHECK(k->kind == StepKind::make);
    REQUIRE_EQ(k->modifications.size(), std::size_t{2});
    CHECK_EQ(tag_string(k->modifications[0]), "");
    CHECK_EQ(tag_string(k->modifications[1]), "repo:prod");
    CHECK(k->elements.empty());
    // the component a modification receives is not a dependency of its step
    CHECK(k->dependencies == std::vector<Key>({str("extra")}));

    const Step* empty = p.step(str_set("empty"));
    REQUIRE(empty != nullptr);
    CHECK(empty->kind == StepKind::set);
    CHECK(empty->elements.empty());
    CHECK_EQ(without_positions(p.to_string()),
             "plan for int, dicxx::Set<std::string>@empty under the activation repo:prod\n"
             "  make std::string@dep := wiring::never() -> std::string (@)\n"
             "  set dicxx::Set<std::string>@set\n"
             "    + wiring::from_one(std::string@dep) -> std::string (@)\n"
             "    + value() -> std::string {repo:prod} (@)\n"
             "  make std::string@extra := wiring::never() -> std::string (@)\n"
             "  make std::string@k := wiring::never() -> std::string (@)\n"
             "    modify by wiring::keep(std::string@k) -> void (@)\n"
             "    modify by wiring::append(std::string@k, std::string@extra) -> void {repo:prod} (@)\n"
             "  make int := wiring::measure(dicxx::Set<std::string>@set, std::string@k) -> int (@)\n"
             "  set dicxx::Set<std::string>@empty");

    // an element or a modification on an axis without a choice: it is not known whether it takes
    // part
    const std::vector<Issue> issues = plan_issues(m, Activation(), roots<int>());
    REQUIRE_EQ(issues.size(), std::size_t{4});
    for (const Issue& issue : issues) {
        CHECK(issue.kind == IssueKind::unset_axis);
        CHECK_EQ(issue.axis, "repo");
        REQUIRE_EQ(issue.bindings.size(), std::size_t{1});
        CHECK_EQ(issue.bindings[0].tags().size(), std::size_t{1});
    }
    // the elements of the set first, then the modifications, each in the order of definition
    CHECK(issues[0].bindings[0] == m.bindings()[2]);
    CHECK(issues[1].bindings[0] == m.bindings()[3]);
    CHECK(issues[2].bindings[0] == m.bindings()[7]);
    CHECK(issues[3].bindings[0] == m.bindings()[8]);
    CHECK_EQ(keys_string(issues[0].path, " -> "), "int -> dicxx::Set<std::string>@set");
    CHECK_EQ(keys_string(issues[3].path, " -> "), "int -> std::string@k");
    CHECK_EQ(without_positions(issues[2].to_string()),
             "condition on an unset axis: std::string@k\n"
             "    path: int -> std::string@k\n"
             "    axis without a choice: repo\n"
             "    conditional:\n"
             "        modify std::string@k {repo:prod} := wiring::append(std::string@k, std::string@extra) -> void (@)");
    // but only where the roots reach
    CHECK_EQ(step_names(must_plan(m, Activation(), {str("dep")})), "dep");
    CHECK_EQ(wiring::constructors_run, 0);
}

// No Go test. A set may be declared more than once: by every definition that names it, with
// elements or without. Its step carries the declaration that the module defines first, as every
// other choice among equals in a plan goes to the earlier definition.
TEST(the_step_of_a_set_carries_its_first_declaration) {
    const Module m = module(many<std::string>().named("set"),
                            bind("k", {}),
                            many<std::string>().named("set").add_value("a"));
    // the declaration, the string, the second declaration and its element
    REQUIRE_EQ(m.bindings().size(), std::size_t{4});
    const Plan p = must_plan(m, Activation(), {str_set("set")});
    const Step* set = p.step(str_set("set"));
    REQUIRE(set != nullptr);
    REQUIRE(set->binding.has_value());
    CHECK(*set->binding == m.bindings()[0]);
    CHECK(*set->binding != m.bindings()[2]);
    REQUIRE_EQ(set->elements.size(), std::size_t{1});
    CHECK(set->elements[0] == m.bindings()[3]);
    CHECK_EQ(wiring::constructors_run, 0);
}

// TestImports of planner_test.go. What Gore's test supplies through a hook of the injector is a
// parent locator here.
TEST(a_plan_imports_what_the_parent_locator_has) {
    const Module m = module(bind("root", {"outside", "inside"}), bind("inside", {"outside"}));
    const std::vector<Issue> issues = plan_issues(m, Activation(), {str("root")});
    REQUIRE_EQ(issues.size(), std::size_t{1});
    CHECK(issues[0].kind == IssueKind::missing_binding);
    CHECK(issues[0].key == str("outside"));

    const Locator parent = produced(module(make<std::string>().named("outside").from_value("o")), {str("outside")});
    const Injector child(parent);
    const auto p = child.plan(m, Activation(), {str("root")});
    REQUIRE(p.has_value());
    CHECK_EQ(step_names(*p), "outside inside root");
    CHECK(p->imports() == std::vector<Key>({str("outside")}));
    CHECK(p->steps()[0].kind == StepKind::import);
    CHECK(!p->steps()[0].binding.has_value());
    CHECK(p->steps()[0].dependencies.empty());
    CHECK_EQ(without_positions(p->to_string()),
             "plan for std::string@root under the activation (empty)\n"
             "  import std::string@outside\n"
             "  make std::string@inside := wiring::never(+std::string@outside) -> std::string (@)\n"
             "  make std::string@root := wiring::never(+std::string@outside, +std::string@inside) -> std::string (@)");
    // a binding of the module takes precedence over what the parent has
    const Module local = module(m, bind("outside", {}));
    const auto q = child.plan(local, Activation(), {str("root")});
    REQUIRE(q.has_value());
    CHECK(q->imports().empty());
    CHECK_EQ(step_names(*q), "outside inside root");
    // an injector without a parent plans like the function that knows no surroundings
    const auto without_parent = Injector().plan(local, Activation(), {str("root")});
    const auto without_injector = plan(local, Activation(), {str("root")});
    REQUIRE(without_parent.has_value() && without_injector.has_value());
    CHECK_EQ(without_parent->to_string(), q->to_string());
    CHECK_EQ(without_injector->to_string(), q->to_string());
    CHECK(!plan(m, Activation(), {str("root")}).has_value());

    // the parent of the parent is asked too
    const Injector between(parent);
    const auto middle_plan = between.plan(module(make<std::string>().named("middle").from_value("m")), Activation(), {str("middle")});
    REQUIRE(middle_plan.has_value());
    const auto middle = between.produce(*middle_plan);
    REQUIRE(middle.has_value());
    const auto deep = Injector(*middle).plan(module(bind("root", {"middle", "outside"})), Activation(), {str("root")});
    REQUIRE(deep.has_value());
    CHECK(deep->imports() == std::vector<Key>({str("middle"), str("outside")}));
    CHECK_EQ(wiring::constructors_run, 0);
}

// ---- failures ----

// TestPlanningErrors of planner_test.go.
TEST(planning_reports_every_issue_with_its_path_and_its_bindings) {
    const auto at_needs = next_line();
    const auto needs = make<std::string>().named("b").from(functoid<&wiring::from_one>().annotate_arg(0, "missing"));
    const Module m = module(
        bind("root", {"a", "b", "c", "d"}),
        make<std::string>().named("a").tagged(Repo::prod).from_value("1"),
        make<std::string>().named("a").tagged(Repo::dummy).from_value("2"),
        needs,
        modify<std::string>().named("c").by<&wiring::keep>(),
        bind("d", {"e"}), bind("e", {"f"}), bind("f", {"d"}));
    const auto planned = Injector().plan(m, Activation{World::mock}, {str("root")});
    REQUIRE(!planned.has_value());
    const PlanningError& error = planned.error();
    CHECK_EQ(error.activation.to_string(), "world:mock");
    CHECK(error.roots == std::vector<Key>({str("root")}));
    CHECK(error.definition_errors.empty());
    CHECK(error.activation_errors.empty());
    REQUIRE_EQ(error.issues.size(), std::size_t{4});

    // in the order in which the walk from the root meets them
    const Issue& conflict = error.issues[0];
    CHECK(conflict.kind == IssueKind::conflicting_bindings);
    CHECK(conflict.key == str("a"));
    CHECK_EQ(keys_string(conflict.path, ">"), "std::string@root>std::string@a");
    CHECK(conflict.bindings == std::vector<Binding>({m.bindings()[1], m.bindings()[2]}));
    const Issue& missing = error.issues[1];
    CHECK(missing.kind == IssueKind::missing_binding);
    CHECK(missing.key == str("missing"));
    CHECK_EQ(keys_string(missing.path, ">"), "std::string@root>std::string@b>std::string@missing");
    REQUIRE_EQ(missing.bindings.size(), std::size_t{1});
    CHECK_EQ(missing.bindings[0].origin().line(), at_needs);
    CHECK(missing.bindings[0] == m.bindings()[3]);
    const Issue& orphan = error.issues[2];
    CHECK(orphan.kind == IssueKind::modification_without_binding);
    CHECK(orphan.key == str("c"));
    REQUIRE_EQ(orphan.bindings.size(), std::size_t{1});
    CHECK(orphan.bindings[0].kind() == BindingKind::modify);
    CHECK_EQ(keys_string(orphan.path, ">"), "std::string@root>std::string@c");
    const Issue& cycle = error.issues[3];
    CHECK(cycle.kind == IssueKind::dependency_cycle);
    CHECK(cycle.key == str("d"));
    CHECK_EQ(keys_string(cycle.cycle, ">"), "std::string@d>std::string@e>std::string@f");
    CHECK(cycle.bindings == std::vector<Binding>({m.bindings()[5], m.bindings()[6], m.bindings()[7]}));
    CHECK_EQ(keys_string(cycle.path, ">"), "std::string@root>std::string@d");
    for (const Issue& issue : error.issues) {
        CHECK(issue.axis.empty());
        CHECK_EQ(issue.cycle.empty(), issue.kind != IssueKind::dependency_cycle);
    }

    CHECK_EQ(without_positions(error.to_string()),
             "planning failed under the activation world:mock: 4 issues\n"
             "\n"
             "conflicting bindings: std::string@a\n"
             "    path: std::string@root -> std::string@a\n"
             "    candidates:\n"
             "        make std::string@a {repo:prod} := value() -> std::string (@)\n"
             "        make std::string@a {repo:dummy} := value() -> std::string (@)\n"
             "\n"
             "missing binding: std::string@missing\n"
             "    path: std::string@root -> std::string@b -> std::string@missing\n"
             "    needed by:\n"
             "        make std::string@b := wiring::from_one(std::string@missing) -> std::string (@)\n"
             "\n"
             "modification without a binding: std::string@c\n"
             "    path: std::string@root -> std::string@c\n"
             "    modifications:\n"
             "        modify std::string@c := wiring::keep(std::string@c) -> void (@)\n"
             "\n"
             "dependency cycle: std::string@d\n"
             "    path: std::string@root -> std::string@d\n"
             "    cycle: std::string@d -> std::string@e -> std::string@f -> std::string@d\n"
             "    bindings:\n"
             "        make std::string@d := wiring::never(+std::string@e) -> std::string (@)\n"
             "        make std::string@e := wiring::never(+std::string@f) -> std::string (@)\n"
             "        make std::string@f := wiring::never(+std::string@d) -> std::string (@)");

    // a component that depends on itself is a cycle of one
    const std::vector<Issue> self = plan_issues(module(bind("s", {"s"})), Activation(), {str("s")});
    REQUIRE_EQ(self.size(), std::size_t{1});
    CHECK(self[0].kind == IssueKind::dependency_cycle);
    CHECK_EQ(keys_string(self[0].cycle, ">"), "std::string@s");
    CHECK_EQ(without_positions(self[0].to_string()),
             "dependency cycle: std::string@s\n"
             "    cycle: std::string@s -> std::string@s\n"
             "    bindings:\n"
             "        make std::string@s := wiring::never(+std::string@s) -> std::string (@)");
    // a cycle that the activation does not select is no cycle
    const Module gated = module(
        make<std::string>().named("x").tagged(Repo::prod).from(functoid<&wiring::from_one>().annotate_arg(0, "y")),
        make<std::string>().named("x").tagged(Repo::dummy).from_value("x"),
        make<std::string>().named("y").from(functoid<&wiring::from_one>().annotate_arg(0, "x")));
    CHECK_EQ(step_names(must_plan(gated, Activation{Repo::dummy}, {str("y")})), "x y");
    const std::vector<Issue> closed = plan_issues(gated, Activation{Repo::prod}, {str("y")});
    REQUIRE_EQ(closed.size(), std::size_t{1});
    CHECK(closed[0].kind == IssueKind::dependency_cycle);
    CHECK_EQ(keys_string(closed[0].cycle, ">"), "std::string@y>std::string@x");
    CHECK(closed[0].bindings == std::vector<Binding>({gated.bindings()[2], gated.bindings()[0]}));
    // a root that nothing binds has no path and nothing that needs it
    const std::vector<Issue> rootless = plan_issues(gated, Activation(), {str("nowhere")});
    REQUIRE_EQ(rootless.size(), std::size_t{1});
    CHECK_EQ(rootless[0].to_string(), "missing binding: std::string@nowhere");
    CHECK_EQ(wiring::constructors_run, 0);
}

// The paths of issues below the first level, the first way to a key that two ways reach, and the
// issues of two roots. The module is not one of planner_test.go: the expectations are what Gore
// prints for it at revision 742f5dd.
TEST(an_issue_names_the_first_path_from_a_root_to_its_key) {
    const Module m = module(
        bind("root", {"l1", "r1"}), bind("l1", {"l2"}), bind("l2", {"shared"}), bind("r1", {"shared"}),
        make<std::string>().named("shared").tagged(Repo::prod).from(functoid<&wiring::never>().add_dependencies({str("gone")})),
        make<std::string>().named("shared").tagged(Repo::dummy).from_value("s"),
        many<std::string>().named("set").add_value("a").tagged(World::mock),
        modify<std::string>().named("l2").tagged(World::mock).by<&wiring::keep>());
    const std::vector<Key> both_roots{str("root"), str_set("set")};

    const auto prod = Injector().plan(m, Activation{Repo::prod, World::mock}, both_roots);
    REQUIRE(!prod.has_value());
    CHECK_EQ(without_positions(prod.error().to_string()),
             "planning failed under the activation repo:prod, world:mock: 1 issue\n"
             "\n"
             "missing binding: std::string@gone\n"
             "    path: std::string@root -> std::string@l1 -> std::string@l2 -> std::string@shared -> std::string@gone\n"
             "    needed by:\n"
             "        make std::string@shared {repo:prod} := wiring::never(+std::string@gone) -> std::string (@)");

    const auto open = Injector().plan(m, Activation(), both_roots);
    REQUIRE(!open.has_value());
    CHECK_EQ(without_positions(open.error().to_string()),
             "planning failed under the activation (empty): 3 issues\n"
             "\n"
             "condition on an unset axis: std::string@l2\n"
             "    path: std::string@root -> std::string@l1 -> std::string@l2\n"
             "    axis without a choice: world\n"
             "    conditional:\n"
             "        modify std::string@l2 {world:mock} := wiring::keep(std::string@l2) -> void (@)\n"
             "\n"
             "conflicting bindings: std::string@shared\n"
             "    path: std::string@root -> std::string@r1 -> std::string@shared\n"
             "    candidates:\n"
             "        make std::string@shared {repo:prod} := wiring::never(+std::string@gone) -> std::string (@)\n"
             "        make std::string@shared {repo:dummy} := value() -> std::string (@)\n"
             "\n"
             "condition on an unset axis: dicxx::Set<std::string>@set\n"
             "    axis without a choice: world\n"
             "    conditional:\n"
             "        element dicxx::Set<std::string>@set {world:mock} := value() -> std::string (@)");

    const Plan dummy = must_plan(m, Activation{Repo::dummy, World::real}, both_roots);
    CHECK_EQ(without_positions(dummy.to_string()),
             "plan for std::string@root, dicxx::Set<std::string>@set under the activation repo:dummy, world:real\n"
             "  make std::string@shared := value() -> std::string {repo:dummy} (@)\n"
             "  make std::string@l2 := wiring::never(+std::string@shared) -> std::string (@)\n"
             "  make std::string@l1 := wiring::never(+std::string@l2) -> std::string (@)\n"
             "  make std::string@r1 := wiring::never(+std::string@shared) -> std::string (@)\n"
             "  make std::string@root := wiring::never(+std::string@l1, +std::string@r1) -> std::string (@)\n"
             "  set dicxx::Set<std::string>@set");
    CHECK_EQ(wiring::constructors_run, 0);
}

// TestPlanRefusesFaultyInput of planner_test.go.
TEST(a_plan_refuses_faulty_input) {
    const Module good = module(bind("k", {}));
    // a mistake in a definition is reported even where no root reaches it
    constexpr std::size_t beyond_the_parameters = 5;
    const Module faulty = module(good, make<int>().from<&wiring::one>().annotate_arg(beyond_the_parameters, "x"),
                                 make<double>().tagged(Repo::prod, Repo::dummy).from_value(1.0));
    const auto refused = Injector().plan(faulty, Activation(), {str("k")});
    REQUIRE(!refused.has_value());
    CHECK_EQ(refused.error().definition_errors.size(), std::size_t{2});
    CHECK(refused.error().activation_errors.empty());
    CHECK(refused.error().issues.empty());
    CHECK_EQ(describe(refused.error().definition_errors), describe(faulty.validate()));
    CHECK(refused.error().to_string().starts_with("the module has definition errors:\n    core/planner_test.cpp:"));
    CHECK(contains(refused.error().to_string(), ": binding of int: wiring::one has no parameter 5 (it has 0)\n"));
    CHECK(refused.error().to_string().ends_with(": binding of double: two choices of the axis \"repo\": \"prod\" and \"dummy\""));

    struct Unusable {
        std::string_view text;
        Activation activation;
    };
    const std::vector<Unusable> unusable{
        {"invalid activation repo:?: a value that is not an enumerator was given as a choice of the axis \"repo\"",
         Activation{static_cast<Repo>(not_an_enumerator)}},
        {"invalid activation repo:dummy, repo:prod: two choices of the axis \"repo\": \"prod\" and \"dummy\"",
         Activation{Repo::prod, Repo::dummy}},
        {"invalid activation :?: the default Choice is not a choice of any axis", Activation{Choice()}},
        {"invalid activation repo:dummy, repo:prod, world:?, world:mock: two choices of the axis \"repo\": \"prod\" and "
         "\"dummy\"; a value that is not an enumerator was given as a choice of the axis \"world\"",
         Activation{Repo::prod, Repo::dummy, World::mock, static_cast<World>(not_an_enumerator)}},
    };
    for (const Unusable& example : unusable) {
        const auto planned = Injector().plan(good, example.activation, {str("k")});
        REQUIRE(!planned.has_value());
        CHECK(!planned.error().activation_errors.empty());
        CHECK(planned.error().definition_errors.empty());
        CHECK(planned.error().issues.empty());
        CHECK(planned.error().activation == example.activation);
        CHECK(planned.error().roots == std::vector<Key>({str("k")}));
        CHECK_EQ(planned.error().to_string(), example.text);
    }
    // the same choice twice is one choice
    CHECK(Injector().plan(good, Activation{Repo::prod, Repo::prod}, {str("k")}).has_value());

    // an activation that names an axis of the module with another enumeration: where Gore accepts
    // a second declaration of an axis with the same choices and refuses one with others, two
    // enumerations with one name are always refused here, at the declaration of the second
    const Module tagged = module(make<std::string>().named("k").tagged(Repo::prod).from_value("v"));
    const auto clash = Injector().plan(tagged, Activation{RepoAgain::staging}, {str("k")});
    REQUIRE(!clash.has_value());
    REQUIRE_EQ(clash.error().definition_errors.size(), std::size_t{1});
    CHECK(!clash.error().definition_errors[0].key.type);
    CHECK_EQ(clash.error().to_string(),
             std::format("the module has definition errors:\n"
                         "    core/module_fixtures.hpp:{}: the axis name \"repo\" is used by two enumerations: fixtures::Repo "
                         "and fixtures::RepoAgain",
                         line_of_repo_again));

    // a root without a type, which the typed ways to name a root never give, is refused
    CHECK(!Injector().plan(good, Activation(), {Key()}).has_value());
    CHECK_EQ(wiring::constructors_run, 0);
}

// Not a test of planner_test.go. A choice can be made from an axis and an index, and the index
// may be one that the axis has no choice for: a condition, an activation or an exclusion with such
// a choice is reported, and planning and verification answer for every combination.
TEST(a_choice_made_by_index_is_judged_wherever_it_is_used) {
    const Choice world = World::real;
    const std::int32_t choices = static_cast<std::int32_t>(world.choice_names().size());
    constexpr std::int32_t margin = 2;
    const auto inside = [&](std::int32_t index) { return index >= 0 && index < choices; };
    for (std::int32_t tag = -margin; tag < choices + margin; ++tag) {
        const Module m = module(make<int>().tagged(world.with_index(tag)).from_value(1));
        for (std::int32_t chosen = -margin; chosen < choices + margin; ++chosen) {
            const auto planned = plan(m, Activation{world.with_index(chosen)}, roots<int>());
            const std::string what = std::format("a binding under the index {}, planned under the index {}", tag, chosen);
            if (!inside(tag)) {
                expect(!planned.has_value() && planned.error().definition_errors.size() == 1, what, std::source_location::current());
            } else if (!inside(chosen)) {
                expect(!planned.has_value() && planned.error().activation_errors.size() == 1, what, std::source_location::current());
            } else if (tag != chosen) {
                expect(!planned.has_value() && planned.error().issues.size() == 1 &&
                           planned.error().issues[0].kind == IssueKind::missing_binding,
                       what, std::source_location::current());
            } else {
                expect(planned.has_value() && planned->steps().size() == 1, what, std::source_location::current());
            }
        }
        for (std::int32_t excluded = -margin; excluded < choices + margin; ++excluded) {
            const Report report = verify(m, Verification().roots<int>().exclude(world.with_index(excluded)));
            const std::string what = std::format("a binding under the index {}, verified without the index {}", tag, excluded);
            if (!inside(tag)) {
                expect(!report.ran() && report.invalid_definitions.size() == 1, what, std::source_location::current());
            } else if (!inside(excluded)) {
                expect(!report.ran() && report.invalid_options.size() == 1, what, std::source_location::current());
            } else {
                // the only binding applies under one choice: every other choice must be excluded
                expect(report.ran() && report.ok() == (excluded != tag), what, std::source_location::current());
            }
        }
    }
}

// Not a test of planner_test.go. Planning and verification answer for whatever the DSL accepts: a
// plan, a report, or the reasons why there is none. The modules are random: valid and faulty
// definitions, keys bound in two ways, subcontexts, overrides, and choices that are none in
// conditions, activations and exclusions. An exception fails the case, as would the access to an
// answer of the solver that is not there.
TEST(planning_and_verification_answer_for_whatever_the_dsl_accepts) {
    constexpr std::uint32_t seed = 7;
    constexpr int rounds = 2000;
    constexpr std::uint32_t names = 4;
    constexpr std::uint32_t often = 4;
    constexpr std::uint32_t rarely = 40;
    constexpr int deepest_subcontext = 2;
    constexpr std::int32_t margin = 3;
    constexpr std::size_t beyond_the_parameters = 2;

    std::mt19937 random(seed);
    const auto below = [&](std::uint32_t bound) { return static_cast<std::uint32_t>(random() % bound); };
    const auto one_in = [&](std::uint32_t n) { return below(n) == 0; };
    // RepoAgain and Repo share a name: together they are a definition error
    const std::vector<Choice> axes{P::p0, Q::q0, R::r0, RepoAgain::prod, Repo::prod};
    constexpr std::size_t plain_axes = 3;
    const auto choice_of = [&](const Choice& axis) {
        return axis.with_index(static_cast<std::int32_t>(below(static_cast<std::uint32_t>(axis.choice_names().size()))));
    };
    const auto odd_choice = [&]() -> Choice {
        switch (below(3)) {
        case 0:
            return Choice();
        case 1:
            return choice_of(axes[plain_axes + below(static_cast<std::uint32_t>(axes.size() - plain_axes))]);
        default:
            return axes[below(plain_axes)].with_index(static_cast<std::int32_t>(below(2 * margin)) - margin);
        }
    };
    // at most one choice of an axis, now and then the same choice twice, rarely anything
    const auto condition = [&] {
        std::vector<Choice> out;
        for (std::size_t axis = 0; axis < plain_axes; ++axis) {
            if (one_in(often)) {
                out.push_back(choice_of(axes[axis]));
                if (one_in(often)) {
                    out.push_back(out.back());
                }
            }
        }
        if (one_in(rarely)) {
            out.push_back(odd_choice());
        }
        return out;
    };
    const auto name = [&] { return "k" + std::to_string(below(names)); };
    const auto needs = [&] {
        std::vector<Key> out;
        for (std::uint32_t left = below(3); left > 0; --left) {
            out.push_back(one_in(often) ? str_set(name()) : str(name()));
        }
        return out;
    };
    const auto tagged_with = [](const auto& definition, const std::vector<Choice>& choices) {
        auto out = definition;
        for (const Choice& choice : choices) {
            out = out.tagged(choice);
        }
        return out;
    };
    const auto definitions = [&](this const auto& self, int depth) -> Module {
        Module m;
        for (std::uint32_t left = below(2 * often) + 1; left > 0; --left) {
            const std::string key = name();
            switch (below(10)) {
            case 0:
            case 1:
            case 2:
                m = module(m, tagged_with(make<std::string>().named(key), condition())
                                  .from(functoid<&wiring::never>().add_dependencies(needs())));
                break;
            case 3:
            case 4:
                m = module(m, tagged_with(modify<std::string>().named(key), condition())
                                  .by(functoid<&wiring::keep>().add_dependencies(needs())));
                break;
            case 5:
            case 6:
                m = module(m, tagged_with(many<std::string>().named(key).add(functoid<&wiring::never>().add_dependencies(needs())),
                                          condition())
                                  .add_value("element"));
                break;
            case 7:
                // an alias, rarely of its own key; an annotation, rarely of a parameter that is not there
                m = module(m, tagged_with(make<std::string>().named(key).from<&wiring::from_one>(), condition())
                                  .annotate_arg(one_in(rarely) ? beyond_the_parameters : 0, name())
                                  .aliased<std::string>(one_in(rarely) ? key : key + "-alias"));
                break;
            case 8:
                if (one_in(often)) {
                    // the key of a set, bound as a single component as well
                    m = module(m, make<Set<std::string>>().named(key).from_value(Set<std::string>()));
                } else {
                    m = m.overridden_by(self(depth + 1));
                }
                break;
            default:
                if (depth < deepest_subcontext) {
                    const Module inner = self(depth + 1);
                    SubcontextDsl<std::string> sub = make_subcontext<std::string>(inner).named(key);
                    if (one_in(2)) {
                        sub = sub.local<std::string>(name());
                    }
                    if (one_in(often)) {
                        sub = sub.extract_with(functoid<&wiring::from_one>().annotate_arg(0, name()));
                    }
                    m = module(m, tagged_with(sub, condition()));
                }
                break;
            }
        }
        return m;
    };

    int planned_count = 0;
    int issue_count = 0;
    int faulty_definitions = 0;
    int unusable_activations = 0;
    int verified = 0;
    int refuted = 0;
    for (int round = 0; round < rounds; ++round) {
        const Module m = definitions(0);
        const bool valid = m.validate().empty();
        // mostly what the module binds, now and then what it may not bind
        std::vector<Key> wanted;
        for (std::uint32_t left = below(2) + 1; left > 0; --left) {
            if (m.empty() || one_in(often)) {
                wanted.push_back(one_in(often) ? str_set(name()) : str(name()));
            } else {
                wanted.push_back(m.bindings()[below(static_cast<std::uint32_t>(m.size()))].key());
            }
        }
        const auto planned = Injector().plan(m, Activation(condition()), wanted);
        if (planned.has_value()) {
            ++planned_count;
            REQUIRE(valid);
            REQUIRE(!planned->to_string().empty() && !planned->dot().empty());
        } else {
            const PlanningError& error = planned.error();
            const int filled = (error.definition_errors.empty() ? 0 : 1) + (error.activation_errors.empty() ? 0 : 1) +
                               (error.issues.empty() ? 0 : 1);
            REQUIRE_EQ(filled, 1);
            REQUIRE(valid || !error.definition_errors.empty());
            REQUIRE(!error.to_string().empty());
            faulty_definitions += error.definition_errors.empty() ? 0 : 1;
            unusable_activations += error.activation_errors.empty() ? 0 : 1;
            issue_count += error.issues.empty() ? 0 : 1;
        }

        Verification verification;
        for (const Key& root : wanted) {
            verification = verification.root(root);
        }
        for (std::uint32_t left = below(3); left > 0; --left) {
            const std::vector<Choice> excluded = condition();
            if (excluded.size() == 1) {
                verification = verification.exclude(excluded[0]);
            } else if (excluded.size() == 2) {
                verification = verification.exclude(excluded[0], excluded[1]);
            } else if (one_in(rarely)) {
                verification = verification.exclude();
            }
        }
        if (one_in(rarely)) {
            verification = verification.budget(static_cast<int>(below(rarely)) - 1);
        }
        const Report report = verify(m, verification);
        REQUIRE(valid || !report.invalid_definitions.empty());
        REQUIRE(!report.to_string().empty());
        verified += report.ok() ? 1 : 0;
        refuted += report.ran() && !report.failures.empty() ? 1 : 0;
    }
    // every kind of answer was given, so the modules are of every kind
    CHECK(planned_count > 0);
    CHECK(issue_count > 0);
    CHECK(faulty_definitions > 0);
    CHECK(unusable_activations > 0);
    CHECK(verified > 0);
    CHECK(refuted > 0);
    CHECK_EQ(wiring::constructors_run, 0);
}

// ---- rendering and reuse ----

// TestPlanRendering of planner_test.go.
TEST(a_plan_renders_as_text_and_as_a_graph) {
    const Module m = module(
        make<Repository>().tagged(Repo::prod).from<&new_pg_repo>(),
        make<Service>().from<&new_service>(),
        modify<Service>().by<&wiring::keep_service>(),
        many<Plugin>().add<&new_audit_plugin>(),
        make<int>().from<&wiring::count>());
    const Locator parent = produced(module(make<Dsn>().from_value(Dsn{"dsn"}), make<Logger>().from_value(Logger{})),
                                    roots<Dsn, Logger>());
    const auto p = Injector(parent).plan(m, Activation{Repo::prod}, roots<int>());
    REQUIRE(p.has_value());
    CHECK_EQ(without_positions(p->to_string()),
             "plan for int under the activation repo:prod\n"
             "  import fixtures::Dsn\n"
             "  import fixtures::Logger\n"
             "  make fixtures::Repository := fixtures::new_pg_repo(fixtures::Dsn) -> fixtures::PgRepo {repo:prod} (@)\n"
             "  make fixtures::Service := fixtures::new_service(fixtures::Repository, fixtures::Logger) -> fixtures::Service (@)\n"
             "    modify by wiring::keep_service(fixtures::Service) -> void (@)\n"
             "  set dicxx::Set<fixtures::Plugin>\n"
             "    + fixtures::new_audit_plugin(fixtures::Logger) -> fixtures::NamedPlugin (@)\n"
             "  make int := wiring::count(fixtures::Service, dicxx::Set<fixtures::Plugin>) -> int (@)");
    // a position is the last two elements of the path and the line
    CHECK(contains(p->to_string(), std::format("-> fixtures::PgRepo {{repo:prod}} (core/planner_test.cpp:{})\n",
                                               m.bindings()[0].origin().line())));
    CHECK_EQ(p->dot(), "digraph plan {\n"
                       "  rankdir=LR;\n"
                       "  node [shape=box, fontname=\"monospace\"];\n"
                       "  n0 [label=\"fixtures::Dsn\\n(imported)\", style=dashed];\n"
                       "  n1 [label=\"fixtures::Logger\\n(imported)\", style=dashed];\n"
                       "  n2 [label=\"fixtures::Repository\\nfixtures::new_pg_repo\\n{repo:prod}\"];\n"
                       "  n3 [label=\"fixtures::Service\\nfixtures::new_service\"];\n"
                       "  n4 [label=\"dicxx::Set<fixtures::Plugin>\\n(1 elements)\"];\n"
                       "  n5 [label=\"int\\nwiring::count\", style=bold];\n"
                       "  n2 -> n0;\n"
                       "  n3 -> n2;\n"
                       "  n3 -> n1;\n"
                       "  n4 -> n1;\n"
                       "  n5 -> n3;\n"
                       "  n5 -> n4;\n"
                       "}\n");
    constexpr std::size_t edges = 6;
    CHECK_EQ(occurrences(p->dot(), " -> "), edges);

    // without the parent the same keys are missing, each with the binding that needs it
    const auto alone = Injector().plan(m, Activation{Repo::prod}, roots<int>());
    REQUIRE(!alone.has_value());
    CHECK_EQ(without_positions(alone.error().to_string()),
             "planning failed under the activation repo:prod: 2 issues\n"
             "\n"
             "missing binding: fixtures::Dsn\n"
             "    path: int -> fixtures::Service -> fixtures::Repository -> fixtures::Dsn\n"
             "    needed by:\n"
             "        make fixtures::Repository {repo:prod} := fixtures::new_pg_repo(fixtures::Dsn) -> fixtures::PgRepo (@)\n"
             "\n"
             "missing binding: fixtures::Logger\n"
             "    path: int -> fixtures::Service -> fixtures::Logger\n"
             "    needed by:\n"
             "        make fixtures::Service := fixtures::new_service(fixtures::Repository, fixtures::Logger) -> "
             "fixtures::Service (@)");
    // a quotation mark in a name does not end a label of the graph
    const Plan quoted = must_plan(module(bind("say \"hi\"", {})), Activation(), {str("say \"hi\"")});
    CHECK(contains(quoted.dot(), "n0 [label=\"std::string@say \\\"hi\\\"\\nwiring::never\", style=bold];\n"));
    CHECK_EQ(wiring::constructors_run, 0);
}

// TestPlansAreDeterministicAndDoNotShareState of planner_test.go.
TEST(plans_are_deterministic_and_do_not_share_state) {
    const Module m = module(bind("root", {"a", "b"}), bind("a", {"c"}), bind("b", {"c"}), bind("c", {}),
                            many<std::string>().named("s").add_value("x"), modify<std::string>().named("a").by<&wiring::keep>());
    const std::vector<Key> wanted{str("root"), str_set("s")};
    const std::string before = m.to_string();
    const Plan first = must_plan(m, Activation(), wanted);
    const std::string text = first.to_string();
    const std::string graph = first.dot();
    CHECK_EQ(without_positions(text),
             "plan for std::string@root, dicxx::Set<std::string>@s under the activation (empty)\n"
             "  make std::string@c := wiring::never() -> std::string (@)\n"
             "  make std::string@a := wiring::never(+std::string@c) -> std::string (@)\n"
             "    modify by wiring::keep(std::string@a) -> void (@)\n"
             "  make std::string@b := wiring::never(+std::string@c) -> std::string (@)\n"
             "  make std::string@root := wiring::never(+std::string@a, +std::string@b) -> std::string (@)\n"
             "  set dicxx::Set<std::string>@s\n"
             "    + value() -> std::string (@)");
    constexpr int repetitions = 20;
    for (int i = 0; i < repetitions; ++i) {
        const Plan again = must_plan(m, Activation(), wanted);
        REQUIRE_EQ(again.to_string(), text);
        REQUIRE_EQ(again.dot(), graph);
    }
    // what a plan returns can be copied and changed without changing the plan
    const Step* root = first.step(str("root"));
    REQUIRE(root != nullptr);
    const std::string dependencies = keys_string(root->dependencies, ", ");
    CHECK_EQ(dependencies, "std::string@a, std::string@b");
    std::vector<Step> steps = first.steps();
    for (Step& step : steps) {
        step.key = Key();
        step.dependencies.clear();
        step.modifications.clear();
        step.elements.clear();
    }
    std::vector<Key> wanted_copy = first.roots();
    wanted_copy[0] = Key();
    const Plan copy = first;
    CHECK_EQ(keys_string(first.step(str("root"))->dependencies, ", "), dependencies);
    CHECK_EQ(first.to_string(), text);
    CHECK_EQ(copy.to_string(), text);
    CHECK_EQ(m.to_string(), before);
    CHECK(first.steps()[0].key == str("c"));
    CHECK(first.roots() == wanted);
    CHECK_EQ(wiring::constructors_run, 0);
}

// TestRootsAreASet of planner_test.go.
TEST(the_roots_are_a_set) {
    const Module m = module(bind("a", {"b"}), bind("b", {}), bind("c", {}));
    const Plan planned = must_plan(m, Activation(), {str("c"), str("a"), str("c"), str("a"), str("b")});
    CHECK(planned.roots() == std::vector<Key>({str("c"), str("a"), str("b")}));
    CHECK(planned.to_string().starts_with("plan for std::string@c, std::string@a, std::string@b under"));
    CHECK_EQ(planned.steps().size(), std::size_t{3});
    CHECK_EQ(step_names(planned), "b a c");
    // and in what a failure reports
    const auto failed = Injector().plan(m, Activation(), {str("x"), str("x")});
    REQUIRE(!failed.has_value());
    CHECK_EQ(failed.error().roots.size(), std::size_t{1});
    CHECK_EQ(failed.error().issues.size(), std::size_t{1});
    CHECK_EQ(wiring::constructors_run, 0);
}

// ---- the same during constant evaluation ----

namespace {

constexpr Module assembly() {
    return module(make<Repository>().tagged(Repo::prod).from<&new_pg_repo>(),
                  make<Repository>().tagged(Repo::dummy).from<&wiring::dummy_repo>(), make<Dsn>().from_value(Dsn{"dsn"}),
                  make<Logger>().from<&wiring::no_logger>(), make<Service>().from<&new_service>(),
                  modify<Service>().tagged(World::mock).by<&wiring::keep_service>(),
                  many<Plugin>().add<&new_audit_plugin>().tagged(Repo::prod), make<int>().from<&wiring::count>());
}

// rendered is the plan of the assembly as text, or the error that prevents one, without positions.
constexpr std::string rendered(const Activation& activation, const std::vector<Key>& wanted) {
    const auto result = plan(assembly(), activation, wanted);
    return without_positions(result.has_value() ? result->to_string() : result.error().to_string());
}

constexpr std::string_view plan_of_production =
    "plan for int under the activation repo:prod, world:mock\n"
    "  make fixtures::Dsn := value() -> fixtures::Dsn (@)\n"
    "  make fixtures::Repository := fixtures::new_pg_repo(fixtures::Dsn) -> fixtures::PgRepo {repo:prod} (@)\n"
    "  make fixtures::Logger := wiring::no_logger() -> fixtures::Logger (@)\n"
    "  make fixtures::Service := fixtures::new_service(fixtures::Repository, fixtures::Logger) -> fixtures::Service (@)\n"
    "    modify by wiring::keep_service(fixtures::Service) -> void {world:mock} (@)\n"
    "  set dicxx::Set<fixtures::Plugin>\n"
    "    + fixtures::new_audit_plugin(fixtures::Logger) -> fixtures::NamedPlugin {repo:prod} (@)\n"
    "  make int := wiring::count(fixtures::Service, dicxx::Set<fixtures::Plugin>) -> int (@)";

// A key that failed is not followed: the conflict of the repository, which only the service needs,
// is not among the issues.
constexpr std::string_view open_axes =
    "planning failed under the activation (empty): 2 issues\n"
    "\n"
    "condition on an unset axis: fixtures::Service\n"
    "    path: int -> fixtures::Service\n"
    "    axis without a choice: world\n"
    "    conditional:\n"
    "        modify fixtures::Service {world:mock} := wiring::keep_service(fixtures::Service) -> void (@)\n"
    "\n"
    "condition on an unset axis: dicxx::Set<fixtures::Plugin>\n"
    "    path: int -> dicxx::Set<fixtures::Plugin>\n"
    "    axis without a choice: repo\n"
    "    conditional:\n"
    "        element dicxx::Set<fixtures::Plugin> {repo:prod} := fixtures::new_audit_plugin(fixtures::Logger) -> "
    "fixtures::NamedPlugin (@)";

static_assert(rendered(Activation{Repo::prod, World::mock}, roots<int>()) == plan_of_production);
static_assert(rendered(Activation(), roots<int>()) == open_axes);
static_assert(rendered(Activation{Repo::dummy, World::real}, roots<Repository>()) ==
              "plan for fixtures::Repository under the activation repo:dummy, world:real\n"
              "  make fixtures::Repository := wiring::dummy_repo() -> fixtures::PgRepo {repo:dummy} (@)");
static_assert(rendered(Activation{Repo::prod}, roots<double>()) ==
              "planning failed under the activation repo:prod: 1 issue\n\nmissing binding: double");
static_assert(rendered(Activation{Repo::prod, Repo::dummy}, roots<int>()) ==
              "invalid activation repo:dummy, repo:prod: two choices of the axis \"repo\": \"prod\" and \"dummy\"");

constexpr bool a_cycle_is_found_during_constant_evaluation() {
    const Module m = module(bind("root", {"a"}), bind("a", {"b"}), bind("b", {"a"}));
    const auto result = plan(m, Activation(), {str("root")});
    return !result.has_value() && result.error().issues.size() == 1 &&
           result.error().issues[0].kind == IssueKind::dependency_cycle &&
           keys_string(result.error().issues[0].cycle, ">") == "std::string@a>std::string@b" &&
           keys_string(result.error().issues[0].path, ">") == "std::string@root>std::string@a" &&
           result.error().issues[0].bindings == std::vector<Binding>({m.bindings()[1], m.bindings()[2]});
}

static_assert(a_cycle_is_found_during_constant_evaluation());

constexpr std::string order_during_constant_evaluation() {
    const Module m = module(bind("a", {}), bind("b", {}), bind("c", {"b"}), bind("d", {}), bind("e", {"d"}),
                            bind("root", {"e", "d", "c", "a"}));
    return step_names(plan(m, Activation(), {str("root")}).value());
}

static_assert(order_during_constant_evaluation() == "a b c d e root");

}  // namespace

// What a static_assert above states holds at run time too: planning gives the same answer.
TEST(a_plan_is_the_same_at_run_time_and_during_constant_evaluation) {
    CHECK_EQ(rendered(Activation{Repo::prod, World::mock}, roots<int>()), plan_of_production);
    CHECK_EQ(rendered(Activation(), roots<int>()), open_axes);
    CHECK(a_cycle_is_found_during_constant_evaluation());
    CHECK_EQ(order_during_constant_evaluation(), "a b c d e root");
    CHECK_EQ(wiring::constructors_run, 0);
}
