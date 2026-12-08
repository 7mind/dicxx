// A class says which constructor receives components: the member alias dicxx_inject is a function
// type with exactly the parameter types of that constructor. Static reflection would read the one
// constructor of this class without the alias; without static reflection no constructor is read
// that its class does not declare.
struct Postgres : Repository {
    using dicxx_inject = void(const Config&, Logger&);

    Postgres(const Config& config, Logger& log) : text(log.prefix + " postgres at " + config.url) {}
    std::string describe() const override { return text; }
    std::string text;
};

// A class that takes no component says that too, unless it is an aggregate. This one has a virtual
// function, and so is none.
struct InMemory : Repository {
    using dicxx_inject = void();

    std::string describe() const override { return "memory"; }
};

// The alias chooses among several constructors, has every parameter of a constructor with a
// default argument, and names a component: dicxx::NamedParameter<P, "name"> stands for a
// parameter P that receives the component "name".
struct Mailer {
    using dicxx_inject = void(Logger&, dicxx::NamedParameter<const std::string&, "sender">, int);

    Mailer(Logger& log, const std::string& sender, int retries = 3)
        : text(log.prefix + " mail from " + sender + ", " + std::to_string(retries) + " tries") {}
    explicit Mailer(std::string text) : text(std::move(text)) {}

    std::string text;
};

// An aggregate is made from one component per data member, in their order, and needs no alias.
// When it has one, the alias repeats the types of the members, and its use is to name components.
struct Limits {
    using dicxx_inject = void(dicxx::NamedParameter<int, "retries">, const Config&);

    int retries;
    const Config& config;
};
