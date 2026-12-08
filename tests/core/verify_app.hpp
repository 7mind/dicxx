// The application of the verification tests: orders over a repository, a database and a logger, in
// assemblies that differ on three axes. None of it refers to the library except through
// annotations.
//
// Adapted from the fixtures of verify_test.go and functoid_test.go of Gore (github.com/7mind/gore,
// MIT licence) at revision 742f5dd.
#pragma once

#include <cstddef>
#include <string>
#include <utility>

#include "dicxx/annotations.hpp"
#if !DICXX_REFLECTION
#include "dicxx/axis.hpp"
#endif

namespace app {

// The axes have their names from annotations. Without static reflection, where an annotation
// cannot be written, an AxisDeclaration says the same.
#if DICXX_REFLECTION

enum class [[=dicxx::named("repo")]] Repo { prod, dummy };
enum class [[=dicxx::named("world")]] World { real, mock };
enum class [[=dicxx::named("scene")]] Scene { managed, provided };

// Staging is a second enumeration with the axis name of Repo: the two cannot be told apart in what
// is printed.
enum class [[=dicxx::named("repo")]] Staging { prod, dummy, staging };

// Tier is an axis whose enumerators have values that are not their positions; one of them has a
// name of its own.
enum class Tier { free = 1, paid [[=dicxx::named("premium")]] = 5 };

#else

enum class Repo { prod, dummy };
enum class World { real, mock };
enum class Scene { managed, provided };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }
constexpr auto dicxx_axis(World) { return dicxx::AxisDeclaration<World>().named("world"); }
constexpr auto dicxx_axis(Scene) { return dicxx::AxisDeclaration<Scene>().named("scene"); }

// Staging is a second enumeration with the axis name of Repo: the two cannot be told apart in what
// is printed.
enum class Staging { prod, dummy, staging };
constexpr auto dicxx_axis(Staging) { return dicxx::AxisDeclaration<Staging>().named("repo"); }

// Tier is an axis whose enumerators have values that are not their positions; one of them has a
// name of its own.
enum class Tier { free = 1, paid = 5 };
constexpr auto dicxx_axis(Tier) { return dicxx::AxisDeclaration<Tier>().choice(Tier::paid, "premium"); }

#endif

// constructed counts what the constructors and functions of the application made. Verification and
// planning make nothing.
inline int constructed = 0;

struct DBConfig {
    std::string url;
};

struct DB {
    explicit DB(const DBConfig& config) : url(config.url) { ++constructed; }
    std::string url;
};

struct Logger {
    std::string prefix;
};

struct Repository {
    virtual ~Repository() = default;
    virtual std::string get(int id) const = 0;
};

struct SqlRepository : Repository {
    explicit SqlRepository(DB& db) : db(&db) { ++constructed; }
    std::string get(int id) const override { return db->url + "/" + std::to_string(id); }
    DB* db;
};

struct MemoryRepository : Repository {
    MemoryRepository() { ++constructed; }
    std::string get(int id) const override { return "memory/" + std::to_string(id); }
};

struct Orders {
    Orders(Repository& repository, Logger& log) : repository(&repository), log(&log) { ++constructed; }
    std::string describe(int id) const { return log->prefix + ": " + repository->get(id); }
    Repository* repository;
    Logger* log;
};

inline DBConfig managed_config() {
    ++constructed;
    return DBConfig{"managed"};
}

inline Logger real_logger() {
    ++constructed;
    return Logger{"real"};
}

inline Logger mock_logger() {
    ++constructed;
    return Logger{"mock"};
}

// never_text stands for a constructor of a text that planning and verification must not run.
inline std::string never_text() {
    ++constructed;
    return {};
}

// stamp changes a logger that something else made.
inline void stamp(Logger& log) {
    ++constructed;
    log.prefix += "!";
}

struct Audit {
    explicit Audit(Logger& log) : log(&log) { ++constructed; }
    Logger* log;
};

// Note is one of several: the notes of an assembly form a set.
struct Note {
    std::string text;
};

// database_note is a note that exists only where there is a database.
inline Note database_note(const DB& db) {
    ++constructed;
    return Note{db.url};
}

// Request and Handler are what one request is served with.
struct Request {
    std::string path;
};

struct Handler {
    Handler(const Request& request, Logger& log) : line(log.prefix + " " + request.path) { ++constructed; }
    std::string line;
};

}  // namespace app

// The application types of generated modules: a family of components and three families of axes.
namespace generated {

// K is the family of key types: key i of a generated model is K<i>, or a set of K<i>.
template <int Index> struct K {
    int modifications = 0;
};

// key_types is the number of key types, and so the largest number of keys of a model.
inline constexpr int key_types = 7;

// The axes come in three families, one per place in a model, with one, two and three choices.
enum class P1 { v0 };
enum class P2 { v0, v1 };
enum class P3 { v0, v1, v2 };
enum class Q1 { v0 };
enum class Q2 { v0, v1 };
enum class Q3 { v0, v1, v2 };
enum class R1 { v0 };
enum class R2 { v0, v1 };
enum class R3 { v0, v1, v2 };

}  // namespace generated

// The application types of a module of many keys: layers that need the layers below them, in
// assemblies that differ on four axes.
namespace layered {

enum class Axis0 { c0, c1 };
enum class Axis1 { c0, c1, c2 };
enum class Axis2 { c0, c1 };
enum class Axis3 { c0, c1, c2 };

// Layer is the family of components. A Layer has two constructors, so that none of them is the
// obvious one: every binding says how its layer is made.
template <std::size_t Depth> struct Layer {
    Layer() = default;
    explicit Layer(std::string name) : name(std::move(name)) {}
    std::string name;
};

}  // namespace layered
