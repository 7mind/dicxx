// The application types of the functoid tests. None of them refers to the library except through
// annotations.
//
// Without static reflection an annotation cannot be written. A class then says the same with the
// member alias dicxx_inject; a function has no way to name a parameter, and the tests of its
// names say what they expect without them.
#pragma once

#include <expected>
#include <memory>
#include <string>

#include "dicxx/annotations.hpp"

namespace fixtures {

struct Logger {
    std::string prefix = "log";
    int lines = 0;
};

struct Config {
    int port = 8080;
};

// Database can be neither copied nor moved and has one constructor with a named parameter.
class Database {
  public:
#if DICXX_REFLECTION
    Database(Logger& log, [[=dicxx::named("primary")]] const std::string& url, const Config* config)
        : log_(&log), url_(url), port_(config->port) {}
#else
    using dicxx_inject = void(Logger&, dicxx::NamedParameter<const std::string&, "primary">, const Config*);
    Database(Logger& log, const std::string& url, const Config* config) : log_(&log), url_(url), port_(config->port) {}
#endif
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    Logger& log() const { return *log_; }
    const std::string& url() const { return url_; }
    int port() const { return port_; }

  private:
    Logger* log_;
    std::string url_;
    int port_;
};

// Server has several constructors; one is marked.
struct Server {
    int port;
    std::string host;

    explicit Server(int p) : port(p), host("unmarked") {}
#if DICXX_REFLECTION
    [[=dicxx::inject]] Server(const Config& config, [[=dicxx::named("host")]] std::string h)
        : port(config.port), host(std::move(h)) {}
#else
    using dicxx_inject = void(const Config&, dicxx::NamedParameter<std::string, "host">);
    Server(const Config& config, std::string h) : port(config.port), host(std::move(h)) {}
#endif
};

// Wiring is an aggregate: every data member is a dependency.
struct Wiring {
    Logger& log;
#if DICXX_REFLECTION
    [[=dicxx::named("replica")]] Database* replica;
#else
    using dicxx_inject = void(Logger&, dicxx::NamedParameter<Database*, "replica">, Config);
    Database* replica;
#endif
    Config config;
};

// Clock has private state and no declared constructor: it is not an aggregate.
class Clock {
  public:
    long now() const { return now_; }

  private:
    long now_ = 7;
};

struct Empty {};

struct Shape {
    virtual ~Shape() = default;
    virtual int corners() const = 0;
};
struct Square : Shape {
    int corners() const override { return 4; }
};

#if DICXX_REFLECTION
inline int add(int a, [[=dicxx::named("rhs")]] int b, const Logger& log) {
#else
inline int add(int a, int b, const Logger& log) {
#endif
    return a + b + static_cast<int>(log.prefix.size());
}

inline std::expected<Config, std::string> load_config(int port) {
    if (port <= 0) {
        return std::unexpected("the port must be positive");
    }
    return Config{port};
}

// errors that are neither texts nor standard error types
enum class LoadError { not_found, not_readable };

struct Refusal {
    int step;
    std::string to_string() const { return "refused at step " + std::to_string(step); }
};

struct Outer {
    static long twice(long x) { return 2 * x; }
};

}  // namespace fixtures
