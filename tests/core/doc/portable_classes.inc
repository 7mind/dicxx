// A class with one public constructor that takes its components by reference or by pointer is
// read as it is, by both frontends.
struct Postgres : Repository {
    Postgres(const Config& config, Logger& log) : text(log.prefix + " postgres at " + config.url) {}
    std::string describe() const override { return text; }
    std::string text;
};

// A class says which constructor receives components when it has several, when one has a default
// argument, when a parameter is taken by value, or when a component has a name. The member alias
// dicxx_inject is a function type with exactly the parameter types of that constructor;
// dicxx::NamedParameter<P, "name"> stands for a parameter P that receives the component "name".
struct Mailer {
    using dicxx_inject = void(Logger&, dicxx::NamedParameter<const std::string&, "sender">, int);

    Mailer(Logger& log, const std::string& sender, int retries = 3)
        : text(log.prefix + " mail from " + sender + ", " + std::to_string(retries) + " tries") {}
    explicit Mailer(std::string text) : text(std::move(text)) {}

    std::string text;
};

// An aggregate is made from one component per data member, in their order. Its alias repeats the
// types of the members and has no other use than to name components.
struct Limits {
    using dicxx_inject = void(dicxx::NamedParameter<int, "retries">, const Config&);

    int retries;
    const Config& config;
};
