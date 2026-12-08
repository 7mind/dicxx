// The idea of distage in one file: an application that can be assembled in two ways, a check of
// both by the compiler, and a run of each.
#include <print>
#include <string>
#include <string_view>

#include "dicxx/dicxx.hpp"

// The application. A class that the library constructs says with the member alias dicxx_inject
// which constructor receives components: without static reflection the library reads no
// constructor that is not declared to it. With static reflection the alias is optional.

struct Repository {
    virtual ~Repository() = default;
    virtual std::string describe() const = 0;
};

struct Config {
    std::string dsn;
};

// Postgres holds a connection for as long as it lives.
class Postgres : public Repository {
  public:
    using dicxx_inject = void(const Config&);

    explicit Postgres(const Config& config) : dsn_(config.dsn) { std::println("connect to {}", dsn_); }
    ~Postgres() override { std::println("disconnect from {}", dsn_); }
    std::string describe() const override { return "postgres at " + dsn_; }

  private:
    std::string dsn_;
};

class InMemory : public Repository {
  public:
    using dicxx_inject = void();

    std::string describe() const override { return "memory"; }
};

class Service {
  public:
    using dicxx_inject = void(Repository&);

    explicit Service(Repository& repository) : repository_(repository) {}
    void serve() const { std::println("serving from {}", repository_.describe()); }

  private:
    Repository& repository_;
};

// The ways to assemble it: one axis with two choices, and a binding of the repository for each.
// dicxx_axis names the axis for what is printed and read; where the compiler has static
// reflection, the annotation [[=dicxx::named("repo")]] on the enumeration says the same.

enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(
        make<Repository>().tagged(Repo::prod).from<Postgres>(),
        make<Repository>().tagged(Repo::dummy).from<InMemory>(),
        make<Service>());
}

// app has a mistake that shows only in production: nothing binds Config.
constexpr dicxx::Module fixed() {
    using namespace dicxx;
    return module(app(), make<Config>().from_value(Config{"db.internal/shop"}));
}

// Verification runs inside the compiler and constructs nothing. Were `mistake` asserted like
// `wiring`, the build would stop, with the report that main prints first as the message.
constexpr dicxx::StaticReport mistake = dicxx::verify_static(app, dicxx::Verification().roots<Service>());
static_assert(!mistake.ok);

constexpr dicxx::StaticReport wiring = dicxx::verify_static(fixed, dicxx::Verification().roots<Service>());
static_assert(wiring.ok, wiring.message);

int main() {
    using namespace dicxx;
    std::println("{}", std::string_view(mistake.message));

    // the same verification at run time, for a module that is known only then
    std::println("{}", verify(fixed(), Verification().roots<Service>()).to_string());

    // run plans what the function needs, constructs it, calls the function and destroys
    // everything. The in-memory assembly never touches Config or Postgres.
    Injector injector;
    for (Repo repo : {Repo::dummy, Repo::prod}) {
        auto served = injector.run(fixed(), Activation{repo}, [](Service& service) { service.serve(); });
        if (!served.has_value()) {
            std::println(stderr, "{}", served.error().to_string());
            return 1;
        }
    }
    return 0;
}
