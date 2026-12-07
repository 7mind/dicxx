// Mistakes in definitions that the compiler refuses. Each case is compiled on its own, with its
// macro defined, and the build checks the text of the diagnostic.
//
// The cases are the definition errors of module_test.go of Gore (github.com/7mind/gore, MIT
// licence) at revision 742f5dd that cannot be written here as a module that validate() would
// judge; every case names the Go test it comes from.
#include <string>

#include "core/module_fixtures.hpp"
#include "dicxx/module.hpp"

namespace misuse {

using namespace dicxx;
using namespace fixtures;

enum class NoChoices {};
enum class OneValueTwice { first, again = first };
enum class OneNameTwice { first, second [[=dicxx::named("first")]] };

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
enum class NothingLeft { first [[=dicxx::no_choice]], second [[=dicxx::no_choice]] };
const Module m = module(make<int>().tagged(NothingLeft::first).from_value(1));
#elif defined(MISUSE_AXIS_WITHOUT_A_NAME)
// TestFaultyAxisDeclarationsAreReportedOncePerAxis, "an axis needs a name"
enum class [[=dicxx::named("")]] NoName { only };
const Module m = module(make<int>().tagged(NoName::only).from_value(1));
#elif defined(MISUSE_CHOICE_WITHOUT_A_NAME)
// TestFaultyAxisDeclarationsAreReportedOncePerAxis, "has an empty choice"
enum class Blank { first, second [[=dicxx::named("")]] };
const Module m = module(make<int>().tagged(Blank::first).from_value(1));
#elif defined(MISUSE_AXIS_NAME_WITH_A_COLON)
// TestFaultyAxisDeclarationsAreReportedOncePerAxis, "must not contain"
enum class [[=dicxx::named("a:b")]] Colon { only };
const Module m = module(make<int>().tagged(Colon::only).from_value(1));
#elif defined(MISUSE_AXIS_NAME_WITH_A_SPACE)
// TestFaultyAxisDeclarationsAreReportedOncePerAxis, "must not contain"
enum class [[=dicxx::named("two words")]] Space { only };
const Module m = module(make<int>().tagged(Space::only).from_value(1));
#elif defined(MISUSE_CHOICE_NAME_WITH_A_COMMA)
// The name of a choice is printed beside the name of its axis, so it is held to the same rule.
enum class Comma { first, second [[=dicxx::named("b,c")]] };
const Module m = module(make<int>().tagged(Comma::first).from_value(1));
#elif defined(MISUSE_CHOICE_NAME_WITH_A_TAB)
enum class Tab { first [[=dicxx::named("a\tb")]], second };
const Module m = module(make<int>().tagged(Tab::second).from_value(1));
#elif defined(MISUSE_AXIS_NAME_WITH_A_LINE_BREAK)
// Whitespace is more than the space and the tab: where an activation is read from text the end of
// a line ends an item as well, so a name with one in it could not be read back.
enum class [[=dicxx::named("two\nlines")]] LineBreak { only };
const Module m = module(make<int>().tagged(LineBreak::only).from_value(1));
#elif defined(MISUSE_CHOICE_NAME_WITH_A_CARRIAGE_RETURN)
enum class Return { first, second [[=dicxx::named("b\rc")]] };
const Module m = module(make<int>().tagged(Return::first).from_value(1));
#elif defined(MISUSE_NONE)
// Names that dicxx::named gives to an axis and to a choice, with punctuation that separates
// nothing in what is printed.
enum class [[=dicxx::named("repo-kind")]] Punctuated { plain, blue_green [[=dicxx::named("blue/green.2")]] };
const Module m = module(
    make<Repository>().from<&open>(), make<PgRepo>().named("released").from_resource(&open, &close).aliased<Repository>("released"),
    many<Plugin>().add<&new_audit_plugin>().use<NamedPlugin>(), modify<Logger>().by([](Logger& log) { log.prefix += "!"; }),
    make<int>().tagged(Repo::prod).from_value(1), make<int>().tagged(Scene::provided, Punctuated::blue_green).from_value(2));
#else
#error "define the case to compile"
#endif

}  // namespace misuse

int main() { return misuse::m.empty() ? 1 : 0; }
