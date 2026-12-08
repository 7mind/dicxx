// The application types of the subcontext tests. None of them refers to the library except through
// annotations.
//
// The services are the fixtures of subcontext_test.go of Gore (github.com/7mind/gore, MIT licence)
// at revision 742f5dd, which takes them from SubcontextTest of distage.
#pragma once

#include <expected>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "dicxx/annotations.hpp"
#if !DICXX_REFLECTION
#include "dicxx/axis.hpp"
#endif

namespace fixtures {

// What the services add to the argument of a run.
inline constexpr int dependency_term = 88;
inline constexpr int global_term = 42;
inline constexpr int local_term = 99;
// recursion_term is what every further run of LocalRecursive adds.
inline constexpr int recursion_term = 2;

// local_sum_of is what LocalServiceGood computes from an argument.
constexpr int local_sum_of(int argument) { return argument + global_term + dependency_term + local_term; }

struct GlobalServiceDependency {
    int useless_const() const { return dependency_term; }
};

class GlobalService {
  public:
    explicit GlobalService(const GlobalServiceDependency& dependency) : dependency_(&dependency) {}
    int sum(int i) const { return i + global_term + dependency_->useless_const(); }

  private:
    const GlobalServiceDependency* dependency_;
};

struct LocalService {
    virtual ~LocalService() = default;
    virtual int local_sum() const = 0;
};

struct Arg {
    int value;
};

class LocalServiceGood : public LocalService {
  public:
    LocalServiceGood(const GlobalService& main, Arg value) : main_(&main), value_(value) {}
    int local_sum() const override { return main_->sum(value_.value) + local_term; }
    // main is the service that the sum is computed with.
    const GlobalService* main() const { return main_; }

  private:
    const GlobalService* main_;
    Arg value_;
};

struct LocalServiceBad : LocalService {
    int local_sum() const override { throw std::runtime_error("boom"); }
};

inline int local_sum(const LocalService& service) { return service.local_sum(); }

// LocalRecursive computes its sum from the sum of the next smaller argument. `inner` computes that
// one: whoever constructs a LocalRecursive decides how.
struct LocalRecursive {
    Arg value;
    std::function<std::expected<int, std::string>(Arg)> inner;

    std::expected<int, std::string> local_sum() const {
        if (value.value <= 0) {
            return 0;
        }
        return inner(Arg{value.value - 1}).transform([](int sum) { return recursion_term + sum; });
    }
};

// Tx is what a transaction works with: the request it belongs to, the user of that request and
// the database.
//
// Its members have their names from annotations. Without static reflection, where an annotation
// cannot be written, the member alias dicxx_inject says the same, and an AxisDeclaration names an
// axis.
#if DICXX_REFLECTION

struct Tx {
    [[=dicxx::named("request")]] std::string request;
    [[=dicxx::named("user")]] std::string user;
    [[=dicxx::named("db")]] std::string db;
};

// The axes of the tests.
enum class [[=dicxx::named("repo")]] Repo { prod, dummy };
enum class [[=dicxx::named("world")]] World { real, mock };
// OtherRepo is another enumeration with the axis name of Repo.
enum class [[=dicxx::named("repo")]] OtherRepo { prod, other };

#else

struct Tx {
    using dicxx_inject = void(dicxx::NamedParameter<std::string, "request">, dicxx::NamedParameter<std::string, "user">,
                              dicxx::NamedParameter<std::string, "db">);
    std::string request;
    std::string user;
    std::string db;
};

// The axes of the tests.
enum class Repo { prod, dummy };
enum class World { real, mock };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }
constexpr auto dicxx_axis(World) { return dicxx::AxisDeclaration<World>().named("world"); }
// OtherRepo is another enumeration with the axis name of Repo.
enum class OtherRepo { prod, other };
constexpr auto dicxx_axis(OtherRepo) { return dicxx::AxisDeclaration<OtherRepo>().named("repo"); }

#endif

// Journal records what constructors, destructors and release functions did, in order. It may be
// written from several threads.
class Journal {
  public:
    void add(std::string event) {
        const std::lock_guard lock(mutex_);
        events_.push_back(std::move(event));
    }

    // text joins the events with commas.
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

    void reset() {
        const std::lock_guard lock(mutex_);
        events_.clear();
    }

  private:
    mutable std::mutex mutex_;
    std::vector<std::string> events_;
};

// Traced records its construction and its destruction in a journal. It can be neither copied nor
// moved, and so can nothing that holds one.
class Traced {
  public:
    Traced(Journal& journal, std::string name) : journal_(&journal), name_(std::move(name)) {
        journal_->add("+" + name_);
    }
    Traced(const Traced&) = delete;
    Traced& operator=(const Traced&) = delete;
    ~Traced() { journal_->add("-" + name_); }

  private:
    Journal* journal_;
    std::string name_;
};

// Connection is what all requests share.
struct Connection {
    explicit Connection(Journal& journal) : traced(journal, "connection") {}
    Traced traced;
};

// RequestId tells the requests apart.
struct RequestId {
    int value;
};

// Session and Handler are the components of one request.
struct Session {
    Session(Journal& journal, Connection& shared, RequestId id)
        : connection(&shared), traced(journal, "session#" + std::to_string(id.value)) {}
    Connection* connection;
    Traced traced;
};

struct Handler {
    Handler(Journal& journal, Session& own, RequestId id)
        : session(&own), traced(journal, "handler#" + std::to_string(id.value)) {}
    Session* session;
    Traced traced;
};

// Faulty is a component of a request whose constructor throws.
struct Faulty {
    explicit Faulty(Session&) { throw std::runtime_error("boom"); }
};

}  // namespace fixtures
