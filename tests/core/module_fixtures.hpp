// The axes and the application types of the tests of definitions and of planning. None of them
// refers to the library except through annotations.
//
// The types follow the fixtures of functoid_test.go and module_test.go of Gore
// (github.com/7mind/gore, MIT licence) at revision 742f5dd.
#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <utility>

#include "dicxx/annotations.hpp"
#if !DICXX_REFLECTION
#include "dicxx/axis.hpp"
#endif

namespace fixtures {

// ---- axes ----
//
// An axis has its name from an annotation of its enumeration. Without static reflection an
// annotation cannot be written, and the enumeration says the same with an AxisDeclaration; the
// place of that declaration is then what a report about the axis points at.

#if DICXX_REFLECTION

enum class [[=dicxx::named("repo")]] Repo { prod, dummy };
inline constexpr std::uint_least32_t line_of_repo = __LINE__ - 1;
enum class [[=dicxx::named("world")]] World { real, mock };
enum class [[=dicxx::named("mode")]] Mode { fast, slow };

// Scene is named by its identifier, and one of its choices by an annotation.
enum class Scene { managed, provided [[=dicxx::named("given")]] };

// RepoAgain and RepoOnceMore are further enumerations with the name of Repo: they cannot be told
// apart in what is printed. The line of a declaration is where a report about the axis points.
enum class [[=dicxx::named("repo")]] RepoAgain { prod, dummy, staging };
inline constexpr std::uint_least32_t line_of_repo_again = __LINE__ - 1;
enum class [[=dicxx::named("repo")]] RepoOnceMore { only };
inline constexpr std::uint_least32_t line_of_repo_once_more = __LINE__ - 1;

// Ax0 .. Ax5 are the axes of the tests of value semantics.
enum class [[=dicxx::named("ax0")]] Ax0 { on, off };
enum class [[=dicxx::named("ax1")]] Ax1 { on, off };
enum class [[=dicxx::named("ax2")]] Ax2 { on, off };
enum class [[=dicxx::named("ax3")]] Ax3 { on, off };
enum class [[=dicxx::named("ax4")]] Ax4 { on, off };
enum class [[=dicxx::named("ax5")]] Ax5 { on, off };

// P, Q and R are the axes of the test of composition.
enum class [[=dicxx::named("p")]] P { p0, p1, p2 };
enum class [[=dicxx::named("q")]] Q { q0, q1 };
enum class [[=dicxx::named("r")]] R { r0, r1 };

#else

enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }
inline constexpr std::uint_least32_t line_of_repo = __LINE__ - 1;
enum class World { real, mock };
constexpr auto dicxx_axis(World) { return dicxx::AxisDeclaration<World>().named("world"); }
enum class Mode { fast, slow };
constexpr auto dicxx_axis(Mode) { return dicxx::AxisDeclaration<Mode>().named("mode"); }

// Scene is named by its identifier, and one of its choices by its declaration.
enum class Scene { managed, provided };
constexpr auto dicxx_axis(Scene) { return dicxx::AxisDeclaration<Scene>().choice(Scene::provided, "given"); }

// RepoAgain and RepoOnceMore are further enumerations with the name of Repo: they cannot be told
// apart in what is printed. The line of a declaration is where a report about the axis points.
enum class RepoAgain { prod, dummy, staging };
constexpr auto dicxx_axis(RepoAgain) { return dicxx::AxisDeclaration<RepoAgain>().named("repo"); }
inline constexpr std::uint_least32_t line_of_repo_again = __LINE__ - 1;
enum class RepoOnceMore { only };
constexpr auto dicxx_axis(RepoOnceMore) { return dicxx::AxisDeclaration<RepoOnceMore>().named("repo"); }
inline constexpr std::uint_least32_t line_of_repo_once_more = __LINE__ - 1;

// Ax0 .. Ax5 are the axes of the tests of value semantics.
enum class Ax0 { on, off };
enum class Ax1 { on, off };
enum class Ax2 { on, off };
enum class Ax3 { on, off };
enum class Ax4 { on, off };
enum class Ax5 { on, off };
constexpr auto dicxx_axis(Ax0) { return dicxx::AxisDeclaration<Ax0>().named("ax0"); }
constexpr auto dicxx_axis(Ax1) { return dicxx::AxisDeclaration<Ax1>().named("ax1"); }
constexpr auto dicxx_axis(Ax2) { return dicxx::AxisDeclaration<Ax2>().named("ax2"); }
constexpr auto dicxx_axis(Ax3) { return dicxx::AxisDeclaration<Ax3>().named("ax3"); }
constexpr auto dicxx_axis(Ax4) { return dicxx::AxisDeclaration<Ax4>().named("ax4"); }
constexpr auto dicxx_axis(Ax5) { return dicxx::AxisDeclaration<Ax5>().named("ax5"); }

// P, Q and R are the axes of the test of composition.
enum class P { p0, p1, p2 };
enum class Q { q0, q1 };
enum class R { r0, r1 };
constexpr auto dicxx_axis(P) { return dicxx::AxisDeclaration<P>().named("p"); }
constexpr auto dicxx_axis(Q) { return dicxx::AxisDeclaration<Q>().named("q"); }
constexpr auto dicxx_axis(R) { return dicxx::AxisDeclaration<R>().named("r"); }

#endif

// ---- components ----

struct Dsn {
    std::string value;
};

struct Repository {
    virtual ~Repository() = default;
    virtual std::string get(int id) const = 0;
};

class PgRepo : public Repository {
  public:
    explicit PgRepo(const Dsn& dsn) : dsn_(dsn.value) {}
    std::string get(int id) const override { return dsn_ + "/" + std::to_string(id); }

  private:
    std::string dsn_;
};

struct Logger {
    std::string prefix;
};

struct Service {
    Service(Repository& repository, Logger& logger) : repo(&repository), log(&logger) {}
    Repository* repo;
    Logger* log;
};

struct Replication {
    PgRepo* primary;
    PgRepo* replica;
};

struct Plugin {
    virtual ~Plugin() = default;
    virtual std::string name() const = 0;
};

class NamedPlugin : public Plugin {
  public:
    explicit NamedPlugin(std::string name) : name_(std::move(name)) {}
    std::string name() const override { return name_; }

  private:
    std::string name_;
};

// Pair is a template with two arguments, for the names of keys.
template <class A, class B> struct Pair {
    A first;
    B second;
};

// ---- providers ----

inline std::expected<PgRepo, std::string> new_pg_repo(const Dsn& dsn) {
    if (dsn.value.empty()) {
        return std::unexpected("empty dsn");
    }
    return PgRepo(dsn);
}

inline Service new_service(Repository& repository, Logger& logger) { return Service(repository, logger); }

inline NamedPlugin new_audit_plugin(Logger&) { return NamedPlugin("audit"); }

// element_of_x and element_of_the_sibling make the elements that two sets, derived from one set,
// are given: their names tell the elements apart in what a module prints.
inline int element_of_x() { return 100; }
inline int element_of_the_sibling() { return 200; }

}  // namespace fixtures
