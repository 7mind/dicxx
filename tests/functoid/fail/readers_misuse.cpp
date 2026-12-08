// What the frontend without static reflection refuses at compile time, and the words it uses.
// Each case is compiled on its own, with its macro and DICXX_NO_REFLECTION defined, and the build
// checks the text of the diagnostic.
//
// Most cases are classes that static reflection reads: here the reader does not find their
// constructor, and the diagnostic names the forms that say it (dicxx_inject, constructor_with, a
// function).
#include <memory>

#include "dicxx/functoid.hpp"

#if DICXX_REFLECTION
#error "these cases are about the frontend without static reflection: compile them with DICXX_NO_REFLECTION"
#endif

namespace misuse {

struct Config {
    int port = 0;
};
struct Logger {};

struct OneConstructor {
    explicit OneConstructor(Config& config) : port(config.port) {}
    int port;
};
struct Declared {
    using dicxx_inject = void(Config&);
    explicit Declared(Config& config) : port(config.port) {}
    Declared(Config& config, Logger&) : port(config.port) {}
    int port;
};
struct Aggregate {
    Config& config;
    Logger* log;
};

struct SameNumberOfParameters {
    explicit SameNumberOfParameters(Config&) {}
    explicit SameNumberOfParameters(Logger&) {}
};
struct DefaultArgument {
    explicit DefaultArgument(Config&, int = 3) {}
};
class Private {
    explicit Private(Config&) {}
};
struct ForwardingTemplate {
    template <class T> explicit ForwardingTemplate(T&&) {}
};
struct UniqueByValue {
    explicit UniqueByValue(std::unique_ptr<Config>) {}
};
struct ByRvalue {
    explicit ByRvalue(Config&&) {}
};

struct Overloaded {
    int operator()(int x) const { return x; }
    int operator()(long x) const { return static_cast<int>(x); }
};
struct FinalWithSeveral final {
    int operator()(int x) const { return x; }
    int operator()(long x) const { return static_cast<int>(x); }
};
struct Volatile {
    int operator()(int x) const volatile { return x; }
};
struct NoCallOperator {};
struct FunctionBesideATemplate {
    int operator()(int x) const { return x; }
    template <class T> T operator()(T x, T) const { return x; }
};
struct WithAMember {
    int member(int x) const { return x; }
};
// a constant pointer to a function that points to none
inline constexpr int (*no_function)(int) = nullptr;
// a constructor, and a constructor template with as many parameters that takes any argument
struct TemplateBesideAConstructor {
    explicit TemplateBesideAConstructor(Config&) {}
    template <class T> explicit TemplateBesideAConstructor(T&&) {}
};
// a constructor, and a constructor template that takes any number of arguments
struct PackBesideAConstructor {
    explicit PackBesideAConstructor(Config&) {}
    template <class... Arguments> explicit PackBesideAConstructor(Arguments&&...) {}
};
// two constructors, of which one ends with an ellipsis
struct OverloadedOnAnEllipsis {
    OverloadedOnAnEllipsis(Config&, Logger&) {}
    explicit OverloadedOnAnEllipsis(Config&, ...) {}
};

#if defined(MISUSE_SAME_NUMBER_OF_PARAMETERS)
auto f = dicxx::constructor<SameNumberOfParameters>();
#elif defined(MISUSE_DEFAULT_ARGUMENT)
auto f = dicxx::constructor<DefaultArgument>();
#elif defined(MISUSE_PRIVATE_CONSTRUCTOR)
auto f = dicxx::constructor<Private>();
#elif defined(MISUSE_CONSTRUCTOR_TEMPLATE)
auto f = dicxx::constructor<ForwardingTemplate>();
#elif defined(MISUSE_VALUE_THAT_CANNOT_BE_COPIED)
auto f = dicxx::constructor<UniqueByValue>();
#elif defined(MISUSE_RVALUE_PARAMETER_OF_A_CONSTRUCTOR)
auto f = dicxx::constructor<ByRvalue>();
#elif defined(MISUSE_CONSTRUCTOR_NOT_DECLARED)
// compiled without DICXX_CONSTRUCTOR_DETECTION, as a user compiles
auto f = dicxx::constructor<OneConstructor>();
#elif defined(MISUSE_SEVERAL_CALL_OPERATORS)
auto f = dicxx::functoid(Overloaded{});
#elif defined(MISUSE_CALL_OPERATORS_OF_A_FINAL_CLASS)
auto f = dicxx::functoid(FinalWithSeveral{});
#elif defined(MISUSE_VOLATILE_CALL_OPERATOR)
auto f = dicxx::functoid(Volatile{});
#elif defined(MISUSE_NO_CALL_OPERATOR)
auto f = dicxx::functoid(NoCallOperator{});
#elif defined(MISUSE_FUNCTION_BESIDE_A_TEMPLATE)
auto f = dicxx::functoid(FunctionBesideATemplate{});
#elif defined(MISUSE_MEMBER_FUNCTION)
auto f = dicxx::functoid<&WithAMember::member>();
#elif defined(MISUSE_NULL_FUNCTION)
auto f = dicxx::functoid<no_function>();
#elif defined(MISUSE_TEMPLATE_BESIDE_A_CONSTRUCTOR)
auto f = dicxx::constructor<TemplateBesideAConstructor>();
#elif defined(MISUSE_PACK_BESIDE_A_CONSTRUCTOR)
auto f = dicxx::constructor<PackBesideAConstructor>();
#elif defined(MISUSE_OVERLOADED_ON_AN_ELLIPSIS)
auto f = dicxx::constructor<OverloadedOnAnEllipsis>();
#elif defined(MISUSE_NONE)
// the control: what is declared, an aggregate and a function are read with and without the search
// for a constructor
auto declared = dicxx::constructor<Declared>();
auto aggregate = dicxx::constructor<Aggregate>();
auto function = dicxx::functoid([](Config& config) { return config.port; });
auto named = dicxx::constructor_with<DefaultArgument, Config&>();
#if defined(DICXX_CONSTRUCTOR_DETECTION)
auto found = dicxx::constructor<OneConstructor>();
#endif
#else
#error "define the misuse to compile"
#endif

}  // namespace misuse

int main() { return 0; }
