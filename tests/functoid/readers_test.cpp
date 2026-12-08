// The readers of the frontend without static reflection (dicxx/detail/reflect_classic.hpp and
// construction_classic.hpp): what each of them reads from a declaration, what it refuses, and
// where it knows less than reflection does.
//
// This program is always compiled with DICXX_NO_REFLECTION, also by a compiler that has static
// reflection: the readers are the same code for every compiler, and are tested under every preset.
// It is built with DICXX_CONSTRUCTOR_DETECTION, as the suite is (cmake/DicxxTesting.cmake): the
// reader of constructors runs only where that macro asks for it. What a class says with
// dicxx_inject is the subject of injection_test.cpp, and the classes that the reader makes by
// another constructor than static reflection does are in tests/core/detection_test.cpp.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <any>
#include <concepts>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>

#include "dicxx/functoid.hpp"
#include "functoid/call.hpp"

#if DICXX_REFLECTION
#error "this test is about the frontend without static reflection: compile it with DICXX_NO_REFLECTION"
#endif

namespace app {

struct Config {
    int port = 8080;
};
struct Logger {
    int lines = 0;
};
// Pinned can be neither copied nor moved, MoveOnly can only be moved.
struct Pinned {
    Pinned() = default;
    Pinned(const Pinned&) = delete;
};
struct MoveOnly {
    MoveOnly() = default;
    MoveOnly(MoveOnly&&) = default;
};

// ---- functions ----

inline int add(int a, const Logger& log, Config* config) { return a + log.lines + config->port; }
inline int quiet(Config& config) noexcept { return config.port; }
struct Maker {
    static Config make(int port) { return Config{port}; }
    int member(int x) const { return x; }
};

// ---- function objects ----

struct Twice {
    int operator()(int x) const { return 2 * x; }
};
struct Quiet {
    int operator()(int x) const noexcept { return x; }
};
struct OnLvalues {
    int operator()(int x) const& { return x; }
};
struct Static {
    static int operator()(int x) { return x + 1; }
};
struct Inherited : Twice {};
struct NotConst {
    int count = 0;
    int operator()(int x) { return x + ++count; }
};
struct OnRvalues {
    int operator()(int x) && { return x; }
};
struct Volatile {
    int operator()(int x) const volatile { return x; }
};
struct Ellipsis {
    int operator()(int x, ...) const { return x; }
};
struct Overloaded {
    int operator()(int x) const { return x; }
    int operator()(long x) const { return static_cast<int>(x); }
};
struct Generic {
    template <class T> T operator()(T x) const { return x; }
};
struct GenericOfTwo {
    template <class T, class U> T operator()(T x, U) const { return x; }
};
struct TemplateOfANumber {
    template <int N> int operator()(int x) const { return x + N; }
};
struct TemplateBesideAFunction {
    int operator()(int x) const { return x; }
    template <class T> T operator()(T x, T) const { return x; }
};
struct NoCallOperator {};
struct FinalWithOne final {
    int operator()(int x) const { return x; }
};
struct FinalWithNone final {};
struct FinalWithSeveral final {
    int operator()(int x) const { return x; }
    int operator()(long x) const { return static_cast<int>(x); }
};
struct FinalGeneric final {
    template <class T> T operator()(T x) const { return x; }
};

// ---- aggregates ----

struct Wiring {
    Logger& log;
    const Config* config;
    Config copy;
    std::string name;
};
struct Nothing {};
struct Nested {
    Wiring wiring;
    int number;
};
struct WithDefaults {
    int retries = 3;
    Logger* log = nullptr;
};
struct ConstMember {
    const int limit;
    const Logger& log;
};
struct Base {};
struct WithBase : Base {
    int number;
};
struct WithTwoBases : Base, Nothing {
    int number;
};
struct BaseWithMember {
    int inherited;
};
// the data members are those of the base class, and the class has none of its own
struct WithBaseAndNoMember : BaseWithMember {};
struct WithTwoBasesAndNoMember : Base, BaseWithMember {};
struct WithABaseOfABase : WithBaseAndNoMember {};
// the base class and the class itself have data members
struct WithMembersInBoth : BaseWithMember {
    int own;
};
// no base class: a first data member whose type can be made from an argument of any type
struct TakesAnything {
    template <class T> TakesAnything(T&&) {}
};
struct StartsWithWhatTakesAnything {
    TakesAnything first;
    int number;
};

// ---- constructors that are read ----

struct ByReference {
    ByReference(Config& config, const Logger& log) : port(config.port + log.lines) {}
    int port;
};
struct ByPointer {
    ByPointer(Config* config, const Logger* log) : port(config->port + log->lines) {}
    int port;
};
// A pointer by value is the component that it points to, taken by its address. A reference to a
// pointer is another dependency: the component that is the pointer itself, a handle.
struct PointerByReference {
    explicit PointerByReference(Config* const& config) : port(config->port) {}
    int port;
};
struct ConstPointerByValue {
    explicit ConstPointerByValue(Config* const config) : port(config->port) {}
    int port;
};
struct PointerByMutableReference {
    explicit PointerByMutableReference(Config*& config) : port(config->port) {}
    int port;
};
struct Explicit {
    explicit Explicit(Config& config) : port(config.port) {}
    int port;
};
class NoDeclaredConstructor {
  public:
    int value() const { return value_; }

  private:
    int value_ = 7;
};
struct WithCopyAndMove {
    explicit WithCopyAndMove(Config& config) : port(config.port) {}
    WithCopyAndMove(const WithCopyAndMove&) = default;
    WithCopyAndMove(WithCopyAndMove&&) = default;
    int port;
};
struct Unmovable {
    explicit Unmovable(Pinned& pinned) : pinned(&pinned) {}
    Unmovable(const Unmovable&) = delete;
    Pinned* pinned;
};
struct Sixteen {
    Sixteen(int& a, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int& p) : sum(a + p) {}
    int sum;
};
struct WithADeletedOne {
    WithADeletedOne(Config&) = delete;
    WithADeletedOne(Config& config, Logger&) : port(config.port) {}
    int port;
};
class WithAPrivateOne {
    WithAPrivateOne(Config&, Logger&) {}

  public:
    explicit WithAPrivateOne(Config& config) : port(config.port) {}
    int port = 0;
};
struct TemplateBesideAConstructor {
    explicit TemplateBesideAConstructor(Config& config) : port(config.port) {}
    template <class T> TemplateBesideAConstructor(const T&, Logger&) {}
    int port = 0;
};
struct BaseOfInheriting {
    explicit BaseOfInheriting(Config& config) : port(config.port) {}
    int port;
};
struct Inheriting : BaseOfInheriting {
    using BaseOfInheriting::BaseOfInheriting;
};

// ---- a constructor beside a constructor template with the same number of parameters ----

// Found by review: a template that asks what its argument converts to was read as the constructor.
// The argument with which the reader tries the class converts to anything, so it met the
// constraint, the template took it, and the conversion that the constraint had tried was read as
// the type of a parameter: "BesideConvertibleToInt(int)".
struct BesideConvertibleToInt {
    explicit BesideConvertibleToInt(Config& config) : port(config.port) {}
    template <std::convertible_to<int> Number> explicit BesideConvertibleToInt(Number&& number) : port(static_cast<int>(number)) {}
    int port;
};
// the other forms of such a constraint; every class has the constructor (Config&)
#define DICXX_TEST_BESIDE_A_TEMPLATE(Name, ...)                         \
    struct Name {                                                        \
        explicit Name(Config& config) : port(config.port) {}             \
        __VA_ARGS__                                                      \
        int port = -1;                                                   \
    }
DICXX_TEST_BESIDE_A_TEMPLATE(BesideConvertibleToDouble, template <std::convertible_to<double> X> explicit BesideConvertibleToDouble(X&&) {});
DICXX_TEST_BESIDE_A_TEMPLATE(BesideConvertibleToReference, template <std::convertible_to<Logger&> X> explicit BesideConvertibleToReference(X&&) {});
DICXX_TEST_BESIDE_A_TEMPLATE(BesideConvertibleToConstReference,
                             template <std::convertible_to<const Logger&> X> explicit BesideConvertibleToConstReference(X&&) {});
DICXX_TEST_BESIDE_A_TEMPLATE(BesideConstructiblePointer,
                             template <class X> requires std::constructible_from<Logger*, X> explicit BesideConstructiblePointer(X&&) {});
DICXX_TEST_BESIDE_A_TEMPLATE(BesideEnableIf,
                             template <class X, class = std::enable_if_t<std::is_convertible_v<X, long>>> explicit BesideEnableIf(X&&) {});
DICXX_TEST_BESIDE_A_TEMPLATE(BesideConvertibleByValue, template <std::convertible_to<int> X> explicit BesideConvertibleByValue(X) {});
// a constraint that the class writes itself, and one after the parameters
DICXX_TEST_BESIDE_A_TEMPLATE(BesideOwnRequirement,
                             template <class X> requires requires(X&& x) { int(static_cast<X&&>(x)); } explicit BesideOwnRequirement(X&&) {});
DICXX_TEST_BESIDE_A_TEMPLATE(BesideTrailingRequirement,
                             template <class X> explicit BesideTrailingRequirement(X&&) requires std::is_convertible_v<X, int> {});
// a default template argument that converts
DICXX_TEST_BESIDE_A_TEMPLATE(BesideDefaultTemplateArgument,
                             template <class X, int = sizeof(int(std::declval<X>()))> explicit BesideDefaultTemplateArgument(X&&) {});
#undef DICXX_TEST_BESIDE_A_TEMPLATE
// the constructor takes a reference to const, and the template asks for the same type without
struct ConstReferenceBesideATemplate {
    explicit ConstReferenceBesideATemplate(const Config& config) : port(config.port) {}
    template <std::convertible_to<Config&> X> explicit ConstReferenceBesideATemplate(X&&) {}
    int port = -1;
};
// a template beside the constructor that takes any argument
struct BesideATemplateOfAnything {
    explicit BesideATemplateOfAnything(Config& config) : port(config.port) {}
    template <class X> explicit BesideATemplateOfAnything(X&&) {}
    int port = -1;
};
// such a template alone: the class has no constructor to read
struct OnlyAConvertibleTemplate {
    template <std::convertible_to<int> Number> explicit OnlyAConvertibleTemplate(Number&&) {}
};
// a template that refuses what converts: it takes the argument of the reader as it is
struct TemplateOfWhatDoesNotConvert {
    template <class X>
        requires(!std::convertible_to<X, std::string>)
    explicit TemplateOfWhatDoesNotConvert(X&&) {}
};

// ---- parameters that are taken by value ----

struct ByValue {
    ByValue(Config config, Logger log) : port(config.port + log.lines) {}
    int port;
};
struct ByConstValue {
    explicit ByConstValue(const Config config) : port(config.port) {}
    int port;
};
struct ByStandardValues {
    ByStandardValues(std::string text, std::string_view view, std::vector<int> numbers, std::function<int()> function,
                     std::shared_ptr<Config> shared, int number)
        : size(text.size() + view.size() + numbers.size() + static_cast<std::size_t>(function() + shared->port + number)) {}
    std::size_t size;
};
// types with a constructor template of their own, which asks what its argument converts to
struct ByOptionalAndVariant {
    ByOptionalAndVariant(std::optional<int> number, std::variant<int, std::string> either)
        : sum(number.value_or(0) + static_cast<int>(either.index())) {}
    int sum;
};
struct ByTuple {
    explicit ByTuple(std::tuple<int> one) : first(std::get<0>(one)) {}
    int first;
};
struct ByRvalue {
    explicit ByRvalue(Config&& config) : port(config.port) {}
    int port;
};

// ---- constructors that are not found ----

struct PinnedByValue {
    explicit PinnedByValue(Pinned) {}
};
struct MoveOnlyByValue {
    explicit MoveOnlyByValue(MoveOnly) {}
};
struct UniqueByValue {
    explicit UniqueByValue(std::unique_ptr<Config>) {}
};
struct AnyByValue {
    explicit AnyByValue(std::any) {}
};
struct SameNumberOfParameters {
    explicit SameNumberOfParameters(Config&) {}
    explicit SameNumberOfParameters(Logger&) {}
};
struct TwoNumbersOfParameters {
    explicit TwoNumbersOfParameters(Config&) {}
    TwoNumbersOfParameters(Config&, Logger&) {}
};
struct DefaultArgument {
    explicit DefaultArgument(Config& config, int retries = 3) : port(config.port + retries) {}
    int port;
};
struct OnlyDefaultArguments {
    explicit OnlyDefaultArguments(int retries = 3) : retries(retries) {}
    int retries;
};
class Private {
    explicit Private(Config&) {}

  public:
    static Private make(Config& config) { return Private(config); }
};
struct ForwardingTemplate {
    template <class T> explicit ForwardingTemplate(T&&) {}
};
struct ConstReferenceTemplate {
    template <class T> explicit ConstReferenceTemplate(const T&) {}
};
struct ReferenceTemplate {
    template <class T> explicit ReferenceTemplate(T&) {}
};
struct Seventeen {
    Seventeen(int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&) {}
};
struct Abstract {
    virtual ~Abstract() = default;
    virtual void run() = 0;
};

// ---- where the reader finds something that reflection does not ----

struct PackOfReferences {
    template <class... Ts> explicit PackOfReferences(Ts&...) {}
};

// ---- where something takes an argument as it is, and no constructor is read beside it ----

struct WithAnEllipsis {
    explicit WithAnEllipsis(Config& config, ...) : port(config.port) {}
    int port;
};
// a constructor, and a constructor template that takes any number of arguments: none as well
struct PackBesideAConstructor {
    explicit PackBesideAConstructor(Config& config) : port(config.port) {}
    template <class... Arguments> explicit PackBesideAConstructor(Arguments&&...) {}
    int port = 0;
};
// the same with a first parameter that is no part of the pack
struct PackAfterAParameter {
    PackAfterAParameter(Config&, Logger&) {}
    template <class... Arguments> explicit PackAfterAParameter(Config&, Arguments&&...) {}
};
// a constructor, and a constructor template whose last parameter has a default argument
struct DefaultedTemplateBesideAConstructor {
    DefaultedTemplateBesideAConstructor(Config&, Logger&) {}
    template <class Any = int> explicit DefaultedTemplateBesideAConstructor(Config&, Any&& = 0) {}
};
// two constructors, of which one ends with an ellipsis
struct OverloadedOnAnEllipsis {
    OverloadedOnAnEllipsis(Config&, Logger&) {}
    explicit OverloadedOnAnEllipsis(Config&, ...) {}
};

}  // namespace app

namespace {

using dicxx::constructor;
using dicxx::functoid;
using dicxx::Key;
using dicxx::key_of;
using dicxx::detail::call_operator_kind;
using dicxx::detail::CallOperatorKind;
using dicxx::detail::Construction;
using dicxx::detail::construction_of;
using dicxx::detail::constructible_from_components;
using dicxx::detail::TypeList;
using support::Called;

std::vector<Key> keys_of(const dicxx::Provider& provider) {
    std::vector<Key> out;
    for (const dicxx::Param& p : provider.params()) {
        out.push_back(p.key);
    }
    return out;
}

// read_as holds when the constructor of T was found and its parameters were read as Ps.
template <class T, class... Ps>
constexpr bool read_as = construction_of<T> == Construction::constructor &&
                         std::is_same_v<typename dicxx::detail::ConstructionParameters<T, Construction::constructor>::Params, TypeList<Ps...>>;

}  // namespace

// ---- functions ----

TEST(a_function_is_read_from_the_type_of_its_pointer) {
    auto f = functoid<&app::add>();
    static_assert(std::is_same_v<decltype(f), dicxx::Functoid<int>>);
    // the types, as components; the declaration is not seen, so no parameter has a name
    CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<int>(), key_of<app::Logger>(), key_of<app::Config>()}));
    CHECK_EQ(f.provider().to_string(), "app::add(int, app::Logger, app::Config) -> int");
    int a = 1;
    app::Logger log{2};
    app::Config config{3};
    Called run(f, {&a, &log, &config});
    REQUIRE(run.ok());
    CHECK_EQ(run.value(), 6);
    // annotate_arg gives the name that the declaration cannot carry
    CHECK_EQ(f.annotate_arg(0, "lhs").provider().to_string(), "app::add(int@lhs, app::Logger, app::Config) -> int");
}

TEST(a_function_that_does_not_throw_and_a_static_member_function) {
    auto quiet = functoid<&app::quiet>();
    CHECK_EQ(quiet.provider().to_string(), "app::quiet(app::Config) -> int");
    auto make = functoid<&app::Maker::make>();
    CHECK_EQ(make.provider().to_string(), "app::Maker::make(int) -> app::Config");
    int port = 9;
    Called run(make, {&port});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().port, 9);
    // a pointer that is a value is read in the same way, and called through the value
    auto by_value = functoid(&app::quiet);
    CHECK(keys_of(by_value.provider()) == std::vector<Key>({key_of<app::Config>()}));
}

// ---- call operators ----

// what is told about the call operator of a class
static_assert(call_operator_kind<app::Twice>() == CallOperatorKind::readable);
static_assert(call_operator_kind<app::Quiet>() == CallOperatorKind::readable);
static_assert(call_operator_kind<app::OnLvalues>() == CallOperatorKind::readable);
static_assert(call_operator_kind<app::Static>() == CallOperatorKind::readable);
static_assert(call_operator_kind<app::Inherited>() == CallOperatorKind::readable);
static_assert(call_operator_kind<app::FinalWithOne>() == CallOperatorKind::readable);
static_assert(call_operator_kind<app::NotConst>() == CallOperatorKind::not_const);
static_assert(call_operator_kind<app::OnRvalues>() == CallOperatorKind::not_const);
static_assert(call_operator_kind<app::Volatile>() == CallOperatorKind::unreadable);
static_assert(call_operator_kind<app::Ellipsis>() == CallOperatorKind::unreadable);
static_assert(call_operator_kind<app::Overloaded>() == CallOperatorKind::several);
static_assert(call_operator_kind<app::Generic>() == CallOperatorKind::a_template);
static_assert(call_operator_kind<app::GenericOfTwo>() == CallOperatorKind::a_template);
static_assert(call_operator_kind<app::FinalGeneric>() == CallOperatorKind::a_template);
static_assert(call_operator_kind<app::NoCallOperator>() == CallOperatorKind::none);
static_assert(call_operator_kind<int>() == CallOperatorKind::none);
// A template that takes a number is not recognised as a template: the class is known to have a
// call operator, and it counts as several.
static_assert(call_operator_kind<app::TemplateOfANumber>() == CallOperatorKind::several);
// Limit: a call operator beside a call operator template cannot be named alone. Reflection reads
// it; here the class is one with a template.
static_assert(call_operator_kind<app::TemplateBesideAFunction>() == CallOperatorKind::a_template);
// Nothing can be derived from a final class, which is how a call operator is seen that cannot be
// named: none and several are not told apart.
static_assert(call_operator_kind<app::FinalWithNone>() == CallOperatorKind::not_told);
static_assert(call_operator_kind<app::FinalWithSeveral>() == CallOperatorKind::not_told);

TEST(a_closure_is_read_from_its_call_operator) {
    auto plain = functoid([](int a, const app::Logger& log) { return a + log.lines; });
    CHECK(keys_of(plain.provider()) == std::vector<Key>({key_of<int>(), key_of<app::Logger>()}));
    // a closure that captures, one that does not throw, and one with a static call operator
    auto capturing = functoid([offset = 10](app::Config* config) noexcept { return config->port + offset; });
    CHECK(keys_of(capturing.provider()) == std::vector<Key>({key_of<app::Config>()}));
    app::Config config{5};
    Called captured(capturing, {&config});
    REQUIRE(captured.ok());
    CHECK_EQ(captured.value(), 15);
    auto fixed = functoid([](int a) static { return a + 1; });
    int a = 1;
    Called called(fixed, {&a});
    REQUIRE(called.ok());
    CHECK_EQ(called.value(), 2);
    static_assert(call_operator_kind<decltype([](int) {})>() == CallOperatorKind::readable);
    static_assert(call_operator_kind<decltype([](int) mutable {})>() == CallOperatorKind::not_const);
    static_assert(call_operator_kind<decltype([](auto) {})>() == CallOperatorKind::a_template);
    static_assert(call_operator_kind<decltype([](auto, auto...) {})>() == CallOperatorKind::a_template);
}

TEST(a_function_object_is_read_from_its_call_operator) {
    int x = 5;
    for (const dicxx::Functoid<int>& f :
         {functoid(app::Twice{}), functoid(app::Quiet{}), functoid(app::OnLvalues{}), functoid(app::Static{}),
          functoid(app::Inherited{}), functoid(app::FinalWithOne{})}) {
        CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<int>()}));
        Called run(f, {&x});
        CHECK(run.ok());
    }
    Called twice(functoid(app::Inherited{}), {&x});
    REQUIRE(twice.ok());
    CHECK_EQ(twice.value(), 10);
}

TEST(a_call_operator_that_is_not_read_is_declared) {
    // functoid<Signature>(callable) says what the reader cannot tell
    int x = 5;
    Called generic(functoid<int(int)>(app::Generic{}), {&x});
    REQUIRE(generic.ok());
    CHECK_EQ(generic.value(), 5);
    long wide = 6;
    Called overloaded(functoid<int(long)>(app::Overloaded{}), {&wide});
    REQUIRE(overloaded.ok());
    CHECK_EQ(overloaded.value(), 6);
    CHECK(keys_of(functoid<int(long)>(app::Overloaded{}).provider()) == std::vector<Key>({key_of<long>()}));
    Called unreadable(functoid<int(int)>(app::Volatile{}), {&x});
    REQUIRE(unreadable.ok());
    CHECK_EQ(unreadable.value(), 5);
    Called of_a_final_class(functoid<int(int)>(app::FinalWithSeveral{}), {&x});
    REQUIRE(of_a_final_class.ok());
    CHECK_EQ(of_a_final_class.value(), 5);
}

// ---- aggregates ----

static_assert(construction_of<app::Wiring> == Construction::aggregate);
static_assert(construction_of<app::Nothing> == Construction::aggregate);
static_assert(construction_of<app::Nested> == Construction::aggregate);
static_assert(construction_of<app::WithDefaults> == Construction::aggregate);
static_assert(construction_of<app::ConstMember> == Construction::aggregate);
static_assert(std::is_same_v<dicxx::detail::members_t<app::Wiring>, TypeList<app::Logger&, const app::Config*, app::Config, std::string>>);
static_assert(std::is_same_v<dicxx::detail::members_t<app::Nothing>, TypeList<>>);
static_assert(std::is_same_v<dicxx::detail::members_t<app::ConstMember>, TypeList<const int, const app::Logger&>>);
// an aggregate with a base class is refused, as with reflection: with or without data members of
// its own, with one base class or several
static_assert(construction_of<app::WithBase> == Construction::aggregate_with_bases);
static_assert(construction_of<app::WithTwoBases> == Construction::aggregate_with_bases);
static_assert(!constructible_from_components<app::WithBase>());
// Found by review: a class whose data members are those of a base class was taken for an aggregate
// without one. Its members are read as if they were its own, and it can be initialised with
// them, by brace elision; that it has a base class is seen by initialising it with something that
// converts to a base class and to nothing else.
static_assert(construction_of<app::WithBaseAndNoMember> == Construction::aggregate_with_bases);
static_assert(construction_of<app::WithTwoBasesAndNoMember> == Construction::aggregate_with_bases);
static_assert(construction_of<app::WithABaseOfABase> == Construction::aggregate_with_bases);
static_assert(!constructible_from_components<app::WithBaseAndNoMember>());
// A class whose base class and which itself have data members is refused in the same words: its
// members cannot be read at all, and are not asked for.
static_assert(construction_of<app::WithMembersInBoth> == Construction::aggregate_with_bases);
// A data member that can be made from anything is no base class.
static_assert(construction_of<app::StartsWithWhatTakesAnything> == Construction::aggregate);
static_assert(std::is_same_v<dicxx::detail::members_t<app::StartsWithWhatTakesAnything>, TypeList<app::TakesAnything, int>>);

TEST(an_aggregate_is_read_from_its_data_members) {
    auto f = constructor<app::Wiring>();
    // one component per data member, in the order of their declaration, and no names
    CHECK_EQ(f.provider().to_string(), "app::Wiring(app::Logger, app::Config, app::Config, std::string) -> app::Wiring");
    app::Logger log{4};
    app::Config config{5};
    std::string name = "wired";
    Called run(f, {&log, &config, &config, &name});
    REQUIRE(run.ok());
    CHECK(&run.value().log == &log);
    CHECK(run.value().config == &config);
    CHECK_EQ(run.value().copy.port, 5);
    CHECK_EQ(run.value().name, "wired");

    CHECK(constructor<app::Nothing>().provider().params().empty());
    // a member that is an aggregate itself is one component
    CHECK(keys_of(constructor<app::Nested>().provider()) == std::vector<Key>({key_of<app::Wiring>(), key_of<int>()}));
    // a default member initialiser is not seen: the member is a component like the others
    CHECK(keys_of(constructor<app::WithDefaults>().provider()) == std::vector<Key>({key_of<int>(), key_of<app::Logger>()}));
    CHECK(keys_of(constructor<app::ConstMember>().provider()) == std::vector<Key>({key_of<int>(), key_of<app::Logger>()}));
}

// ---- constructors ----

// what is read exactly: references, pointers, and the number of parameters
static_assert(read_as<app::ByReference, app::Config&, const app::Logger&>);
static_assert(read_as<app::ByPointer, app::Config*, const app::Logger*>);
// Found by review: a reference to a const pointer was read as the pointer, so the class received
// the component that the pointer points to, where reflection passes the component that is the
// pointer. A pointer by value causes the conversion to a reference to a pointer that is not const,
// and only that one is read as the pointer.
static_assert(read_as<app::PointerByReference, app::Config* const&>);
static_assert(read_as<app::ConstPointerByValue, app::Config*>);
// Limit: a reference to a pointer that is not const, "Config*&", is the same conversion as the
// pointer by value, and is read as that. The class cannot be constructed from a pointer that is
// passed by value, which is seen: it has no constructor that is found, and declares it.
static_assert(construction_of<app::PointerByMutableReference> == Construction::no_public_constructor);
static_assert(read_as<app::Explicit, app::Config&>);
static_assert(read_as<app::NoDeclaredConstructor>);
static_assert(read_as<app::WithCopyAndMove, app::Config&>);
static_assert(read_as<app::Unmovable, app::Pinned&>);
static_assert(read_as<app::Sixteen, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&>);
// a constructor that is deleted or private is left aside, as with reflection
static_assert(read_as<app::WithADeletedOne, app::Config&, app::Logger&>);
static_assert(read_as<app::WithAPrivateOne, app::Config&>);
// Limit: no constructor is read beside a constructor template that takes any argument, also when
// the template takes another number of arguments than the constructor. Reflection reads the
// constructor; here the class is refused, and declares it.
static_assert(construction_of<app::TemplateBesideAConstructor> == Construction::constructor_template);
// A constructor template that takes as many arguments as the constructor, and whose constraint
// asks what its argument converts to, is left aside too. The arguments of the reader convert only
// where the reader constructs the class: no constraint is met by converting one.
static_assert(read_as<app::BesideConvertibleToInt, app::Config&>);
static_assert(read_as<app::BesideConvertibleToDouble, app::Config&>);
static_assert(read_as<app::BesideConvertibleToReference, app::Config&>);
static_assert(read_as<app::BesideConvertibleToConstReference, app::Config&>);
static_assert(read_as<app::BesideConstructiblePointer, app::Config&>);
static_assert(read_as<app::BesideEnableIf, app::Config&>);
static_assert(read_as<app::BesideConvertibleByValue, app::Config&>);
static_assert(read_as<app::BesideOwnRequirement, app::Config&>);
static_assert(read_as<app::BesideTrailingRequirement, app::Config&>);
static_assert(read_as<app::BesideDefaultTemplateArgument, app::Config&>);
static_assert(read_as<app::ConstReferenceBesideATemplate, const app::Config&>);
// Limit: a template that takes any argument is chosen before a constructor with as many
// parameters, and the constructor is not seen. With static reflection the template is left aside
// and the constructor is read; here the class is refused, and declares the constructor.
static_assert(construction_of<app::BesideATemplateOfAnything> == Construction::constructor_template);
static_assert(!constructible_from_components<app::BesideATemplateOfAnything>());
// Such a template is no constructor with a parameter of the type that it asks for: a class that
// has nothing else has no constructor to read.
static_assert(construction_of<app::OnlyAConvertibleTemplate> == Construction::no_public_constructor);
// A template that takes the argument of the reader as it is has no parameter to read, whatever
// its constraint tried on the way.
static_assert(construction_of<app::TemplateOfWhatDoesNotConvert> == Construction::constructor_template);

TEST(the_one_constructor_of_a_class_is_found) {
    auto f = constructor<app::ByReference>();
    CHECK_EQ(f.provider().to_string(), "app::ByReference(app::Config, app::Logger) -> app::ByReference");
    app::Config config{5};
    app::Logger log{2};
    Called by_reference(f, {&config, &log});
    REQUIRE(by_reference.ok());
    CHECK_EQ(by_reference.value().port, 7);

    Called by_pointer(constructor<app::ByPointer>(), {&config, &log});
    REQUIRE(by_pointer.ok());
    CHECK_EQ(by_pointer.value().port, 7);

    Called defaulted(constructor<app::NoDeclaredConstructor>(), {});
    REQUIRE(defaulted.ok());
    CHECK_EQ(defaulted.value().value(), 7);

    // the object is constructed in place: the class needs neither a copy nor a move constructor
    app::Pinned pinned;
    Called unmovable(constructor<app::Unmovable>(), {&pinned});
    REQUIRE(unmovable.ok());
    CHECK(unmovable.value().pinned == &pinned);

    // DICXX_CONSTRUCTOR_PARAMETERS_MAX parameters are the most that are tried
    CHECK_EQ(dicxx::detail::constructor_parameters_max, std::size_t{16});
    CHECK_EQ(constructor<app::Sixteen>().provider().params().size(), std::size_t{16});
}

TEST(a_reference_to_a_pointer_is_the_component_that_is_the_pointer) {
    auto by_reference = constructor<app::PointerByReference>();
    CHECK_EQ(by_reference.provider().to_string(), "app::PointerByReference(app::Config*) -> app::PointerByReference");
    CHECK(keys_of(by_reference.provider()) == std::vector<Key>({key_of<app::Config*>()}));
    app::Config config{5};
    app::Config* handle = &config;
    Called with_the_handle(by_reference, {&handle});
    REQUIRE(with_the_handle.ok());
    CHECK_EQ(with_the_handle.value().port, 5);

    // a pointer by value, const or not, is the component that it points to
    auto by_value = constructor<app::ConstPointerByValue>();
    CHECK(keys_of(by_value.provider()) == std::vector<Key>({key_of<app::Config>()}));
    Called with_the_component(by_value, {&config});
    REQUIRE(with_the_component.ok());
    CHECK_EQ(with_the_component.value().port, 5);

    // the class that takes a reference to a pointer that is not const says so itself
    auto declared = dicxx::constructor_with<app::PointerByMutableReference, app::Config*&>();
    CHECK(keys_of(declared.provider()) == std::vector<Key>({key_of<app::Config*>()}));
    Called with_the_declared(declared, {&handle});
    REQUIRE(with_the_declared.ok());
    CHECK_EQ(with_the_declared.value().port, 5);
}

TEST(a_constructor_is_read_beside_a_template_that_asks_what_its_argument_converts_to) {
    auto f = constructor<app::BesideConvertibleToInt>();
    // the class is made from the configuration, as it is with static reflection, and not from a
    // number that happens to be a component
    CHECK_EQ(f.provider().to_string(), "app::BesideConvertibleToInt(app::Config) -> app::BesideConvertibleToInt");
    CHECK(keys_of(f.provider()) == std::vector<Key>({key_of<app::Config>()}));
    app::Config config{250};
    Called run(f, {&config});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().port, 250);
    Called by_value(constructor<app::BesideConvertibleByValue>(), {&config});
    REQUIRE(by_value.ok());
    CHECK_EQ(by_value.value().port, 250);
    // beside a template that takes anything the constructor is named
    Called named(dicxx::constructor_with<app::BesideATemplateOfAnything, app::Config&>(), {&config});
    REQUIRE(named.ok());
    CHECK_EQ(named.value().port, 250);
}

// Limit: a parameter that is taken by value is read as a reference. The component is the same,
// and it is copied all the same: by the constructor, from the reference.
static_assert(read_as<app::ByValue, app::Config&, app::Logger&>);
static_assert(read_as<app::ByConstValue, app::Config&>);
static_assert(read_as<app::ByStandardValues, std::string&, std::string_view&, std::vector<int>&, std::function<int()>&,
                      std::shared_ptr<app::Config>&, int&>);
// A parameter type that has a constructor template of its own, which asks what its argument
// converts to, is read like any other that is taken by value: that template does not take the
// argument of the reader, which converts for the reader alone.
static_assert(read_as<app::ByOptionalAndVariant, std::optional<int>&, std::variant<int, std::string>&>);
static_assert(read_as<app::ByTuple, std::tuple<int>&>);
// An rvalue reference is read as what it is, and refused like everywhere else.
static_assert(read_as<app::ByRvalue, app::Config&&>);
static_assert(!constructible_from_components<app::ByRvalue>());

TEST(a_parameter_taken_by_value_is_read_as_a_reference_and_receives_a_copy) {
    auto f = constructor<app::ByValue>();
    // what the plan shows is the component, which is the same for both readings
    CHECK_EQ(f.provider().to_string(), "app::ByValue(app::Config, app::Logger) -> app::ByValue");
    app::Config config{5};
    app::Logger log{2};
    Called run(f, {&config, &log});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().port, 7);
    // the components are untouched
    CHECK_EQ(config.port, 5);

    std::string text = "ab";
    std::string_view view = "cde";
    std::vector<int> numbers{1, 2, 3, 4};
    std::function<int()> function = [] { return 10; };
    std::shared_ptr<app::Config> shared = std::make_shared<app::Config>(app::Config{100});
    int number = 1000;
    Called standard(constructor<app::ByStandardValues>(), {&text, &view, &numbers, &function, &shared, &number});
    REQUIRE(standard.ok());
    CHECK_EQ(standard.value().size, std::size_t{2 + 3 + 4 + 10 + 100 + 1000});
    // the shared pointer was copied, not moved from
    CHECK_EQ(shared.use_count(), 1L);
    CHECK(shared != nullptr);

    std::optional<int> optional = 40;
    std::variant<int, std::string> either = std::string("text");
    auto by_templates = constructor<app::ByOptionalAndVariant>();
    CHECK(keys_of(by_templates.provider()) ==
          std::vector<Key>({key_of<std::optional<int>>(), (key_of<std::variant<int, std::string>>())}));
    Called made(by_templates, {&optional, &either});
    REQUIRE(made.ok());
    CHECK_EQ(made.value().sum, 41);
}

// Limit: a parameter that is taken by value and whose type cannot be copied. With reflection the
// library says that the type cannot be copied; here the constructor is not found at all.
static_assert(construction_of<app::PinnedByValue> == Construction::no_public_constructor);
static_assert(construction_of<app::MoveOnlyByValue> == Construction::no_public_constructor);
static_assert(construction_of<app::UniqueByValue> == Construction::no_public_constructor);
// Limit: a parameter that is taken by value and whose type has a constructor template that takes
// an argument of any type, as std::any has. The argument of the reader is then made into the
// parameter in two ways, by its own conversion and by that template, and the constructor is not
// found.
static_assert(construction_of<app::AnyByValue> == Construction::no_public_constructor);
// Limit: two constructors with the same number of parameters are ambiguous for an argument that
// converts to anything: neither is found.
static_assert(construction_of<app::SameNumberOfParameters> == Construction::no_public_constructor);
// Limit: a class that can be constructed from two numbers of arguments has two constructors, or
// one with a default argument. The two are not told apart, and neither is chosen.
static_assert(construction_of<app::TwoNumbersOfParameters> == Construction::several_constructors);
static_assert(construction_of<app::DefaultArgument> == Construction::several_constructors);
static_assert(construction_of<app::OnlyDefaultArguments> == Construction::several_constructors);
// Limit: a private constructor cannot be called from the library, and is not seen to exist.
static_assert(construction_of<app::Private> == Construction::no_public_constructor);
// Limit: a constructor template takes an argument as it is. One that takes it by forwarding or by
// const reference is recognised by that; one that takes an lvalue reference is not seen at all.
static_assert(construction_of<app::ForwardingTemplate> == Construction::constructor_template);
static_assert(construction_of<app::ConstReferenceTemplate> == Construction::constructor_template);
static_assert(construction_of<app::ReferenceTemplate> == Construction::no_public_constructor);
// Found by review: a constructor beside a constructor template that takes any number of
// arguments, or whose last parameter has a default argument, was read as the template called with
// the fewest arguments: PackBesideAConstructor() where reflection reads
// PackBesideAConstructor(Config&), and no diagnostic. What takes an argument as it is may take
// fewer arguments too, so a number of arguments that converts every one says nothing of a
// constructor beside it. Such a class is refused, and declares the constructor.
static_assert(construction_of<app::PackBesideAConstructor> == Construction::constructor_template);
static_assert(construction_of<app::PackAfterAParameter> == Construction::constructor_template);
static_assert(construction_of<app::DefaultedTemplateBesideAConstructor> == Construction::constructor_template);
static_assert(!constructible_from_components<app::PackBesideAConstructor>());
static_assert(!constructible_from_components<app::PackAfterAParameter>());
static_assert(!constructible_from_components<app::DefaultedTemplateBesideAConstructor>());
// Found by review: of two constructors of which one ends with an ellipsis, Clang 23 read the one
// with the ellipsis, where reflection and GCC say that there are several. An ellipsis takes an
// argument as it is, like a template. GCC counts two numbers of arguments first and says
// "several constructors"; both compilers refuse the class.
static_assert(!constructs(construction_of<app::OverloadedOnAnEllipsis>));
static_assert(!constructible_from_components<app::OverloadedOnAnEllipsis>());
#if defined(__clang__)
static_assert(construction_of<app::OverloadedOnAnEllipsis> == Construction::constructor_template);
#else
static_assert(construction_of<app::OverloadedOnAnEllipsis> == Construction::several_constructors);
#endif
// Limit: more parameters than DICXX_CONSTRUCTOR_PARAMETERS_MAX are not tried.
static_assert(construction_of<app::Seventeen> == Construction::no_public_constructor);
// what is no class that can be constructed is told as with reflection
static_assert(construction_of<app::Abstract> == Construction::abstract_type);
static_assert(construction_of<int> == Construction::not_a_class);
static_assert(construction_of<app::Config*> == Construction::not_a_class);

// none of them is a component that binds by its type alone
static_assert(!constructible_from_components<app::PinnedByValue>());
static_assert(!constructible_from_components<app::AnyByValue>());
static_assert(!constructible_from_components<app::SameNumberOfParameters>());
static_assert(!constructible_from_components<app::DefaultArgument>());
static_assert(!constructible_from_components<app::Private>());
static_assert(!constructible_from_components<app::ForwardingTemplate>());

TEST(a_constructor_that_is_not_found_is_named_with_its_parameter_types) {
    // constructor_with<T, Ps...>() makes the call that the reader could not find
    app::Config config{5};
    app::Logger log{2};
    int retries = 4;
    Called with_default(dicxx::constructor_with<app::DefaultArgument, app::Config&>(), {&config});
    REQUIRE(with_default.ok());
    CHECK_EQ(with_default.value().port, 8);
    Called without_default(dicxx::constructor_with<app::DefaultArgument, app::Config&, int>(), {&config, &retries});
    REQUIRE(without_default.ok());
    CHECK_EQ(without_default.value().port, 9);

    auto same_number = dicxx::constructor_with<app::SameNumberOfParameters, app::Logger&>();
    CHECK_EQ(same_number.provider().to_string(), "app::SameNumberOfParameters(app::Logger) -> app::SameNumberOfParameters");
    auto two_numbers = dicxx::constructor_with<app::TwoNumbersOfParameters, app::Config&, app::Logger&>();
    CHECK(keys_of(two_numbers.provider()) == std::vector<Key>({key_of<app::Config>(), key_of<app::Logger>()}));
    Called called(two_numbers, {&config, &log});
    CHECK(called.ok());

    std::any any = 3;
    Called by_any(dicxx::constructor_with<app::AnyByValue, std::any>(), {&any});
    CHECK(by_any.ok());
    // a function does the same for a class whose constructor is private
    Called by_function(functoid<&app::Private::make>(), {&config});
    CHECK(by_function.ok());
}

// Where this reader finds a constructor and reflection finds none: a constructor that the class
// inherits, and a constructor template whose pack is empty and takes no argument of the reader.
static_assert(read_as<app::Inheriting, app::Config&>);
static_assert(read_as<app::PackOfReferences>);
// Limit: a constructor with an ellipsis takes an argument as it is, like a template that takes
// any. Reflection reads the parameters before the ellipsis; here the class is refused.
static_assert(construction_of<app::WithAnEllipsis> == Construction::constructor_template);

TEST(an_inherited_constructor_is_found) {
    app::Config config{5};
    Called run(constructor<app::Inheriting>(), {&config});
    REQUIRE(run.ok());
    CHECK_EQ(run.value().port, 5);
}
