// The application types of the provisioning tests. None of them refers to the library.
//
// Repository, PgRepo, Dsn, Logger, Service and their constructors are the fixtures of
// functoid_test.go of Gore (github.com/7mind/gore, MIT licence) at revision 742f5dd, and Journal is
// the journal of its produce_test.go.
#pragma once

#include <expected>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace provisioning {

struct Repository {
    virtual ~Repository() = default;
    virtual std::string get(int id) const = 0;
};

struct PgRepo : Repository {
    explicit PgRepo(std::string dsn_text) : dsn(std::move(dsn_text)) {}
    std::string get(int id) const override { return dsn + "/" + std::to_string(id); }

    std::string dsn;
};

struct Dsn {
    std::string value;
};

struct Logger {
    std::string prefix;
};

struct Service {
    Service(Repository& repository, Logger& logger) : repo(&repository), log(&logger) {}

    Repository* repo;
    Logger* log;
};

inline std::expected<PgRepo, std::string> new_pg_repo(const Dsn& dsn) {
    if (dsn.value.empty()) {
        return std::unexpected("empty dsn");
    }
    return PgRepo(dsn.value);
}

inline Service new_service(Repository& repo, Logger& log) { return Service(repo, log); }

// Journal records what constructors and release functions did, in order. It may be written from
// several threads at once.
class Journal {
  public:
    void add(std::string event) {
        const std::lock_guard lock(mutex_);
        events_.push_back(std::move(event));
    }

    // text returns the events so far, separated by commas.
    std::string text() const {
        const std::lock_guard lock(mutex_);
        std::string out;
        for (const std::string& event : events_) {
            if (!out.empty()) {
                out += ',';
            }
            out += event;
        }
        return out;
    }

    // count returns the number of events that start with the prefix.
    int count(std::string_view prefix) const {
        const std::lock_guard lock(mutex_);
        int out = 0;
        for (const std::string& event : events_) {
            if (event.starts_with(prefix)) {
                ++out;
            }
        }
        return out;
    }

    void reset() {
        const std::lock_guard lock(mutex_);
        events_.clear();
    }

  private:
    mutable std::mutex mutex_;
    std::vector<std::string> events_;
};

// Grudge is a component whose destructor records its end and then throws.
struct Grudge {
    Grudge(Journal& events, std::string text) : journal(&events), name(std::move(text)) {}
    Grudge(const Grudge&) = delete;
    Grudge& operator=(const Grudge&) = delete;
    ~Grudge() noexcept(false) {
        journal->add("close " + name);
        throw std::runtime_error(name + " does not go quietly");
    }

    Journal* journal;
    std::string name;
};

}  // namespace provisioning
