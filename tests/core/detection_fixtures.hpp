// Classes that say nothing about their constructors, for the detection of constructors: the
// search that DICXX_CONSTRUCTOR_DETECTION asks for. detection_test.cpp holds what the detection
// makes of each of them against static reflection, and fail/detection_not_asked_for.cpp shows that
// none of them compiles as a component when the detection is not asked for.
//
// The classes of the namespace unseen were found by review. Each has a constructor that the
// detection cannot see, and most of them a second way to be made that static reflection does not
// count. Every class says in its member "how" which constructor made an object.
//
// This header includes nothing of the library: the member alias dicxx_inject of the last class of
// the namespace is an ordinary declaration.
#pragma once

#include <any>
#include <optional>
#include <type_traits>

namespace unseen {

struct Config {
    int port = 8080;
};
struct Logger {
    int lines = 0;
};
struct Tag {};

// what a constructor passes on that receives no Logger
inline Logger& no_logger() {
    static Logger logger;
    return logger;
}

// The base class of most of the classes below. A class that keeps its constructor, "using
// Repository::Repository", can be made from a Config and a Logger. Static reflection does not
// count that: an inherited constructor is no constructor that the class declares.
struct Repository {
    Repository(const Config& config, Logger&) : port(config.port) {}
    int port;
    const char* how = "Repository(const Config&, Logger&)";
};

// ---- a constructor that the detection cannot see, beside an inherited one ----

// The class that docs/reflection.md shows: it has a constructor of its own, and deletes the
// overload of that one for a temporary. For the detection the two are ambiguous: its argument
// converts to "const Config&" and to "Config&&" alike.
#include "core/doc/unseen_constructor.inc"
inline Cached::Cached(const Config& config) : Repository(config, no_logger()) { how = "Cached(const Config&)"; }

// The same with an overload that is private, and with one that is protected. Static reflection
// leaves both aside. For the detection the call with one argument is ambiguous all the same: the
// compiler chooses among the overloads before it asks which of them may be called.
class BesideAPrivateOverload : public Repository {
  public:
    using Repository::Repository;
    explicit BesideAPrivateOverload(const Config& config) : Repository(config, no_logger()) {
        how = "BesideAPrivateOverload(const Config&)";
    }

  private:
    explicit BesideAPrivateOverload(Tag) : Repository(Config{}, no_logger()) {}
};
class BesideAProtectedOverload : public Repository {
  public:
    using Repository::Repository;
    explicit BesideAProtectedOverload(const Config& config) : Repository(config, no_logger()) {
        how = "BesideAProtectedOverload(const Config&)";
    }

  protected:
    explicit BesideAProtectedOverload(Tag) : Repository(Config{}, no_logger()) {}
};

// A parameter that is taken by value and whose type has a constructor template that takes any
// argument: the argument of the detection becomes a std::any in two ways.
struct Audited : Repository {
    using Repository::Repository;
    Audited(const Config& config, Logger& log, std::any) : Repository(config, log) { how = "Audited(const Config&, Logger&, std::any)"; }
};

// A constructor behind a deleted constructor template that takes any argument: the template is
// chosen before it, and the call is refused.
struct BehindADeletedTemplate : Repository {
    using Repository::Repository;
    explicit BehindADeletedTemplate(const Config& config) : Repository(config, no_logger()) {
        how = "BehindADeletedTemplate(const Config&)";
    }
    template <class Anything> explicit BehindADeletedTemplate(Anything&&) = delete;
};

// More parameters than the detection tries (DICXX_CONSTRUCTOR_PARAMETERS_MAX, 16).
struct WithSeventeenParameters : Repository {
    using Repository::Repository;
    WithSeventeenParameters(const Config& config, Logger& log, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&, int&,
                            int&, int&, int&, int&)
        : Repository(config, log) {
        how = "WithSeventeenParameters(const Config&, Logger&, fifteen times int&)";
    }
};

// ---- a constructor that the detection cannot see, beside a template whose parameters all convert ----

// No inheritance here. A constructor template of which no parameter is deduced (a constructor that
// is constrained in the way of C++17) takes the arguments of the detection like a constructor, and
// static reflection leaves a template aside.
struct Cache {
    explicit Cache(std::any) : how("Cache(std::any)") {}
    template <class Enable = void, std::enable_if_t<std::is_void_v<Enable>, int> = 0>
    Cache(Config&, Logger&) : how("the template Cache(Config&, Logger&)") {}
    const char* how;
};
// A pack of lvalue references takes no argument of the detection, and no argument is a number of
// arguments like any other.
struct BesideAnEmptyPack {
    explicit BesideAnEmptyPack(std::any) : how("BesideAnEmptyPack(std::any)") {}
    template <class... References> explicit BesideAnEmptyPack(References&...) : how("the template BesideAnEmptyPack(References&...)") {}
    const char* how;
};

// ---- static reflection refuses, and the detection reads ----

// Two constructors, of which the detection sees one: static reflection says that there are several.
struct TwoOfWhichOneIsSeen {
    explicit TwoOfWhichOneIsSeen(Config&) : how("TwoOfWhichOneIsSeen(Config&)") {}
    TwoOfWhichOneIsSeen(Config&, std::any) : how("TwoOfWhichOneIsSeen(Config&, std::any)") {}
    const char* how;
};
// A constructor template alone, of which no parameter is deduced: static reflection finds no
// constructor.
struct OnlyATemplate {
    template <class Enable = void, std::enable_if_t<std::is_void_v<Enable>, int> = 0>
    explicit OnlyATemplate(Config&) : how("the template OnlyATemplate(Config&)") {}
    const char* how;
};

// ---- the way out ----

// Cached once more, with the constructor that receives components declared: every frontend makes
// it by that one.
struct CachedAndDeclared : Repository {
    using dicxx_inject = void(const Config&);

    using Repository::Repository;
    explicit CachedAndDeclared(const Config& config) : Repository(config, no_logger()) { how = "CachedAndDeclared(const Config&)"; }
    explicit CachedAndDeclared(Config&&) = delete;
};

}  // namespace unseen

// Classes with one public constructor and nothing else to be made by, and an aggregate: static
// reflection and the detection read them alike.
namespace plain {

struct Config {
    int port = 8080;
};
struct Logger {};

struct ByReference {
    ByReference(Config&, const Logger&) {}
};
struct ByPointer {
    ByPointer(Config*, const Logger*) {}
};
struct ByValue {
    ByValue(Config, std::optional<int>) {}
};
// a reference to a pointer: the component is the pointer itself
struct ByHandle {
    explicit ByHandle(Config* const&) {}
};
struct Wiring {
    Config& config;
    const Logger* log;
    int retries;
};

}  // namespace plain
