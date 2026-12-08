// Signatures that are given instead of read: a constructor chosen by its parameter types, a
// generic or overloaded callable called with declared types, and an overloaded function selected
// by a cast.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <memory>
#include <string>

#include "dicxx/functoid.hpp"
#include "functoid/call.hpp"

// a named namespace: the names of its types appear in what the tests compare
namespace sig {

struct Logger {
    std::string prefix = "log";
};
struct Config {
    int port = 8080;
};

// several public constructors and no annotation: reflection alone cannot choose
struct Server {
    Server(const Config& config, Logger& logger) : how("config and logger"), port(config.port) { logger.prefix += "!"; }
    explicit Server(const Config& config) : how("config"), port(config.port) {}
#if DICXX_REFLECTION
    Server(const Logger&, [[=dicxx::named("fallback")]] int fallback_port) : how("logger and port"), port(fallback_port) {}
#else
    Server(const Logger&, int fallback_port) : how("logger and port"), port(fallback_port) {}
#endif
    Server() : how("nothing") {}
    Server(const Server&) = delete;

    std::string how;
    int port = 0;
};

// same arity, one annotated: the generated call must reach the annotated one. Without static
// reflection the member alias dicxx_inject says which one it is.
struct Picky {
    explicit Picky(const Config&) : how("const") {}
#if DICXX_REFLECTION
    [[=dicxx::inject]] explicit Picky(Config&) : how("mutable") {}
#else
    using dicxx_inject = void(Config&);
    explicit Picky(Config&) : how("mutable") {}
#endif
    std::string how;
};
struct PickyConst {
#if DICXX_REFLECTION
    [[=dicxx::inject]] explicit PickyConst(const Config&) : how("const") {}
#else
    using dicxx_inject = void(const Config&);
    explicit PickyConst(const Config&) : how("const") {}
#endif
    explicit PickyConst(Config&) : how("mutable") {}
    std::string how;
};

struct Base {
    virtual ~Base() = default;
    virtual int value() const { return 1; }
};
struct Derived : Base {
    int value() const override { return 2; }
};

int overloaded(int a) { return a + 1; }
[[maybe_unused]] int overloaded(const Config& config) { return config.port; }
#if DICXX_REFLECTION
int overloaded(int a, [[=dicxx::named("rhs")]] int b) { return a + b; }
#else
int overloaded(int a, int b) { return a + b; }
#endif

struct Overloaded {
    int operator()(int a) const { return a * 2; }
    int operator()(const Config& config) const { return config.port; }
};

// by-value parameters that are declared const: the types of the constructor are int and int
struct Listener {
#if DICXX_REFLECTION
    Listener([[=dicxx::named("port")]] const int port, [[=dicxx::named("backlog")]] const int backlog)
        : port(port), backlog(backlog) {}
#else
    Listener(const int port, const int backlog) : port(port), backlog(backlog) {}
#endif
    Listener() : port(0), backlog(0) {}
    int port;
    int backlog;
};

}  // namespace sig

namespace {

using dicxx::constructor;
using dicxx::constructor_with;
using dicxx::functoid;
using dicxx::key_of;
using support::Called;
using namespace sig;

// constructor_with reads the names that the constructor gives its parameters, which takes static
// reflection: without it the parameters have the names that annotate_arg gives them, and none here.
#if DICXX_REFLECTION
constexpr dicxx::Key fallback_port() { return key_of<int>("fallback"); }
#else
constexpr dicxx::Key fallback_port() { return key_of<int>(); }
#endif

// --- during constant evaluation ---

constexpr bool signatures_are_what_was_declared() {
    auto two = constructor_with<Server, const Config&, Logger&>();
    auto named = constructor_with<Server, const Logger&, int>();
    auto none = constructor_with<Server>();
    auto generic = functoid<long(const Config&, int)>([](const auto& config, auto more) { return config.port + more; });
    return two.provider().params().size() == 2 && two.provider().params()[0].key == key_of<Config>() &&
           two.provider().params()[1].key == key_of<Logger>() && named.provider().params()[1].key == fallback_port() &&
           none.provider().params().empty() && generic.provider().params().size() == 2 &&
           generic.provider().params()[0].key == key_of<Config>() && generic.provider().result() == dicxx::type_id<long>();
}
static_assert(signatures_are_what_was_declared());

}  // namespace

TEST(a_constructor_is_chosen_by_its_parameter_types) {
    Config config{9000};
    Logger logger;
    int port = 7;

    Called<Server> two(constructor_with<Server, const Config&, Logger&>(), {&config, &logger});
    REQUIRE(two.ok());
    CHECK_EQ(two.value().how, "config and logger");
    CHECK_EQ(two.value().port, 9000);
    CHECK_EQ(logger.prefix, "log!");

    Called<Server> one(constructor_with<Server, const Config&>(), {&config});
    REQUIRE(one.ok());
    CHECK_EQ(one.value().how, "config");

    // the names of the parameters of that constructor are read
    auto named = constructor_with<Server, const Logger&, int>();
    CHECK(named.provider().params()[1].key == fallback_port());
#if DICXX_REFLECTION
    CHECK_EQ(named.provider().to_string(), "sig::Server(sig::Logger, int@fallback) -> sig::Server");
#else
    CHECK_EQ(named.provider().to_string(), "sig::Server(sig::Logger, int) -> sig::Server");
#endif
    Called<Server> third(named, {&logger, &port});
    REQUIRE(third.ok());
    CHECK_EQ(third.value().how, "logger and port");
    CHECK_EQ(third.value().port, 7);

    Called<Server> none(constructor_with<Server>(), {});
    REQUIRE(none.ok());
    CHECK_EQ(none.value().how, "nothing");
}

TEST(arguments_that_convert_reach_the_constructor_that_overload_resolution_finds) {
    // No constructor of Server takes a Config&: the call is Server(Config&, Logger&), which
    // overload resolution gives to the constructor that takes a const Config&. No names are read.
    Config config{1};
    Logger logger;
    auto converted = constructor_with<Server, Config&, Logger&>();
    CHECK_EQ(converted.provider().to_string(), "sig::Server(sig::Config, sig::Logger) -> sig::Server");
    Called<Server> made(converted, {&config, &logger});
    REQUIRE(made.ok());
    CHECK_EQ(made.value().how, "config and logger");
}

TEST(the_annotated_constructor_is_the_one_that_is_called) {
    Config config;
    Called<Picky> mutable_one(constructor<Picky>(), {&config});
    REQUIRE(mutable_one.ok());
    CHECK_EQ(mutable_one.value().how, "mutable");
    Called<PickyConst> const_one(constructor<PickyConst>(), {&config});
    REQUIRE(const_one.ok());
    CHECK_EQ(const_one.value().how, "const");
}

TEST(a_generic_callable_is_called_with_the_declared_types) {
    Config config{8000};
    int more = 80;
    // the closure captures: it is kept in the functoid
    const int offset = 1;
    auto generic = functoid<long(const Config&, int)>(
        [offset](const auto& with_port, auto added) { return with_port.port + added + offset; });
    static_assert(std::is_same_v<decltype(generic), dicxx::Functoid<long>>);
#if defined(__clang__)
    CHECK(generic.provider().to_string().ends_with("(sig::Config, int) -> long"));
#else
    CHECK(generic.provider().to_string().ends_with("(sig::Config, int) -> long int"));
#endif
    Called<long> called(generic, {&config, &more});
    REQUIRE(called.ok());
    CHECK_EQ(called.value(), 8081L);

    // names come from annotate_arg: there is no declaration to read them from
    auto named = generic.annotate_arg(1, "more");
    CHECK(named.provider().params()[1].key == key_of<int>("more"));
}

TEST(one_call_operator_of_several_is_selected_by_the_signature) {
    Config config{8000};
    int number = 21;
    Called<int> by_number(functoid<int(int)>(Overloaded{}), {&number});
    REQUIRE(by_number.ok());
    CHECK_EQ(by_number.value(), 42);
    Called<int> by_config(functoid<int(const Config&)>(Overloaded{}), {&config});
    REQUIRE(by_config.ok());
    CHECK_EQ(by_config.value(), 8000);
}

TEST(the_declared_result_is_what_is_produced) {
    // the closure returns a pointer to the derived class; the functoid is one of a pointer to the base
    auto widened = functoid<std::unique_ptr<Base>()>([] { return std::make_unique<Derived>(); });
    static_assert(std::is_same_v<decltype(widened), dicxx::Functoid<std::unique_ptr<Base>>>);
    Called<std::unique_ptr<Base>> called(widened, {});
    REQUIRE(called.ok());
    CHECK_EQ(called.value()->value(), 2);
}

TEST(an_overloaded_function_is_selected_by_a_cast) {
    int a = 40;
    int b = 2;
    // as a constant pointer: the declaration is read, with its names
    auto reflected = functoid<static_cast<int (*)(int, int)>(&overloaded)>();
#if DICXX_REFLECTION
    CHECK(reflected.provider().params()[1].key == key_of<int>("rhs"));
#else
    // where there is a declaration to read: without static reflection it is the type of the pointer
    CHECK(reflected.provider().params()[1].key == key_of<int>());
#endif
    Called<int> sum(reflected, {&a, &b});
    REQUIRE(sum.ok());
    CHECK_EQ(sum.value(), 42);

    // as a value: only the types are known
    auto pointed = functoid(static_cast<int (*)(int)>(&overloaded));
    CHECK(pointed.provider().params()[0].key == key_of<int>());
    Called<int> next(pointed, {&a});
    REQUIRE(next.ok());
    CHECK_EQ(next.value(), 41);
}

TEST(a_callable_that_can_only_be_moved_is_kept) {
    auto owned = std::make_unique<int>(5);
    auto f = functoid([owned = std::move(owned)](int more) { return *owned + more; });
    int more = 1;
    // the functoid is copied; its copies share the callable
    auto copy = f;
    Called<int> first(f, {&more});
    Called<int> second(copy, {&more});
    REQUIRE(first.ok());
    REQUIRE(second.ok());
    CHECK_EQ(first.value(), 6);
    CHECK_EQ(second.value(), 6);
}

// Found by review: with the parameters spelled as the constructor declares them, const and all,
// the constructor was not recognised, its names were dropped without a word, and the component
// received the unnamed int.
TEST(top_level_const_of_a_parameter_is_no_part_of_the_signature) {
    const auto as_declared = constructor_with<Listener, const int, const int>();
    const auto without_const = constructor_with<Listener, int, int>();
#if DICXX_REFLECTION
    CHECK_EQ(as_declared.provider().to_string(), "sig::Listener(int@port, int@backlog) -> sig::Listener");
#else
    CHECK_EQ(as_declared.provider().to_string(), "sig::Listener(int, int) -> sig::Listener");
#endif
    CHECK_EQ(without_const.provider().to_string(), as_declared.provider().to_string());
    int port = 8080;
    int backlog = 128;
    Called made(as_declared, {&port, &backlog});
    REQUIRE(made.ok());
    CHECK_EQ(made.value().port, 8080);
    CHECK_EQ(made.value().backlog, 128);
    // a reference is part of the signature: no constructor of Server takes a Logger by value, so
    // no names are read, and the call goes where overload resolution sends it
    const auto by_value = constructor_with<Server, Logger, int>();
    CHECK_EQ(by_value.provider().to_string(), "sig::Server(sig::Logger, int) -> sig::Server");
}
