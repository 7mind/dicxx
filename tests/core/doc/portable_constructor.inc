struct Postgres {
    using dicxx_inject = void(const Config&, Logger&);
    Postgres(const Config& config, Logger& log);
};
