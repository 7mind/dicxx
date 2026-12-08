// A component that both roles use.
struct Database {
    std::string name;
};

// Postgres is the database of production: it connects when it is made and disconnects when it
// ends.
class Postgres : public Database {
  public:
    using dicxx_inject = void(dicxx::roles::Output);

    explicit Postgres(dicxx::roles::Output out) : Database{"postgres"}, out_(out) {
        out_.print("connect to postgres\n");
    }
    ~Postgres() { out_.print("disconnect from postgres\n"); }
    Postgres(const Postgres&) = delete;
    Postgres& operator=(const Postgres&) = delete;

  private:
    dicxx::roles::Output out_;
};

// Migrate is a task: start does the work and returns.
class Migrate {
  public:
    using dicxx_inject = void(Database&, dicxx::roles::Output);

    Migrate(Database& database, dicxx::roles::Output out) : database_(database), out_(out) {}

    std::expected<void, std::string> start(const dicxx::cli::EntrypointArgs& args) {
        if (args.free_args.size() != 1) {
            return std::unexpected("one version expected");
        }
        out_.print("migrate " + database_.name + " to version " + args.free_args[0] + "\n");
        return {};
    }

  private:
    Database& database_;
    dicxx::roles::Output out_;
};

// The option of the role :api. The function that declares it is also what reads it.
constexpr dicxx::cli::ArgDef listen() {
    return dicxx::cli::arg("listen", "l", "the address to listen on", "<host:port>");
}

// Api is a service: start returns once the service runs, with what stops it.
class Api {
  public:
    using dicxx_inject = void(Database&, dicxx::roles::Output);

    Api(Database& database, dicxx::roles::Output out) : database_(database), out_(out) {}

    std::expected<dicxx::roles::Stop, std::string> start(const dicxx::cli::EntrypointArgs& args) {
        const auto address = args.find_value(listen());
        if (!address.has_value()) {
            return std::unexpected("no address to listen on: give --listen");
        }
        out_.print("serve " + database_.name + " on " + address->value + "\n");
        return dicxx::roles::Stop([out = out_] { out.print("stop serving\n"); });
    }

  private:
    Database& database_;
    dicxx::roles::Output out_;
};
