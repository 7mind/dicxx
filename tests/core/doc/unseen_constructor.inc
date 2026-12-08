struct Cached : Repository {             // Repository(const Config&, Logger&)
    using Repository::Repository;
    explicit Cached(const Config&);
    explicit Cached(Config&&) = delete;
};
