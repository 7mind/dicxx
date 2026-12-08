// Mistakes in definitions that the compiler refuses. Each case is compiled on its own, with its
// macro defined, and the build checks the text of the diagnostic.
//
// The cases are the definition errors of module_test.go of Gore (github.com/7mind/gore, MIT
// licence) at revision 742f5dd that cannot be written here as a module that validate() would
// judge; every case names the Go test it comes from.
//
// The names of an axis and of its choices come from annotations. Without static reflection, where
// an annotation cannot be written, an AxisDeclaration says the same, and the same mistakes are
// refused.
#include <string>

#include "core/module_fixtures.hpp"
#include "dicxx/module.hpp"

namespace misuse {

using namespace dicxx;
using namespace fixtures;

enum class NoChoices {};
enum class OneValueTwice { first, again = first };
#if DICXX_REFLECTION
enum class OneNameTwice { first, second [[=dicxx::named("first")]] };
#else
enum class OneNameTwice { first, second };
constexpr auto dicxx_axis(OneNameTwice) { return AxisDeclaration<OneNameTwice>().choice(OneNameTwice::second, "first"); }
#endif

inline PgRepo open(const Dsn& dsn) { return PgRepo(dsn); }
inline void close(PgRepo&) {}
inline void close_logger(Logger&) {}

#if defined(MISUSE_NO_IMPLEMENTATION)
// TestMake, "no implementation": without one a binding makes the class itself
const Module m = module(make<int>());
#elif defined(MISUSE_NO_IMPLEMENTATION_OF_AN_INTERFACE)
// TestMake, "no implementation"
const Module m = module(make<Repository>());
#elif defined(MISUSE_NOT_A_FUNCTION)
// TestMake, "not a function"
const Module m = module(make<int>().from(42));
#elif defined(MISUSE_RESULT_NOT_ASSIGNABLE)
// TestMake, "result not assignable"
const Module m = module(make<Repository>().from<&new_service>());
#elif defined(MISUSE_FUNCTOID_NOT_ASSIGNABLE)
// TestMake, "functoid not assignable"
const Module m = module(make<Repository>().from(functoid<&new_service>()));
#elif defined(MISUSE_REFERENCE_NOT_ASSIGNABLE)
// TestMake, "reference not assignable"
const Module m = module(make<Repository>().use<Logger>());
#elif defined(MISUSE_RESOURCE_OF_ANOTHER_TYPE)
// TestResourceBindings, "resource of another type"
const Module m = module(make<Logger>().from_resource(&open, &close));
#elif defined(MISUSE_RELEASE_OF_ANOTHER_TYPE)
// TestResourceBindings, "plain constructor in FromResource": the nearest mistake, a pair of
// functions that is not an acquisition and its release
const Module m = module(make<Repository>().from_resource(&open, &close_logger));
#elif defined(MISUSE_ALIAS_OF_ANOTHER_TYPE)
// TestAliases, "alias of another type"
const Module m = module(make<PgRepo>().from<&open>().aliased<Logger>());
#elif defined(MISUSE_ALIAS_THAT_WOULD_BE_A_COPY)
// Found by review: a type that is merely constructible from the component is no other name for it
struct Port {
    int value = 8080;
};
struct PortText {
    PortText(const Port& port) : text(std::to_string(port.value)) {}
    std::string text;
};
const Module m = module(make<Port>().from_value(Port{}).aliased<PortText>());
#elif defined(MISUSE_USE_THAT_WOULD_BE_A_COPY)
struct Port {
    int value = 8080;
};
struct PortText {
    PortText(const Port& port) : text(std::to_string(port.value)) {}
    std::string text;
};
const Module m = module(make<Port>().from_value(Port{}), make<PortText>().use<Port>());
#elif defined(MISUSE_ELEMENT_USE_THAT_WOULD_BE_A_COPY)
struct Port {
    int value = 8080;
};
struct PortText {
    PortText(const Port& port) : text(std::to_string(port.value)) {}
    std::string text;
};
const Module m = module(make<Port>().from_value(Port{}), many<PortText>().use<Port>());
#elif defined(MISUSE_ELEMENT_OF_ANOTHER_TYPE)
// TestSets, "element of another type"
const Module m = module(many<Plugin>().add<&new_service>());
#elif defined(MISUSE_ELEMENT_REFERENCE_OF_ANOTHER_TYPE)
// TestSets, "reference of another type"
const Module m = module(many<Plugin>().use<Logger>());
#elif defined(MISUSE_MODIFICATION_WITHOUT_A_FUNCTION)
// TestModify, "no function"
const Module m = module(modify<Logger>());
#elif defined(MISUSE_MODIFICATION_RESULT_OF_ANOTHER_TYPE)
// TestModify, "result of another type"
const Module m = module(modify<Logger>().by([](Logger& log) { return Dsn{log.prefix}; }));
#elif defined(MISUSE_MODIFICATION_NOT_A_FUNCTION)
// TestModify, "not a function"
const Module m = module(modify<Logger>().by(5));
#elif defined(MISUSE_AXIS_WITHOUT_CHOICES)
// TestFaultyAxisDeclarationsAreReportedOncePerAxis, "has no choices"
const Module m = module(make<int>().tagged(NoChoices{}).from_value(1));
#elif defined(MISUSE_AXIS_WITH_ONE_VALUE_TWICE)
// TestFaultyAxisDeclarationsAreReportedOncePerAxis, "lists the choice twice"
const Module m = module(make<int>().tagged(OneValueTwice::first).from_value(1));
#elif defined(MISUSE_AXIS_WITH_ONE_NAME_TWICE)
// TestFaultyAxisDeclarationsAreReportedOncePerAxis, "lists the choice twice"
const Module m = module(make<int>().tagged(OneNameTwice::first).from_value(1));
#elif defined(MISUSE_AXIS_WITH_NO_CHOICE_LEFT)
// every enumerator is kept out of the choices
#if DICXX_REFLECTION
enum class NothingLeft { first [[=dicxx::no_choice]], second [[=dicxx::no_choice]] };
#else
enum class NothingLeft { first, second };
constexpr auto dicxx_axis(NothingLeft) {
    return AxisDeclaration<NothingLeft>().no_choice(NothingLeft::first).no_choice(NothingLeft::second);
}
#endif
const Module m = module(make<int>().tagged(NothingLeft::first).from_value(1));
#elif defined(MISUSE_AXIS_WITHOUT_A_NAME)
// TestFaultyAxisDeclarationsAreReportedOncePerAxis, "an axis needs a name"
#if DICXX_REFLECTION
enum class [[=dicxx::named("")]] NoName { only };
#else
enum class NoName { only };
constexpr auto dicxx_axis(NoName) { return AxisDeclaration<NoName>().named(""); }
#endif
const Module m = module(make<int>().tagged(NoName::only).from_value(1));
#elif defined(MISUSE_CHOICE_WITHOUT_A_NAME)
// TestFaultyAxisDeclarationsAreReportedOncePerAxis, "has an empty choice"
#if DICXX_REFLECTION
enum class Blank { first, second [[=dicxx::named("")]] };
#else
enum class Blank { first, second };
constexpr auto dicxx_axis(Blank) { return AxisDeclaration<Blank>().choice(Blank::second, ""); }
#endif
const Module m = module(make<int>().tagged(Blank::first).from_value(1));
#elif defined(MISUSE_AXIS_NAME_WITH_A_COLON)
// TestFaultyAxisDeclarationsAreReportedOncePerAxis, "must not contain"
#if DICXX_REFLECTION
enum class [[=dicxx::named("a:b")]] Colon { only };
#else
enum class Colon { only };
constexpr auto dicxx_axis(Colon) { return AxisDeclaration<Colon>().named("a:b"); }
#endif
const Module m = module(make<int>().tagged(Colon::only).from_value(1));
#elif defined(MISUSE_AXIS_NAME_WITH_A_SPACE)
// TestFaultyAxisDeclarationsAreReportedOncePerAxis, "must not contain"
#if DICXX_REFLECTION
enum class [[=dicxx::named("two words")]] Space { only };
#else
enum class Space { only };
constexpr auto dicxx_axis(Space) { return AxisDeclaration<Space>().named("two words"); }
#endif
const Module m = module(make<int>().tagged(Space::only).from_value(1));
#elif defined(MISUSE_CHOICE_NAME_WITH_A_COMMA)
// The name of a choice is printed beside the name of its axis, so it is held to the same rule.
#if DICXX_REFLECTION
enum class Comma { first, second [[=dicxx::named("b,c")]] };
#else
enum class Comma { first, second };
constexpr auto dicxx_axis(Comma) { return AxisDeclaration<Comma>().choice(Comma::second, "b,c"); }
#endif
const Module m = module(make<int>().tagged(Comma::first).from_value(1));
#elif defined(MISUSE_CHOICE_NAME_WITH_A_TAB)
#if DICXX_REFLECTION
enum class Tab { first [[=dicxx::named("a\tb")]], second };
#else
enum class Tab { first, second };
constexpr auto dicxx_axis(Tab) { return AxisDeclaration<Tab>().choice(Tab::first, "a\tb"); }
#endif
const Module m = module(make<int>().tagged(Tab::second).from_value(1));
#elif defined(MISUSE_AXIS_NAME_WITH_A_LINE_BREAK)
// Whitespace is more than the space and the tab: where an activation is read from text the end of
// a line ends an item as well, so a name with one in it could not be read back.
#if DICXX_REFLECTION
enum class [[=dicxx::named("two\nlines")]] LineBreak { only };
#else
enum class LineBreak { only };
constexpr auto dicxx_axis(LineBreak) { return AxisDeclaration<LineBreak>().named("two\nlines"); }
#endif
const Module m = module(make<int>().tagged(LineBreak::only).from_value(1));
#elif defined(MISUSE_CHOICE_NAME_WITH_A_CARRIAGE_RETURN)
#if DICXX_REFLECTION
enum class Return { first, second [[=dicxx::named("b\rc")]] };
#else
enum class Return { first, second };
constexpr auto dicxx_axis(Return) { return AxisDeclaration<Return>().choice(Return::second, "b\rc"); }
#endif
const Module m = module(make<int>().tagged(Return::first).from_value(1));
#elif defined(MISUSE_AXIS_DECLARED_WITHOUT_A_NAME)
// An AxisDeclaration is held to the rules of the annotations by both frontends: the cases from
// here on are written with one, with and without static reflection.
enum class Declared { only };
constexpr auto dicxx_axis(Declared) { return AxisDeclaration<Declared>().named(""); }
const Module m = module(make<int>().tagged(Declared::only).from_value(1));
#elif defined(MISUSE_CHOICE_DECLARED_WITHOUT_A_NAME)
enum class Declared { first, second };
constexpr auto dicxx_axis(Declared) { return AxisDeclaration<Declared>().choice(Declared::second, ""); }
const Module m = module(make<int>().tagged(Declared::first).from_value(1));
#elif defined(MISUSE_AXIS_DECLARED_WITH_A_COLON)
enum class Declared { first, second };
constexpr auto dicxx_axis(Declared) { return AxisDeclaration<Declared>().named("a:b"); }
const Module m = module(make<int>().tagged(Declared::first).from_value(1));
#elif defined(MISUSE_CHOICE_DECLARED_WITH_THE_NAME_OF_ANOTHER)
enum class Declared { first, second };
constexpr auto dicxx_axis(Declared) { return AxisDeclaration<Declared>().choice(Declared::second, "first"); }
const Module m = module(make<int>().tagged(Declared::first).from_value(1));
#elif defined(MISUSE_AXIS_DECLARED_WITH_NO_CHOICE_LEFT)
enum class Declared { first, second };
constexpr auto dicxx_axis(Declared) { return AxisDeclaration<Declared>().no_choice(Declared::first).no_choice(Declared::second); }
const Module m = module(make<int>().tagged(Declared::first).from_value(1));
#elif defined(MISUSE_AXIS_DECLARATION_OF_NO_ENUMERATOR)
// the declaration names a choice for a value that no enumerator has
enum class Declared { first, second };
constexpr auto dicxx_axis(Declared) { return AxisDeclaration<Declared>().choice(static_cast<Declared>(7), "seventh"); }
const Module m = module(make<int>().tagged(Declared::first).from_value(1));
#elif defined(MISUSE_AXIS_DECLARATION_OF_A_DISTANT_ENUMERATOR)
// An enumerator with a value beyond DICXX_ENUMERATOR_MAX is not found without static reflection.
// A declaration that speaks of it is refused there, and says where enumerators are looked for;
// with static reflection the case compiles.
enum class Declared { near = 1, distant = 1000 };
constexpr auto dicxx_axis(Declared) { return AxisDeclaration<Declared>().choice(Declared::distant, "far"); }
const Module m = module(make<int>().tagged(Declared::near).from_value(1));
#elif defined(MISUSE_NONE)
// Names that dicxx::named gives to an axis and to a choice, with punctuation that separates
// nothing in what is printed.
#if DICXX_REFLECTION
enum class [[=dicxx::named("repo-kind")]] Punctuated { plain, blue_green [[=dicxx::named("blue/green.2")]] };
#else
enum class Punctuated { plain, blue_green };
constexpr auto dicxx_axis(Punctuated) {
    return AxisDeclaration<Punctuated>().named("repo-kind").choice(Punctuated::blue_green, "blue/green.2");
}
#endif
const Module m = module(
    make<Repository>().from<&open>(), make<PgRepo>().named("released").from_resource(&open, &close).aliased<Repository>("released"),
    many<Plugin>().add<&new_audit_plugin>().use<NamedPlugin>(), modify<Logger>().by([](Logger& log) { log.prefix += "!"; }),
    make<int>().tagged(Repo::prod).from_value(1), make<int>().tagged(Scene::provided, Punctuated::blue_green).from_value(2));
#else
#error "define the case to compile"
#endif

}  // namespace misuse

int main() { return misuse::m.empty() ? 1 : 0; }
