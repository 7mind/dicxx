// An axis gets its name from a function beside the enumeration.
enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }

// A class says which constructor receives components, and which of them has a name.
struct Replication {
    using dicxx_inject = void(Database&, dicxx::NamedParameter<Database&, "replica">);

    Replication(Database& primary, Database& replica) : text(primary.url + " -> " + replica.url) {}
    explicit Replication(std::string text) : text(std::move(text)) {}

    std::string text;
};

// The parameters of a function are named where the function is bound.
inline std::string describe(const Replication& replication, const Database& replica) {
    return replication.text + " (" + replica.url + ")";
}

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(make<Database>().from_value(Database{"primary"}),
                  make<Database>().named("replica").tagged(Repo::prod).from_value(Database{"standby"}),
                  make<Database>().named("replica").tagged(Repo::dummy).from_value(Database{"memory"}),
                  make<Replication>(),
                  make<std::string>().from<&describe>().annotate_arg(1, "replica"));
}

constexpr dicxx::StaticReport wiring = dicxx::verify_static(app, dicxx::Verification().roots<std::string>());
static_assert(wiring.ok, wiring.message);
