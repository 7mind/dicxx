// The tests of definitions: axes, activations, the bindings that make, many and modify build,
// aliases, origins, the value semantics of definitions, the composition of modules, overriding and
// validation.
//
// A port of module_test.go of Gore (github.com/7mind/gore, MIT licence) at revision 742f5dd. Every
// test names the Go test it comes from. What Gore reports as a definition error and the compiler
// refuses here is in module_fail.cmake.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <limits>
#include <map>
#include <random>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/module_fixtures.hpp"
#include "core/module_support.hpp"
#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;
using namespace fixtures;
using namespace support;

// not_an_enumerator is a value that no enumeration of the fixtures has an enumerator for.
constexpr int not_an_enumerator = 7;

template <class E> constexpr E no_choice_of() { return static_cast<E>(not_an_enumerator); }

// summary renders what the bindings of a module say, apart from their providers and positions:
// "kind key {condition}", joined with "|".
constexpr std::string summary(const Module& module) {
    std::vector<std::string> lines;
    for (const Binding& binding : module.bindings()) {
        std::string line(to_string(binding.kind()));
        line += " " + binding.key().to_string();
        if (!binding.tags().empty()) {
            line += " {" + tag_string(binding) + "}";
        }
        lines.push_back(std::move(line));
    }
    return joined(lines, "|");
}

// tagged_with adds the choices to the condition of a definition, one step of the DSL per choice.
template <class Definition> Definition tagged_with(const Definition& definition, std::span<const Choice> choices) {
    if (choices.empty()) {
        return definition;
    }
    return tagged_with(definition.tagged(choices.front()), choices.subspan(1));
}

bool has(const Module& module, const Binding& binding) {
    for (const Binding& b : module.bindings()) {
        if (b == binding) {
            return true;
        }
    }
    return false;
}

}  // namespace

// ---- axes ----

// TestAxes of module_test.go. An axis is an enumeration here: its name and its choices are read
// from the declaration.
TEST(an_axis_is_an_enumeration_and_its_choices_are_the_enumerators) {
    const Choice prod = Repo::prod;
    CHECK_EQ(prod.axis_name(), "repo");
    CHECK_EQ(choice_names(prod), "prod|dummy");
    CHECK(prod.axis() == type_id<Repo>());
    const Choice slow = Mode::slow;
    CHECK_EQ(slow.axis_name(), "mode");
    CHECK_EQ(slow.name(), "slow");
    CHECK_EQ(slow.to_string(), "mode:slow");
    CHECK_EQ(slow.index(), 1);
    CHECK(slow.valid());
    // an enumeration is named by its identifier unless it is annotated, and so is an enumerator
    CHECK_EQ(Choice(Scene::provided).to_string(), "Scene:given");
    CHECK_EQ(choice_names(Scene::managed), "managed|given");
    // a choice is its axis and its place there
    CHECK(Choice(Repo::prod) == prod);
    CHECK(Choice(Repo::dummy) != prod);
    CHECK(Choice(World::real) != prod);

    const Choice none;
    CHECK(!none.valid());
    CHECK(!none.axis());
    CHECK_EQ(none.axis_name(), "");
    CHECK(none.choice_names().empty());
    CHECK_EQ(none.index(), Choice::not_a_choice);

    want_valid("tagged", make<int>().tagged(Repo::prod, Mode::fast).from_value(1));
    // the same choice twice is the same condition
    const Binding twice = only(make<int>().tagged(Repo::prod).tagged(Repo::prod).from_value(1));
    CHECK(twice.defects().empty());
    CHECK_EQ(tag_string(twice), "repo:prod");
    CHECK_EQ(twice.tags().size(), std::size_t{1});
    want_definition_error("a value that is not an enumerator", make<int>().tagged(no_choice_of<Repo>()).from_value(1),
                          "a value that is not an enumerator was given as a choice of the axis \"repo\"");
    want_definition_error("two choices of an axis", make<int>().tagged(Repo::prod, Repo::dummy).from_value(1),
                          "two choices of the axis \"repo\": \"prod\" and \"dummy\"");
    want_definition_error("the default choice", make<int>().tagged(Choice()).from_value(1),
                          "the default Choice is not a choice of any axis");
}

// Not a test of module_test.go: a condition with more than two choices of one axis, and what Gore
// reports for it at revision 742f5dd. Every choice is compared with the choice that its axis had
// before it, so a pair is reported once.
TEST(the_choices_of_one_axis_are_compared_one_after_the_other) {
    const auto reported = [](const auto&... choices) {
        std::vector<std::string> messages;
        for (const DefinitionError& error : module(make<int>().tagged(choices...).from_value(1)).validate()) {
            messages.push_back(error.message);
        }
        return joined(messages, "; ");
    };
    const std::string prod_and_dummy = "two choices of the axis \"repo\": \"prod\" and \"dummy\"";
    CHECK_EQ(reported(RepoAgain::prod, RepoAgain::dummy, RepoAgain::dummy), prod_and_dummy);
    CHECK_EQ(reported(RepoAgain::prod, RepoAgain::prod, RepoAgain::dummy), prod_and_dummy);
    CHECK_EQ(reported(RepoAgain::prod, RepoAgain::dummy, RepoAgain::prod),
             prod_and_dummy + "; two choices of the axis \"repo\": \"dummy\" and \"prod\"");
    CHECK_EQ(reported(RepoAgain::prod, RepoAgain::dummy, RepoAgain::staging),
             prod_and_dummy + "; two choices of the axis \"repo\": \"dummy\" and \"staging\"");
    // a value that is no choice is reported and is not what the next choice is compared with
    CHECK_EQ(reported(RepoAgain::prod, no_choice_of<RepoAgain>(), RepoAgain::dummy),
             "a value that is not an enumerator was given as a choice of the axis \"repo\"; " + prod_and_dummy);
    CHECK_EQ(reported(RepoAgain::prod, Choice(), RepoAgain::dummy, World::mock, World::real),
             "the default Choice is not a choice of any axis; " + prod_and_dummy +
                 "; two choices of the axis \"world\": \"mock\" and \"real\"");
    CHECK_EQ(reported(Choice(), Choice()),
             "the default Choice is not a choice of any axis; the default Choice is not a choice of any axis");

    // an activation is judged in the same way
    const auto refused = plan(module(make<int>().from_value(1)),
                              Activation{RepoAgain::prod, RepoAgain::dummy, RepoAgain::dummy}, roots<int>());
    REQUIRE(!refused.has_value());
    CHECK_EQ(refused.error().to_string(), "invalid activation repo:dummy, repo:dummy, repo:prod: " + prod_and_dummy);
}

// TestAxesAreIdentifiedByName and TestFaultyAxisDeclarationsAreReportedOncePerAxis of
// module_test.go. An axis is identified by its enumeration here, so what Gore accepts, two
// declarations of one axis with the same choices, cannot be told apart from what it refuses: two
// enumerations with one name are a definition error. As in Gore the error concerns no binding: it
// has no key, it points at the declaration that comes second, and it is reported once, whatever
// brings the second enumeration: a binding, an activation or an exclusion.
TEST(two_enumerations_with_one_axis_name_are_a_definition_error) {
    want_valid("one enumeration in two bindings",
               module(make<int>().named("a").tagged(Repo::prod).from_value(1),
                      make<int>().named("b").tagged(Repo::dummy).from_value(2)));

    const std::string_view two_enumerations =
        "the axis name \"repo\" is used by two enumerations: fixtures::Repo and fixtures::RepoAgain";
    const std::vector<DefinitionError> errors = module(make<int>().named("a").tagged(Repo::prod).from_value(1),
                                                       make<int>().named("b").tagged(RepoAgain::staging).from_value(2),
                                                       make<int>().named("c").tagged(RepoAgain::prod).from_value(3),
                                                       make<int>().named("d").tagged(Repo::dummy).from_value(4))
                                                    .validate();
    REQUIRE_EQ(errors.size(), std::size_t{1});
    CHECK(!errors[0].key.type);
    CHECK_EQ(errors[0].origin.line(), line_of_repo_again);
    CHECK(std::string_view(errors[0].origin.file_name()).ends_with("module_fixtures.hpp"));
    CHECK_EQ(errors[0].message, two_enumerations);
    CHECK_EQ(errors[0].to_string(), std::format("core/module_fixtures.hpp:{}: {}", line_of_repo_again, two_enumerations));

    // the enumeration that comes second is the one the error points at
    const std::vector<DefinitionError> reversed =
        module(make<int>().tagged(RepoAgain::prod).from_value(1), make<int>().tagged(Repo::prod).from_value(2)).validate();
    REQUIRE_EQ(reversed.size(), std::size_t{1});
    CHECK_EQ(reversed[0].to_string(),
             std::format("core/module_fixtures.hpp:{}: the axis name \"repo\" is used by two enumerations: fixtures::RepoAgain "
                         "and fixtures::Repo",
                         line_of_repo));
    // once per pair of enumerations
    const std::vector<DefinitionError> three =
        module(make<int>().tagged(Repo::prod).from_value(1), make<int>().tagged(RepoAgain::prod).from_value(2),
               make<int>().tagged(RepoOnceMore::only).from_value(3), make<int>().tagged(RepoAgain::dummy).from_value(4),
               make<int>().tagged(RepoOnceMore::only).named("again").from_value(5))
            .validate();
    REQUIRE_EQ(three.size(), std::size_t{3});
    CHECK_EQ(three[0].to_string(), std::format("core/module_fixtures.hpp:{}: {}", line_of_repo_again, two_enumerations));
    CHECK_EQ(three[1].to_string(),
             std::format("core/module_fixtures.hpp:{}: the axis name \"repo\" is used by two enumerations: fixtures::Repo and "
                         "fixtures::RepoOnceMore",
                         line_of_repo_once_more));
    CHECK_EQ(three[2].to_string(),
             std::format("core/module_fixtures.hpp:{}: the axis name \"repo\" is used by two enumerations: fixtures::RepoAgain "
                         "and fixtures::RepoOnceMore",
                         line_of_repo_once_more));

    // an activation brings the second enumeration
    const Module tagged = module(make<int>().tagged(Repo::prod).from_value(1));
    const auto planned = plan(tagged, Activation{RepoAgain::staging}, roots<int>());
    REQUIRE(!planned.has_value());
    REQUIRE_EQ(planned.error().definition_errors.size(), std::size_t{1});
    CHECK(!planned.error().definition_errors[0].key.type);
    CHECK_EQ(planned.error().definition_errors[0].origin.line(), line_of_repo_again);
    CHECK_EQ(planned.error().to_string(), std::format("the module has definition errors:\n    core/module_fixtures.hpp:{}: {}",
                                                      line_of_repo_again, two_enumerations));
    // an exclusion brings it
    const Report report = verify(tagged, Verification().roots<int>().exclude(RepoAgain::staging).exclude(RepoAgain::prod));
    REQUIRE_EQ(report.invalid_definitions.size(), std::size_t{1});
    CHECK(!report.invalid_definitions[0].key.type);
    CHECK_EQ(report.invalid_definitions[0].origin.line(), line_of_repo_again);
    CHECK_EQ(report.to_string(), std::format("verification did not run:\n    core/module_fixtures.hpp:{}: {}", line_of_repo_again,
                                             two_enumerations));
}

// TestActivation of module_test.go.
TEST(an_activation_selects_choices) {
    const Activation a{Repo::prod, World::mock};
    const Activation b = a.with(Repo::dummy).with(Mode::fast);
    CHECK_EQ(a.to_string(), "repo:prod, world:mock");
    CHECK_EQ(b.to_string(), "mode:fast, repo:dummy, world:mock");
    CHECK_EQ(Activation().to_string(), "(empty)");
    CHECK_EQ(a.choices().size(), std::size_t{2});
    // the choice of an axis that has one is replaced, and the new choice comes last
    CHECK(b.choices() == std::vector<Choice>({World::mock, Repo::dummy, Mode::fast}));
    // a copy of the choices is a copy
    std::vector<Choice> copy = a.choices();
    copy[0] = Choice();
    CHECK_EQ(a.to_string(), "repo:prod, world:mock");
    CHECK(a == Activation({Repo::prod, World::mock}));
    CHECK(a != b);
}

// ---- single bindings ----

// TestMake of module_test.go, with the forms of an implementation that only exist here: a class
// by its constructor, a function whose declaration is read, an object that lives elsewhere.
TEST(make_binds_a_key_to_an_implementation) {
    const std::vector<Key> needs_dsn{key_of<Dsn>()};
    const Binding b = only(make<Repository>().from<&new_pg_repo>());
    CHECK(b.key() == key_of<Repository>());
    CHECK(b.kind() == BindingKind::make);
    CHECK(b.defects().empty());
    CHECK(b.tags().empty());
    // the produced type is that of the implementation, without the std::expected around it
    CHECK(b.provider().result() == type_id<PgRepo>());
    CHECK(b.provider().dependencies() == needs_dsn);
    CHECK_EQ(b.provider().name(), "fixtures::new_pg_repo");

    const Binding by_pointer = only(make<Repository>().from(&new_pg_repo));
    CHECK(by_pointer.provider().result() == type_id<PgRepo>());
    CHECK(by_pointer.provider().dependencies() == needs_dsn);
    const Binding by_class = only(make<Repository>().from<PgRepo>());
    CHECK(by_class.key() == key_of<Repository>());
    CHECK(by_class.provider().result() == type_id<PgRepo>());
    CHECK(by_class.provider().dependencies() == needs_dsn);
    CHECK_EQ(by_class.provider().name(), "fixtures::PgRepo");
    const Binding by_closure = only(make<Repository>().from([](const Dsn& dsn) { return PgRepo(dsn); }));
    CHECK(by_closure.provider().dependencies() == needs_dsn);
    // the class itself, by its own constructor
    const Binding itself = only(make<Service>());
    CHECK(itself.key() == key_of<Service>());
    CHECK(itself.defects().empty());
    CHECK(itself.provider().result() == type_id<Service>());
    CHECK(itself.provider().dependencies() == std::vector<Key>({key_of<Repository>(), key_of<Logger>()}));

    // the order of named, tagged and the implementation does not matter
    const Binding x = only(make<Repository>().named("main").tagged(Repo::prod).from<&new_pg_repo>());
    const Binding y = only(make<Repository>().from<&new_pg_repo>().tagged(Repo::prod).named("main"));
    for (const Binding& binding : {x, y}) {
        CHECK(binding.key() == key_of<Repository>("main"));
        CHECK_EQ(tag_string(binding), "repo:prod");
        CHECK(binding.defects().empty());
        CHECK(binding.provider().dependencies() == needs_dsn);
    }

    const Binding v = only(make<Dsn>().from_value(Dsn{"v"}));
    CHECK(v.provider().result() == type_id<Dsn>());
    CHECK(v.provider().params().empty());
    Produced<Dsn> copy(v.provider(), {});
    REQUIRE(copy.ok());
    CHECK_EQ(copy.value().value, "v");

    PgRepo elsewhere(Dsn{"v"});
    const Binding r = only(make<Repository>().from_reference(elsewhere));
    CHECK(r.provider().result() == type_id<PgRepo&>());
    Produced<PgRepo&> referred(r.provider(), {});
    REQUIRE(referred.ok());
    CHECK(referred.value() == &elsewhere);
    CHECK_EQ(referred.value()->get(1), "v/1");

    const Binding u = only(make<Repository>().use<PgRepo>("pg"));
    CHECK(u.defects().empty());
    CHECK(u.provider().dependencies() == std::vector<Key>({key_of<PgRepo>("pg")}));
    CHECK(only(make<Repository>().use<PgRepo>()).provider().dependencies() == std::vector<Key>({key_of<PgRepo>()}));

    const Binding f = only(make<Service>().from(functoid<&new_service>()));
    CHECK(f.defects().empty());
    CHECK_EQ(f.provider().dependencies().size(), std::size_t{2});
}

// TestResourceBindings of module_test.go. A resource is a pair of functions or a function that
// returns a Resource; whether a function is one is decided by its type, so none of the mistakes of
// the Go test can be made except the two in module_fail.cmake.
TEST(a_resource_binding_is_a_binding_of_the_released_value) {
    const auto open = [](const Dsn& dsn) { return PgRepo(dsn); };
    const auto close = [](PgRepo&) {};
    const auto open_resource = [](const Dsn& dsn) { return Resource<PgRepo>{PgRepo(dsn), {}}; };
    const std::vector<std::pair<std::string, BoundDsl<Repository>>> definitions{
        {"acquire and release", make<Repository>().from_resource(open, close)},
        {"a function that returns a resource", make<Repository>().from(open_resource)},
        {"a functoid of a resource", make<Repository>().from(functoid(open_resource))},
    };
    for (const auto& [name, definition] : definitions) {
        const Binding b = only(definition);
        CHECK(b.defects().empty());
        CHECK(b.key() == key_of<Repository>());
        CHECK(b.kind() == BindingKind::make);
        expect(b.provider().result() == type_id<Resource<PgRepo>>(),
               std::format("{} produces {}", name, b.provider().result().name()), std::source_location::current());
        CHECK(b.provider().dependencies() == std::vector<Key>({key_of<Dsn>()}));
    }
}

// TestBoundBindingsAdjustTheirProvider of module_test.go.
TEST(a_bound_binding_adjusts_its_provider) {
    const auto replicate = [](PgRepo& primary, PgRepo& replica) { return Replication{&primary, &replica}; };
    const Binding b =
        only(make<Replication>().from(replicate).annotate_arg(0, "primary").annotate_arg(1, "replica").add_dependency<Logger>());
    CHECK(b.defects().empty());
    CHECK(b.provider().dependencies() ==
          std::vector<Key>({key_of<PgRepo>("primary"), key_of<PgRepo>("replica"), key_of<Logger>()}));
    REQUIRE_EQ(b.provider().params().size(), std::size_t{3});
    CHECK(b.provider().params()[2].kind == ParamKind::unused);
    CHECK(b.provider().params()[0].kind == ParamKind::dependency);

    // by type, and with a named key as the added dependency
    const Binding typed = only(make<Service>().from<&new_service>().annotate_type<Logger>("audit").add_dependency<Dsn>("main"));
    CHECK(typed.defects().empty());
    CHECK(typed.provider().dependencies() ==
          std::vector<Key>({key_of<Repository>(), key_of<Logger>("audit"), key_of<Dsn>("main")}));

    constexpr std::size_t beyond_the_parameters = 5;
    want_definition_error("position out of range", make<Replication>().from(replicate).annotate_arg(beyond_the_parameters, "x"),
                          "has no parameter 5 (it has 2)");
    want_definition_error("a type that two parameters take", make<Replication>().from(replicate).annotate_type<PgRepo>("x"),
                          "has 2 unnamed parameters of type fixtures::PgRepo, expected exactly one");
}

// TestAliases of module_test.go.
TEST(an_alias_is_a_binding_of_another_key_to_the_same_component) {
    const auto at_make = next_line();
    const auto d = make<PgRepo>().from_value(PgRepo(Dsn{"v"}))
                       .aliased<Repository>()
                       .tagged(Repo::prod)  // after the alias: it is conditional all the same
                       .aliased<Repository>("second");
    const std::vector<Binding> bs = module(d).bindings();
    REQUIRE_EQ(bs.size(), std::size_t{3});
    CHECK(bs[0].key() == key_of<PgRepo>());
    CHECK_EQ(bs[0].origin().line(), at_make);
    CHECK_EQ(tag_string(bs[0]), "repo:prod");
    const std::array<Key, 2> alias_keys{key_of<Repository>(), key_of<Repository>("second")};
    for (std::size_t i = 0; i < alias_keys.size(); ++i) {
        const Binding& alias = bs[i + 1];
        CHECK(alias.key() == alias_keys[i]);
        CHECK(alias.kind() == BindingKind::make);
        CHECK(alias.defects().empty());
        CHECK_EQ(tag_string(alias), "repo:prod");
        CHECK(alias.provider().dependencies() == std::vector<Key>({key_of<PgRepo>()}));
        CHECK_EQ(alias.origin().line(), at_make + 1 + 2 * i);
    }
    // renaming the binding redirects its aliases
    const std::vector<Binding> renamed = module(d.named("pg")).bindings();
    REQUIRE_EQ(renamed.size(), std::size_t{3});
    CHECK(renamed[0].key() == key_of<PgRepo>("pg"));
    CHECK(renamed[1].key() == key_of<Repository>());
    CHECK(renamed[1].provider().dependencies() == std::vector<Key>({key_of<PgRepo>("pg")}));

    const auto same_key = make<PgRepo>().from_value(PgRepo(Dsn{})).aliased<PgRepo>();
    want_definition_error("alias equal to the key", same_key, "an alias must differ from the key it is an alias of");
    // which is judged for the key as it is named in the end
    want_valid("alias equal to the key before the key was named", same_key.named("pg"));
    want_definition_error("alias equal to the key after the key was named",
                          make<PgRepo>().from_value(PgRepo(Dsn{})).aliased<PgRepo>("pg").named("pg"), "an alias must differ");
}

// ---- sets ----

// TestSets of module_test.go. An element of a set of an interface is made by a provider; values
// are added to a set of values.
TEST(many_declares_a_set_and_binds_its_elements) {
    const auto at_declaration = next_line();
    const auto s = many<Plugin>()
                       .add<&new_audit_plugin>().tagged(Repo::prod)
                       .add([] { return NamedPlugin("metrics"); })
                       .use<NamedPlugin>("extra").tagged(World::mock).tagged(Mode::fast);
    const std::vector<Binding> bs = module(s).bindings();
    REQUIRE_EQ(bs.size(), std::size_t{4});
    const Key key = key_of<Set<Plugin>>();
    CHECK(bs[0].kind() == BindingKind::set);
    CHECK(bs[0].key() == key);
    CHECK(!bs[0].has_provider());
    CHECK_EQ(bs[0].origin().line(), at_declaration);
    CHECK(bs[0].tags().empty());
    const std::array<std::string_view, 3> want_tags{"repo:prod", "", "mode:fast, world:mock"};
    const std::array<std::vector<Key>, 3> want_dependencies{
        std::vector<Key>({key_of<Logger>()}), std::vector<Key>(), std::vector<Key>({key_of<NamedPlugin>("extra")})};
    for (std::size_t i = 0; i < want_tags.size(); ++i) {
        const Binding& element = bs[i + 1];
        CHECK(element.kind() == BindingKind::element);
        CHECK(element.key() == key);
        CHECK(element.defects().empty());
        CHECK_EQ(tag_string(element), want_tags[i]);
        CHECK(element.provider().dependencies() == want_dependencies[i]);
        CHECK_EQ(element.origin().line(), at_declaration + 1 + i);
    }
    // a name applies to the set and to every element
    const Module named = module(s.named("main"));
    CHECK_EQ(named.size(), std::size_t{4});
    for (const Binding& b : named.bindings()) {
        CHECK(b.key() == key_of<Set<Plugin>>("main"));
    }
    const Binding empty = only(many<Plugin>());
    CHECK(empty.kind() == BindingKind::set);
    CHECK(empty.defects().empty());
    // an element of a class, by its constructor
    const std::vector<Binding> constructed = module(many<Plugin>().add<NamedPlugin>()).bindings();
    REQUIRE_EQ(constructed.size(), std::size_t{2});
    CHECK(constructed[1].provider().result() == type_id<NamedPlugin>());
    CHECK(constructed[1].provider().dependencies() == std::vector<Key>({key_of<std::string>()}));

    const std::vector<Binding> values = module(many<std::string>().named("words").add_value("a").add_value("b")).bindings();
    REQUIRE_EQ(values.size(), std::size_t{3});
    CHECK(values[1].key() == key_of<Set<std::string>>("words"));
    CHECK(values[1].provider().result() == type_id<std::string>());
    Produced<std::string> word(values[2].provider(), {});
    REQUIRE(word.ok());
    CHECK_EQ(word.value(), "b");

    want_definition_error("bad tag on an element",
                          many<Plugin>().add([] { return NamedPlugin("x"); }).tagged(no_choice_of<Repo>()),
                          "a value that is not an enumerator");
}

// ---- modifications ----

// TestModify of module_test.go. A modification changes its component in place or returns the
// component that replaces it. Its first parameter takes exactly the type of the key: the wider
// parameter that Gore accepts, an interface for an implementation, is another key here.
TEST(modify_binds_a_function_to_the_component_it_changes) {
    const auto append = [](Logger& log, const Dsn& dsn) { log.prefix += dsn.value; };
    const Key key = key_of<Logger>("main");
    const std::vector<std::pair<std::string, ModifierDsl<Logger>>> definitions{
        {"named first", modify<Logger>().named("main").by(append)},
        {"named last", modify<Logger>().by(append).named("main")},
        {"a functoid", modify<Logger>().by(functoid(append)).named("main")},
    };
    for (const auto& [name, definition] : definitions) {
        const Binding b = only(definition.tagged(Repo::prod));
        CHECK(b.kind() == BindingKind::modify);
        CHECK(b.key() == key);
        CHECK(b.defects().empty());
        CHECK_EQ(tag_string(b), "repo:prod");
        // the first parameter is the component under its key; the rest are dependencies
        expect(b.provider().dependencies() == std::vector<Key>({key, key_of<Dsn>()}),
               std::format("{} depends on {}", name, keys_string(b.provider().dependencies(), ", ")),
               std::source_location::current());
        Logger log{"a"};
        Dsn dsn{"b"};
        CHECK(run_in_place(b.provider(), {&log, &dsn}));
        CHECK_EQ(log.prefix, "ab");
    }

    const Binding replacing =
        only(modify<Logger>().named("main").by([](const Logger& log, const Dsn& dsn) { return Logger{log.prefix + dsn.value}; }));
    CHECK(replacing.defects().empty());
    CHECK(replacing.provider().dependencies() == std::vector<Key>({key, key_of<Dsn>()}));
    Logger log{"a"};
    Dsn dsn{"b"};
    Produced<Logger> replaced(replacing.provider(), {&log, &dsn});
    REQUIRE(replaced.ok());
    CHECK_EQ(replaced.value().prefix, "ab");
    CHECK_EQ(log.prefix, "a");

    want_valid("a fallible function",
               modify<PgRepo>().by([](PgRepo& repo) -> std::expected<PgRepo, std::string> { return repo; }));
    want_definition_error("no parameter", modify<Logger>().by([] { return Logger{}; }),
                          "has no parameter to receive the fixtures::Logger it modifies");
    want_definition_error("first parameter of another type", modify<Logger>().by([](const Dsn&, Logger& log) { return log; }),
                          "must receive the fixtures::Logger it modifies");
    want_definition_error("first parameter of a base class", modify<PgRepo>().by([](Repository&) {}),
                          "must receive the fixtures::PgRepo it modifies");
    want_definition_error("first parameter is an added dependency",
                          modify<Logger>().by(functoid([] { return Logger{}; }).add_dependency<Logger>()),
                          "must receive the fixtures::Logger it modifies");
}

// ---- origins ----

// TestOriginsPointAtTheDefinition of module_test.go.
TEST(origins_point_at_the_definition) {
    const auto line = next_line();
    const Module m = module(
        make<int>().from_value(1),
        make<int>().named("chain")
            .tagged(Repo::prod)
            .from_value(2),
        modify<int>().by([](int&) {}));
    const std::array<std::uint_least32_t, 3> want{line + 1, line + 2, line + 5};
    REQUIRE_EQ(m.size(), want.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
        const std::source_location& origin = m.bindings()[i].origin();
        CHECK_EQ(origin.line(), want[i]);
        CHECK(std::string_view(origin.file_name()).ends_with("module_test.cpp"));
    }
    // the provider knows where the implementation was given
    constexpr std::uint_least32_t lines_to_the_value = 4;
    CHECK_EQ(m.bindings()[1].provider().origin().line(), line + lines_to_the_value);
    // rendered with the last two elements of the path
    const std::string rendered = m.bindings()[0].to_string();
    CHECK(rendered.ends_with(std::format(" (core/module_test.cpp:{})", line + 1)));
    CHECK_EQ(occurrences(rendered, "/"), std::size_t{1});
    const DefinitionError nowhere{Key(), std::source_location(), "no position"};
    CHECK_EQ(nowhere.to_string(), "unknown position: no position");
    want_valid("the module", m);
}

// ---- value semantics of the DSL ----

// TestDefinitionsAreValues of module_test.go. The loop reassigns a definition of every class of
// the DSL, as the Go test reassigns its four; a modification without its function and a subcontext
// are the classes that Gore does not have.
TEST(definitions_are_values) {
    const std::array<Choice, 6> on{Ax0::on, Ax1::on, Ax2::on, Ax3::on, Ax4::on, Ax5::on};
    constexpr int grown_steps = 3;
    const auto keep = [](int&) {};
    // Grown one step at a time, every step from the value of the step before: what a step shares
    // with the value it was derived from would show in the later steps.
    MakeDsl<Dsn> base = make<Dsn>();
    ElementDsl<int> set = many<int>().add_value(0);
    ModifyDsl<int> unfinished = modify<int>();
    ModifierDsl<int> mod = modify<int>().by(keep);
    BoundDsl<int> bound = make<int>().from_value(1);
    SetDsl<int> grown = many<int>();
    SubcontextDsl<Dsn> sub = make_subcontext<Dsn>(module(make<Dsn>()));
    for (int i = 0; i < grown_steps; ++i) {
        const Choice c = on[static_cast<std::size_t>(i)];
        base = base.tagged(c);
        set = set.tagged(c);
        unfinished = unfinished.tagged(c);
        mod = mod.tagged(c);
        bound = bound.tagged(c).aliased<int>(std::to_string(i));
        grown = grown.add_value(i);
        sub = sub.tagged(c);
    }
    const auto everything = [&] { return module(base, set, mod, bound, grown, sub).to_string(); };
    const std::string before = everything();
    const std::string_view grown_condition = "ax0:on, ax1:on, ax2:on";
    CHECK_EQ(tag_string(only(unfinished.by(keep))), grown_condition);
    CHECK_EQ(tag_string(only(sub)), grown_condition);

    const auto x_base = base.tagged(Ax3::on);
    const auto x_set = set.tagged(Ax3::on);
    const auto x_mod = mod.tagged(Ax3::on);
    const auto x_bound = bound.tagged(Ax3::on);
    const auto x_alias = bound.aliased<int>("x");
    const auto x_grown = grown.add<&element_of_x>();
    const auto x_unfinished = unfinished.tagged(Ax3::on);
    const auto x_sub = sub.tagged(Ax3::on);
    const auto x = [&] { return module(x_base, x_set, x_mod, x_bound, x_alias, x_grown, x_sub).to_string(); };
    const std::string x_before = x();
    // the siblings: derived from the same values, after x
    const Module siblings = module(base.tagged(Ax4::off), set.tagged(Ax4::off), mod.tagged(Ax4::off), bound.tagged(Ax4::off),
                                   bound.aliased<int>("y"), grown.add<&element_of_the_sibling>(),
                                   unfinished.tagged(Ax4::off).by(keep), sub.tagged(Ax4::off));
    constexpr std::size_t tagged_siblings_and_aliases = 9;  // six definitions and three aliases
    CHECK_EQ(occurrences(siblings.to_string(), "ax4:off"), tagged_siblings_and_aliases);

    CHECK_EQ(everything(), before);
    CHECK_EQ(x(), x_before);
    CHECK_EQ(tag_string(only(unfinished.by(keep))), grown_condition);
    // what is derived from x now must see what x was given, not what its siblings were given
    const Module later = module(x_base.named("later"), x_set.named("later"), x_mod.named("later"), x_bound.named("later"),
                                x_alias.named("later"), x_grown.named("later"));
    const std::string text = later.to_string();
    CHECK(!contains(text, "ax4:off"));
    constexpr std::size_t definitions_and_aliases_of_x = 7;  // four definitions and three aliases
    CHECK_EQ(occurrences(text, "ax3:on"), definitions_and_aliases_of_x);
    CHECK(contains(text, "make int@x "));
    CHECK(!contains(text, "make int@y "));
    CHECK(contains(text, "fixtures::element_of_x()"));
    CHECK(!contains(text, "fixtures::element_of_the_sibling()"));
    const std::string_view condition_of_x = "ax0:on, ax1:on, ax2:on, ax3:on";
    CHECK_EQ(tag_string(only(x_unfinished.named("later").by(keep))), condition_of_x);
    CHECK_EQ(tag_string(only(x_sub.named("later"))), condition_of_x);

    // every value of the DSL is a definition of its own, and stays the same definition
    const auto a = make<int>().from_value(1);
    const auto b = a.named("b");
    const auto copy_of_a = a;
    CHECK_EQ(module(a, a, b, b, copy_of_a).size(), std::size_t{2});
    const auto unbound = make<Dsn>();
    CHECK_EQ(module(unbound, unbound, unbound.tagged(Repo::prod)).size(), std::size_t{2});
    // also when it is assigned: the receiver becomes the definition it was given
    MakeDsl<Dsn> assigned_base = make<Dsn>().named("other");
    assigned_base = base;
    ElementDsl<int> assigned_set = many<int>().named("other").add_value(1);
    assigned_set = set;
    ModifierDsl<int> assigned_mod = modify<int>().named("other").by(keep);
    assigned_mod = mod;
    BoundDsl<int> assigned_bound = make<int>().named("other").from_value(2);
    assigned_bound = bound;
    SetDsl<int> assigned_grown = many<int>().named("other");
    assigned_grown = grown;
    SubcontextDsl<Dsn> assigned_sub = make_subcontext<Dsn>(Module()).named("other");
    assigned_sub = sub;
    const Module originals = module(base, set, mod, bound, grown, sub);
    CHECK(module(assigned_base, assigned_set, assigned_mod, assigned_bound, assigned_grown, assigned_sub).bindings() ==
          originals.bindings());
    CHECK_EQ(everything(), before);
    // growing a set keeps its declaration and the elements it had
    const auto s1 = many<int>().add_value(1);
    const auto s2 = s1.add_value(2);
    const auto s3 = s1.add_value(3);
    constexpr std::size_t declaration_and_three_elements = 4;
    CHECK_EQ(module(s1, s2, s3).size(), declaration_and_three_elements);
    // tagging the last element makes it another element, the earlier ones stay
    const auto s4 = s2.tagged(Repo::prod);
    constexpr std::size_t declaration_one_shared_and_two_distinct_elements = 4;
    CHECK_EQ(module(s2, s4).size(), declaration_one_shared_and_two_distinct_elements);
}

// ---- modules ----

// TestModuleOf of module_test.go.
TEST(a_module_takes_every_definition_once_at_its_first_position) {
    const auto a = make<int>().named("a").from_value(1);
    const auto b = make<int>().named("b").from_value(2);
    const auto c = make<int>().named("c").from_value(3);
    const Module base = module(a);
    const Module left = module(base, b);
    const Module right = module(c, base);
    const Module diamond = module(left, right, a);
    std::string names;
    for (const Binding& x : diamond.bindings()) {
        names += x.key().name;
    }
    CHECK_EQ(names, "abc");
    // inclusion is idempotent
    CHECK(module(diamond, diamond).bindings() == diamond.bindings());
    CHECK(module().bindings() == Module().bindings());
    CHECK(module().empty());
    CHECK_EQ(diamond.size(), std::size_t{3});
    CHECK(diamond.definitions() == diamond.bindings());
    // two definitions that look the same are two bindings
    const auto one = [] { return module(make<int>().named("a").from_value(1)); };
    CHECK_EQ(module(one(), one()).size(), std::size_t{2});
    // a copy of the bindings is a copy
    const Module tagged = module(make<int>().tagged(Repo::prod).from_value(1));
    std::vector<Binding> view = tagged.bindings();
    view.clear();
    CHECK(tagged.bindings()[0].key() == key_of<int>());
    CHECK_EQ(tag_string(tagged.bindings()[0]), "repo:prod");

    const std::string text = diamond.to_string();
    CHECK_EQ(occurrences(text, "\n"), std::size_t{2});
    CHECK(text.starts_with("make int@a := value() -> int (core/module_test.cpp:"));
}

// TestOverriddenBy of module_test.go.
TEST(overridden_by_replaces_the_definitions_of_a_key) {
    const auto prod = make<int>().named("k").tagged(Repo::prod).from_value(1);
    const auto dummy = make<int>().named("k").tagged(Repo::dummy).from_value(2);
    const auto other = make<int>().named("other").from_value(3);
    const auto mod = modify<int>().named("k").by([](int& i) { ++i; });
    const auto set = many<int>().named("s").add_value(1);
    const Module base = module(prod, dummy, other, mod, set);

    const auto test = make<int>().named("k").from_value(10);
    const auto mod2 = modify<int>().named("k").by([](int& i) { i *= 2; });
    const auto set2 = many<int>().named("s").add_value(2);
    const Module over = module(test, mod2, set2);

    const Module got = base.overridden_by(over);
    // every tagged variant of k is replaced; the modifications and the elements of both stay, in
    // order; the declaration of the set is replaced by the overriding one
    CHECK_EQ(summary(got), "make int@other|modify int@k|element dicxx::Set<int>@s|make int@k|modify int@k|"
                           "set dicxx::Set<int>@s|element dicxx::Set<int>@s");
    CHECK(got.bindings() == std::vector<Binding>({module(other).bindings()[0], module(mod).bindings()[0],
                                                  module(set).bindings()[1], module(test).bindings()[0],
                                                  module(mod2).bindings()[0], module(set2).bindings()[0],
                                                  module(set2).bindings()[1]}));
    // overriding twice by the same module changes nothing
    CHECK(got.overridden_by(over).bindings() == got.bindings());
    // the empty module is neutral
    CHECK(base.overridden_by(Module()).bindings() == base.bindings());
    CHECK(Module().overridden_by(base).bindings() == base.bindings());
    CHECK_EQ(describe(got.validate()), "");

    // a faulty definition is never dropped by an override
    constexpr std::size_t beyond_the_parameters = 5;
    const Module faulty = module(make<int>().named("k").from([] { return 1; }).annotate_arg(beyond_the_parameters, "x"),
                                 make<int>().named("k").tagged(no_choice_of<Repo>()).from_value(2));
    CHECK_EQ(faulty.overridden_by(over).validate().size(), std::size_t{2});
    // a single component overriding a set leaves the elements behind, which is reported
    const Module single = module(make<Set<int>>().named("s").from_value(Set<int>()));
    want_definition_error("set overridden by a single component", base.overridden_by(single),
                          "bound as a single component here and as a set at core/module_test.cpp:");
}

// TestValidateReportsKindConflicts of module_test.go.
TEST(validate_reports_a_key_that_is_bound_in_two_ways) {
    const auto at_single = next_line();
    const auto single = make<Set<Plugin>>().from_value(Set<Plugin>());
    const auto at_set = next_line();
    const auto set = many<Plugin>().add([] { return NamedPlugin("a"); });
    const auto at_modify = next_line();
    const auto modification = modify<Set<Plugin>>().by([](Set<Plugin>&) {});

    const std::vector<DefinitionError> errors = module(set, single, modification, set).validate();
    REQUIRE_EQ(errors.size(), std::size_t{2});
    CHECK(errors[0].key == key_of<Set<Plugin>>());
    CHECK_EQ(errors[0].origin.line(), at_single);
    CHECK_EQ(errors[0].message,
             std::format("the key is bound as a single component here and as a set at core/module_test.cpp:{}", at_set));
    CHECK(errors[1].key == key_of<Set<Plugin>>());
    CHECK_EQ(errors[1].origin.line(), at_modify);
    CHECK_EQ(errors[1].message,
             std::format("a set cannot be modified (the set is declared at core/module_test.cpp:{}): add an element instead",
                         at_set));
    CHECK_EQ(errors[0].to_string(),
             std::format("core/module_test.cpp:{}: binding of dicxx::Set<fixtures::Plugin>: {}", at_single, errors[0].message));
    // modifying another key
    want_valid("a modification of the type of the elements", module(set, modify<Plugin>().by([](Plugin&) {})));
    // several mistakes of one binding are several errors
    constexpr std::size_t beyond_the_parameters = 5;
    const std::vector<DefinitionError> both =
        module(make<int>().tagged(no_choice_of<Repo>()).from([] { return 1; }).annotate_arg(beyond_the_parameters, "x"))
            .validate();
    CHECK_EQ(both.size(), std::size_t{2});
}

// ---- the gate of the milestone: composition does not change its operands ----

// TestCompositionDoesNotMutateItsOperands of module_test.go, with another generator of random
// numbers and therefore another sequence of modules.
TEST(composition_does_not_change_its_operands) {
    constexpr std::uint32_t seed = 11;
    constexpr int steps_to_take = 3000;
    constexpr std::size_t largest_remembered = 150;  // unions of unions grow without bound otherwise
    constexpr std::size_t pool_limit = 60;
    constexpr std::size_t pool_kept = 40;
    constexpr int steps_between_text_checks = 50;
    constexpr std::uint32_t names = 6;
    constexpr std::size_t beyond_the_parameters = 5;

    std::mt19937 random(seed);
    const auto below = [&](std::uint32_t bound) { return static_cast<std::uint32_t>(random() % bound); };
    const std::array<std::vector<Choice>, 3> axes{std::vector<Choice>({P::p0, P::p1, P::p2}),
                                                  std::vector<Choice>({Q::q0, Q::q1}), std::vector<Choice>({R::r0, R::r1})};
    const auto tags = [&] {
        std::vector<Choice> out;
        for (const std::vector<Choice>& axis : axes) {
            if (below(3) == 0) {
                out.push_back(axis[below(static_cast<std::uint32_t>(axis.size()))]);
            }
        }
        return out;
    };
    const auto name = [&] { return "k" + std::to_string(below(names)); };
    const auto definition = [&]() -> Module {
        const std::uint32_t kind = below(6);
        const std::string key_name = name();
        switch (kind) {
        case 0:
        case 1: {
            const std::vector<Choice> condition = tags();
            return module(tagged_with(make<int>().named(key_name), condition).from_value(static_cast<int>(below(1000))));
        }
        case 2:
            return module(tagged_with(modify<int>().named(key_name), tags()).by([](int&) {}));
        case 3:
            return module(tagged_with(many<int>().named(key_name + "s").add_value(1), tags()).add_value(2));
        case 4:
            return module(make<int>().named(key_name).from([] { return 1; }).annotate_arg(beyond_the_parameters, "faulty"));
        default:
            return module(make<int>().named(key_name).from_value(1).aliased<int>(name() + "alias"));
        }
    };

    struct Known {
        Module module;
        std::vector<Binding> ids;
        std::string text;
    };
    std::vector<Known> pool;
    const auto remember = [&](const Module& m) {
        if (m.size() <= largest_remembered) {
            pool.push_back(Known{m, m.bindings(), m.to_string()});
        }
    };
    int steps = 0;
    const auto check = [&](std::string_view what, std::source_location where = std::source_location::current()) {
        ++steps;
        for (std::size_t i = 0; i < pool.size(); ++i) {
            const Known& known = pool[i];
            // which definitions, in which order: after every step; their content: now and then
            const bool same = known.module.bindings() == known.ids &&
                              (steps % steps_between_text_checks != 0 || known.module.to_string() == known.text);
            if (!same) {
                require(false, std::format("after {}, module {} changed:\nwas\n{}\nis\n{}", what, i, known.text,
                                           known.module.to_string()), where);
            }
        }
        ::testing::check(true, what, where);
    };
    const auto pick = [&]() -> Module { return pool[below(static_cast<std::uint32_t>(pool.size()))].module; };

    remember(Module());
    for (int step = 0; step < steps_to_take; ++step) {
        switch (below(4)) {
        case 0: {  // a fresh module of a few definitions
            Module fresh;
            for (std::uint32_t left = below(4) + 1; left > 0; --left) {
                fresh = module(fresh, definition());
            }
            remember(fresh);
            check("module of definitions");
            break;
        }
        case 1:
        case 2: {  // union
            const Module a = pick();
            const Module b = pick();
            const Module c = pick();
            const Module u = module(a, b);
            bool complete = true;
            for (const Module* operand : {&a, &b}) {
                for (const Binding& x : operand->bindings()) {
                    complete = complete && has(u, x);
                }
            }
            REQUIRE(complete);
            // the union is the set of its operands' bindings and starts with its first operand
            REQUIRE(u.size() <= a.size() + b.size());
            REQUIRE(module(u, a, b).bindings() == u.bindings());
            REQUIRE(std::vector<Binding>(u.bindings().begin(), u.bindings().begin() + static_cast<std::ptrdiff_t>(a.size())) ==
                    a.bindings());
            // inclusion is associative
            REQUIRE(module(module(a, b), c).bindings() == module(a, module(b, c)).bindings());
            remember(u);
            check("module of modules");
            break;
        }
        default: {  // override
            const Module a = pick();
            const Module o = pick();
            const Module v = a.overridden_by(o);
            std::vector<Key> replaced;
            bool kept_the_overriding = true;
            for (const Binding& x : o.bindings()) {
                if (x.kind() == BindingKind::make || x.kind() == BindingKind::set) {
                    replaced.push_back(x.key());
                }
                kept_the_overriding = kept_the_overriding && has(v, x);
            }
            REQUIRE(kept_the_overriding);
            bool dropped_what_it_should = true;
            for (const Binding& x : a.bindings()) {
                const bool replaceable = x.kind() == BindingKind::make || x.kind() == BindingKind::set;
                const bool dropped = x.defects().empty() && replaceable &&
                                     std::ranges::find(replaced, x.key()) != replaced.end() && !has(o, x);
                dropped_what_it_should = dropped_what_it_should && has(v, x) != dropped;
            }
            REQUIRE(dropped_what_it_should);
            // override is idempotent and invents no bindings
            REQUIRE(v.size() <= a.size() + o.size());
            REQUIRE(v.overridden_by(o).bindings() == v.bindings());
            remember(v);
            check("overridden_by");
            break;
        }
        }
        if (pool.size() > pool_limit) {
            std::vector<Known> kept(pool.begin(), pool.begin() + 1);
            kept.insert(kept.end(), pool.end() - static_cast<std::ptrdiff_t>(pool_kept), pool.end());
            pool = std::move(kept);
        }
    }
}

// TestKeyNames of module_test.go. A type is named as the compiler prints it, with the standard
// strings under the names that a program uses and the closing brackets of nested templates
// together.
TEST(keys_are_printed_with_the_names_of_their_types) {
    CHECK_EQ(key_of<int>().to_string(), "int");
    CHECK_EQ(key_of<Logger>("main").to_string(), "fixtures::Logger@main");
    CHECK_EQ(key_of<Set<Repository>>().to_string(), "dicxx::Set<fixtures::Repository>");
    CHECK_EQ(key_of<Subcontext<Logger>>().to_string(), "dicxx::Subcontext<fixtures::Logger>");
    CHECK_EQ((key_of<Pair<std::map<std::string, Repository*>, Logger>>("p").to_string()),
             "fixtures::Pair<std::map<std::string, fixtures::Repository*>, fixtures::Logger>@p");
    CHECK_EQ(key_of<std::string>().to_string(), "std::string");
    // closing brackets are printed as they are written, also where the long name of a standard
    // string stood before them
    CHECK_EQ(key_of<Set<std::string>>().to_string(), "dicxx::Set<std::string>");
    CHECK_EQ(key_of<Set<std::string_view>>("views").to_string(), "dicxx::Set<std::string_view>@views");
    CHECK_EQ((key_of<std::map<int, std::vector<int>>>().to_string()), "std::map<int, std::vector<int>>");
    CHECK_EQ(key_of<std::vector<std::vector<std::vector<int>>>>().to_string(), "std::vector<std::vector<std::vector<int>>>");
    CHECK_EQ((key_of<Set<Pair<int, std::vector<std::string>>>>().to_string()),
             "dicxx::Set<fixtures::Pair<int, std::vector<std::string>>>");
    CHECK_EQ(Key().to_string(), "<no type>");
    CHECK_EQ(key_of<int>().named("n").to_string(), "int@n");
    CHECK(key_of<int>().named("n") == key_of<int>("n"));
    CHECK(key_of<int>("n") != key_of<int>());
    CHECK(key_of<Repository>() != key_of<PgRepo>());
}

// TestModuleAxes of module_test.go.
TEST(a_module_lists_the_axes_of_its_bindings) {
    const Module inner = module(make<std::string>().tagged(Scene::managed).from_value("in"));
    const Module m = module(make<int>().tagged(World::mock).from_value(1), make_subcontext<std::string>(inner),
                            make<int>().tagged(Repo::dummy, World::real).from_value(2));
    std::vector<std::string> got;
    for (const Choice& axis : m.axes()) {
        got.push_back(std::string(axis.axis_name()) + "=" + choice_names(axis));
    }
    CHECK_EQ(joined(got, " "), "world=real|mock Scene=managed|given repo=prod|dummy");
    CHECK(Module().axes().empty());

    // a choice made from the erased axis is the choice of the typed one
    const Choice world = m.axes()[0];
    const Module ok = module(make<int>().tagged(World::mock).from_value(1), make<int>().tagged(World::real).from_value(2));
    CHECK(world.with_index(1) == Choice(World::mock));
    const auto planned = plan(ok, Activation{world.with_index(1)}, roots<int>());
    REQUIRE(planned.has_value());
    const Step* made = planned->step(key_of<int>());
    REQUIRE(made != nullptr);
    CHECK(*made->binding == ok.bindings()[0]);
    // and an index that the axis has no choice for is reported when it is used
    const std::int32_t beyond_the_choices = static_cast<std::int32_t>(world.choice_names().size());
    const auto refused = plan(ok, Activation{world.with_index(beyond_the_choices)}, roots<int>());
    REQUIRE(!refused.has_value());
    CHECK_EQ(refused.error().to_string(),
             "invalid activation world:?: a value that is not an enumerator was given as a choice of the axis \"world\"");
}

// The last check of TestModuleAxes of module_test.go, for every way in which an index can miss the
// choices of an axis: such a choice is no choice, nothing that prints it reads past the names of
// the axis, and a condition, an activation or an exclusion that has it is reported.
TEST(an_index_outside_an_axis_is_not_a_choice) {
    const Choice world = World::real;
    const std::int32_t choices = static_cast<std::int32_t>(world.choice_names().size());
    constexpr std::int32_t margin = 3;
    for (std::int32_t index = -margin; index < choices + margin; ++index) {
        const Choice c = world.with_index(index);
        const bool inside = index >= 0 && index < choices;
        REQUIRE_EQ(c.valid(), inside);
        CHECK_EQ(c.index(), inside ? index : Choice::not_a_choice);
        CHECK(c.axis() == world.axis());
        CHECK_EQ(c.axis_name(), "world");
        const std::string name = inside ? std::string(world.choice_names()[static_cast<std::size_t>(index)]) : "?";
        CHECK_EQ(c.name(), name);
        CHECK_EQ(c.to_string(), "world:" + name);
        CHECK_EQ(Activation{c}.to_string(), "world:" + name);
    }
    CHECK(world.with_index(0) == Choice(World::real));
    CHECK(world.with_index(choices) == world.with_index(-margin));
    for (const std::int32_t extreme : {std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()}) {
        CHECK(!world.with_index(extreme).valid());
        CHECK_EQ(world.with_index(extreme).to_string(), "world:?");
    }
    // the default choice has no axis to take a choice of
    CHECK(!Choice().with_index(0).valid());
    CHECK_EQ(Choice().with_index(0).to_string(), ":?");

    const Choice beyond = world.with_index(choices);
    const std::string_view reported = "a value that is not an enumerator was given as a choice of the axis \"world\"";
    const Module tagged = module(make<int>().tagged(beyond).from_value(1));
    want_definition_error("a condition", tagged, reported);
    const auto planned = plan(tagged, Activation(), roots<int>());
    REQUIRE(!planned.has_value());
    CHECK_EQ(planned.error().definition_errors.size(), std::size_t{1});
    const Module ok = module(make<int>().tagged(World::mock).from_value(1), make<int>().tagged(World::real).from_value(2));
    const Report report = verify(ok, Verification().roots<int>().exclude(beyond));
    CHECK(!report.ok());
    REQUIRE_EQ(report.invalid_options.size(), std::size_t{1});
    CHECK_EQ(report.invalid_options[0], std::format("exclusion 0: {}", reported));
    CHECK(!verify(tagged, Verification().roots<int>()).ok());
}

// ---- the same during constant evaluation ----

namespace {

constexpr Module composed() {
    const auto a = make<int>().named("a").from_value(1);
    const auto b = make<int>().named("b").tagged(Repo::prod).from_value(2).aliased<int>("alias");
    const auto set = many<int>().named("s").add_value(1).tagged(Repo::dummy).add_value(2);
    const auto mod = modify<int>().named("a").by([](int& i) { ++i; });
    return module(module(a, b), set, a, mod, module(mod, a));
}

static_assert(summary(composed()) == "make int@a|make int@b {repo:prod}|make int@alias {repo:prod}|set dicxx::Set<int>@s|"
                                     "element dicxx::Set<int>@s {repo:dummy}|element dicxx::Set<int>@s|modify int@a");
// two evaluations make two sets of definitions
static_assert(module(composed(), composed()).size() == 2 * composed().size());

constexpr std::string overridden() {
    const Module base = module(make<int>().named("k").tagged(Repo::prod).from_value(1),
                               make<int>().named("k").tagged(Repo::dummy).from_value(2), many<int>().named("s").add_value(1),
                               modify<int>().named("k").by([](int& i) { ++i; }));
    const Module over = module(make<int>().named("k").from_value(10), many<int>().named("s").add_value(2));
    const Module got = base.overridden_by(over);
    return got.overridden_by(over).bindings() == got.bindings() && got.validate().empty() ? summary(got) : "not idempotent";
}

static_assert(overridden() == "element dicxx::Set<int>@s|modify int@k|make int@k|set dicxx::Set<int>@s|element dicxx::Set<int>@s");

constexpr bool derived_definitions_leave_their_source_as_it_was() {
    const auto bound = make<int>().from_value(1).tagged(Repo::prod).aliased<int>("first");
    const std::string before = module(bound).to_string();
    const auto left = bound.tagged(World::real).aliased<int>("left");
    const auto right = bound.tagged(World::mock).named("right");
    const auto set = many<int>().add_value(1);
    const auto more = set.add_value(2).tagged(Mode::fast);
    // every step makes its binding and its aliases anew; a set keeps its declaration and the
    // elements it had
    const std::size_t bindings_of_the_three = module(bound).size() + module(left).size() + module(right).size();
    constexpr std::size_t declaration_and_two_elements = 3;
    return module(bound).to_string() == before && module(bound, bound, left, right).size() == bindings_of_the_three &&
           summary(module(left)) == "make int {repo:prod, world:real}|make int@first {repo:prod, world:real}|"
                                    "make int@left {repo:prod, world:real}" &&
           summary(module(right)) == "make int@right {repo:prod, world:mock}|make int@first {repo:prod, world:mock}" &&
           module(set, more).size() == declaration_and_two_elements &&
           summary(module(set)) == "set dicxx::Set<int>|element dicxx::Set<int>";
}

static_assert(derived_definitions_leave_their_source_as_it_was());

// reassigned grows a definition of every class by assignment and lists what the last values say.
constexpr std::string reassigned() {
    const std::array<Choice, 2> steps{Repo::prod, World::mock};
    const auto keep = [](int&) {};
    auto base = make<Dsn>();
    auto bound = make<int>().from_value(1);
    SetDsl<int> set = many<int>();
    auto last = many<int>().add_value(0);
    auto unfinished = modify<int>();
    auto mod = modify<int>().named("m").by(keep);
    auto sub = make_subcontext<Dsn>(Module());
    for (const Choice& step : steps) {
        base = base.tagged(step);
        bound = bound.tagged(step).aliased<int>(step.name());
        set = set.add_value(1);
        last = last.tagged(step);
        unfinished = unfinished.tagged(step);
        mod = mod.tagged(step);
        sub = sub.tagged(step);
    }
    return summary(module(base, bound, set, last.named("last"), unfinished.named("u").by(keep), mod, sub));
}

constexpr std::string_view reassigned_definitions =
    "make fixtures::Dsn {repo:prod, world:mock}|make int {repo:prod, world:mock}|make int@prod {repo:prod, world:mock}|"
    "make int@mock {repo:prod, world:mock}|set dicxx::Set<int>|element dicxx::Set<int>|element dicxx::Set<int>|"
    "set dicxx::Set<int>@last|element dicxx::Set<int>@last {repo:prod, world:mock}|modify int@u {repo:prod, world:mock}|"
    "modify int@m {repo:prod, world:mock}|make dicxx::Subcontext<fixtures::Dsn> {repo:prod, world:mock}";

static_assert(reassigned() == reassigned_definitions);

constexpr std::string first_error(const std::vector<DefinitionError>& errors) {
    return errors.empty() ? std::string("valid") : errors[0].message;
}

static_assert(first_error(composed().validate()) == "valid");
static_assert(first_error(module(make<int>().tagged(Repo::prod, Repo::dummy).from_value(1)).validate()) ==
              "two choices of the axis \"repo\": \"prod\" and \"dummy\"");
// the position of a declaration is read during constant evaluation as well
constexpr bool a_clash_of_axis_names_points_at_the_second_enumeration() {
    const std::vector<DefinitionError> errors =
        module(make<int>().tagged(Repo::prod).from_value(1), make<int>().tagged(RepoAgain::prod).from_value(2)).validate();
    return errors.size() == 1 && !errors[0].key.type && errors[0].origin.line() == line_of_repo_again &&
           errors[0].to_string().starts_with("core/module_fixtures.hpp:") &&
           errors[0].to_string().ends_with(
               ": the axis name \"repo\" is used by two enumerations: fixtures::Repo and fixtures::RepoAgain");
}

static_assert(a_clash_of_axis_names_points_at_the_second_enumeration());
static_assert(first_error(module(many<int>().add_value(1), make<Set<int>>().from_value(Set<int>())).validate())
                  .starts_with("the key is bound as a single component here and as a set at core/module_test.cpp:"));
static_assert(Activation({Repo::prod, World::mock}).with(Repo::dummy).to_string() == "repo:dummy, world:mock");

}  // namespace

// What a static_assert above states holds at run time too: the definitions are the same.
TEST(definitions_are_the_same_at_run_time_and_during_constant_evaluation) {
    CHECK_EQ(summary(composed()), "make int@a|make int@b {repo:prod}|make int@alias {repo:prod}|set dicxx::Set<int>@s|"
                                  "element dicxx::Set<int>@s {repo:dummy}|element dicxx::Set<int>@s|modify int@a");
    CHECK_EQ(overridden(), "element dicxx::Set<int>@s|modify int@k|make int@k|set dicxx::Set<int>@s|element dicxx::Set<int>@s");
    CHECK(derived_definitions_leave_their_source_as_it_was());
    CHECK_EQ(reassigned(), reassigned_definitions);
    CHECK(a_clash_of_axis_names_points_at_the_second_enumeration());
}
