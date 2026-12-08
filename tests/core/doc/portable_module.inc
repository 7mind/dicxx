// The parameters of a function have no names that both frontends read: the binding names them.
inline std::string sender_of(const Config& config, const std::string& host) { return host + "@" + config.url; }

constexpr dicxx::Module app() {
    using namespace dicxx;
    return module(
        make<Config>().from_value(Config{}),
        make<Logger>().from_value(Logger{}),
        make<Repository>().tagged(Repo::prod).from<Postgres>(),
        make<Repository>().tagged(Repo::dummy).from<InMemory>(),
        make<std::string>().named("host").from_value(std::string("shop")),
        make<std::string>().named("sender").from<&sender_of>().annotate_arg(1, "host"),
        make<int>().named("retries").tagged(Mode::test).from_value(1),
        make<int>().named("retries").tagged(Mode::live).from_value(5),
        make<int>().from_value(2),
        make<Mailer>(),
        make<Limits>(),
        make<Service>());
}

// Every assembly is verified by the compiler. The report is a constexpr variable; where its text
// is needed as a std::string_view, it is converted to one.
constexpr dicxx::StaticReport wiring = dicxx::verify_static(app, dicxx::Verification().roots<Service>());
static_assert(wiring.ok, wiring.message);
static_assert(std::string_view(wiring.message).starts_with("verification passed"));
