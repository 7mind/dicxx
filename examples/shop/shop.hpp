// A small application: it takes orders, charges for them and stores them. It can be assembled in
// several ways:
//
//     repo   prod | dummy        orders in files, or in memory
//     world  real | mock         payments over HTTP, or recorded in memory
//     scene  managed | provided  the data directory is created and removed by the application,
//                                or given to it
//
// This file does not include the library. A class that the library constructs says with the
// member alias dicxx_inject which constructor receives components: without static reflection the
// library reads no constructor that is not declared to it, and with static reflection the alias
// is optional. module.hpp says how the classes fit together under each choice.
#pragma once

#include <chrono>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace shop {

// Error says what went wrong, for a person.
using Error = std::string;

// Order is what a customer buys.
struct Order {
    std::string id;
    std::string customer;
    int amount = 0;
};

// ---- logging ----

// Logger writes one line per event: the level, the message and attributes.
class Logger {
  public:
    using Attributes = std::initializer_list<std::pair<std::string_view, std::string_view>>;

    explicit Logger(std::ostream& out) : out_(&out) {}

    // with returns a logger that adds an attribute to every line.
    Logger with(std::string_view key, std::string_view value) const {
        Logger extended(*this);
        extended.attributes_ += std::format(" {}={}", key, value);
        return extended;
    }

    void info(std::string_view message, Attributes attributes = {}) const { write("INFO", message, attributes); }
    void error(std::string_view message, Attributes attributes = {}) const { write("ERROR", message, attributes); }

  private:
    void write(std::string_view level, std::string_view message, Attributes attributes) const {
        std::string line = std::format("level={} msg=\"{}\"{}", level, message, attributes_);
        for (const auto& [key, value] : attributes) {
            line += std::format(" {}={}", key, value);
        }
        *out_ << line << '\n';
    }

    std::ostream* out_;
    std::string attributes_;
};

// ---- storage ----

// OrderRepository stores orders.
class OrderRepository {
  public:
    virtual ~OrderRepository() = default;
    virtual std::expected<void, Error> save(const Order& order) = 0;
    virtual std::expected<std::optional<Order>, Error> find(const std::string& id) const = 0;
};

// MemoryRepository keeps orders in memory.
class MemoryRepository final : public OrderRepository {
  public:
    using dicxx_inject = void();

    std::expected<void, Error> save(const Order& order) override {
        orders_[order.id] = order;
        return {};
    }
    std::expected<std::optional<Order>, Error> find(const std::string& id) const override {
        auto found = orders_.find(id);
        return found == orders_.end() ? std::optional<Order>() : std::optional<Order>(found->second);
    }

  private:
    std::map<std::string, Order> orders_;
};

// DataDir is the directory in which the file repository keeps its orders.
struct DataDir {
    std::filesystem::path path;
};

// TempDataDir is a directory that lives as long as the application: it is created with the
// object and removed with it.
class TempDataDir : public DataDir {
  public:
    using dicxx_inject = void(const Logger&);

    explicit TempDataDir(const Logger& log) : log_(log) {
        std::string name = (std::filesystem::temp_directory_path() / "shop-orders-XXXXXX").string();
        if (::mkdtemp(name.data()) == nullptr) {
            throw std::system_error(errno, std::generic_category(), "cannot create a data directory");
        }
        path = name;
        log_.info("data directory created", {{"dir", path.native()}});
    }
    ~TempDataDir() {
        log_.info("data directory removed", {{"dir", path.native()}});
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    TempDataDir(const TempDataDir&) = delete;
    TempDataDir& operator=(const TempDataDir&) = delete;

  private:
    Logger log_;
};

// existing_data_dir uses a directory that somebody else maintains.
inline std::expected<DataDir, Error> existing_data_dir(const std::string& path) {
    std::error_code failure;
    if (!std::filesystem::is_directory(path, failure)) {
        return std::unexpected(std::format("the data directory \"{}\" is not a directory", path));
    }
    return DataDir{path};
}

// FileRepository keeps every order in a file of its own.
class FileRepository final : public OrderRepository {
  public:
    using dicxx_inject = void(const DataDir&);

    explicit FileRepository(const DataDir& dir) : dir_(dir.path) {}

    std::expected<void, Error> save(const Order& order) override {
        std::ofstream file(path_of(order.id), std::ios::trunc);
        file << order.customer << '\n' << order.amount << '\n';
        file.close();
        if (!file) {
            return std::unexpected(std::format("cannot write the order {}", order.id));
        }
        return {};
    }

    std::expected<std::optional<Order>, Error> find(const std::string& id) const override {
        std::ifstream file(path_of(id));
        if (!file) {
            return std::optional<Order>();
        }
        Order order{id, {}, 0};
        if (!std::getline(file, order.customer) || !(file >> order.amount)) {
            return std::unexpected(std::format("the file of the order {} is damaged", id));
        }
        return std::optional<Order>(std::move(order));
    }

    // path_of is the file of an order. Characters that a file name cannot hold are escaped.
    std::filesystem::path path_of(const std::string& id) const {
        std::string name;
        for (unsigned char c : id) {
            const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
            name += plain ? std::string(1, static_cast<char>(c)) : std::format("%{:02X}", c);
        }
        return dir_ / (name + ".order");
    }

  private:
    std::filesystem::path dir_;
};

// ---- payments ----

// PaymentGateway charges customers.
class PaymentGateway {
  public:
    virtual ~PaymentGateway() = default;
    // charge returns the identifier of the payment.
    virtual std::expected<std::string, Error> charge(const std::string& customer, int amount) = 0;
};

struct HttpResponse {
    int status = 0;
    std::string body;
};

// HttpClient is what the gateway needs of an HTTP client. The application does not bring one:
// its surroundings supply it.
class HttpClient {
  public:
    virtual ~HttpClient() = default;
    virtual std::expected<HttpResponse, Error> get(const std::string& url) = 0;
    virtual std::expected<HttpResponse, Error> post(const std::string& url, const std::string& form) = 0;
};

// HttpGateway charges through a payment service.
class HttpGateway final : public PaymentGateway {
  public:
    using dicxx_inject = void(std::string, HttpClient&);

    HttpGateway(std::string url, HttpClient& client) : url_(std::move(url)), client_(client) {}

    std::expected<std::string, Error> charge(const std::string& customer, int amount) override {
        auto response = client_.post(url_ + "/charge", std::format("customer={}&amount={}", customer, amount));
        if (!response.has_value()) {
            return std::unexpected(response.error());
        }
        if (response->status != 200) {
            return std::unexpected(std::format("the payment service answered {}: {}", response->status, response->body));
        }
        return response->body;
    }

    // ping tells whether the payment service answers.
    std::expected<void, Error> ping() const {
        auto response = client_.get(url_ + "/health");
        if (!response.has_value()) {
            return std::unexpected(response.error());
        }
        if (response->status != 200) {
            return std::unexpected(std::format("the payment service answered {}", response->status));
        }
        return {};
    }

  private:
    std::string url_;
    HttpClient& client_;
};

// RecordingGateway charges nobody and remembers what it was asked to charge.
class RecordingGateway final : public PaymentGateway {
  public:
    using dicxx_inject = void();

    std::expected<std::string, Error> charge(const std::string& customer, int amount) override {
        charges.push_back(std::format("{}:{}", customer, amount));
        return std::format("recorded-{}", charges.size());
    }

    std::vector<std::string> charges;
};

// ---- time ----

using Time = std::chrono::sys_seconds;

// Clock tells the time.
class Clock {
  public:
    virtual ~Clock() = default;
    virtual Time now() const = 0;
};

class SystemClock final : public Clock {
  public:
    using dicxx_inject = void();

    Time now() const override { return std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()); }
};

// FixedClock always tells the same time.
class FixedClock final : public Clock {
  public:
    explicit FixedClock(Time at) : at_(at) {}
    Time now() const override { return at_; }

  private:
    Time at_;
};

// ---- the service ----

// Receipt is what the customer gets.
struct Receipt {
    Order order;
    std::string payment_id;
    Time at;

    std::string to_string() const {
        return std::format("order {} for {}: {} paid ({}) at {:%FT%TZ}", order.id, order.customer, order.amount, payment_id, at);
    }
};

// make_receipt makes a receipt. The clock is a dependency; the order and the payment are known
// only when a receipt is made.
inline Receipt make_receipt(const Clock& clock, Order order, std::string payment_id) {
    return Receipt{std::move(order), std::move(payment_id), clock.now()};
}

// ReceiptPrinter makes receipts. The wiring builds it from make_receipt: assisted injection.
using ReceiptPrinter = std::function<Receipt(Order, std::string)>;

// OrderService takes orders.
class OrderService {
  public:
    using dicxx_inject = void(OrderRepository&, PaymentGateway&, ReceiptPrinter);

    OrderService(OrderRepository& repository, PaymentGateway& gateway, ReceiptPrinter receipt)
        : repository_(repository), gateway_(gateway), receipt_(std::move(receipt)) {}

    std::expected<Receipt, Error> place(const Order& order) {
        auto existing = repository_.find(order.id);
        if (!existing.has_value()) {
            return std::unexpected(existing.error());
        }
        if (existing->has_value()) {
            return std::unexpected(std::format("order {} exists already", order.id));
        }
        auto payment = gateway_.charge(order.customer, order.amount);
        if (!payment.has_value()) {
            return std::unexpected(std::format("order {}: {}", order.id, payment.error()));
        }
        if (auto saved = repository_.save(order); !saved.has_value()) {
            return std::unexpected(saved.error());
        }
        return receipt_(order, *payment);
    }

  private:
    OrderRepository& repository_;
    PaymentGateway& gateway_;
    ReceiptPrinter receipt_;
};

// ---- health ----

// HealthCheck tells whether a part of the application works.
struct HealthCheck {
    std::string name;
    std::function<std::expected<void, Error>()> check;
};

inline HealthCheck repository_check(const OrderRepository& repository) {
    return HealthCheck{"repository", [&repository]() -> std::expected<void, Error> {
                           auto found = repository.find("health-check");
                           if (!found.has_value()) {
                               return std::unexpected(found.error());
                           }
                           return {};
                       }};
}

inline HealthCheck data_dir_check(const DataDir& dir) {
    return HealthCheck{"data directory", [&dir]() -> std::expected<void, Error> {
                           std::error_code failure;
                           if (!std::filesystem::is_directory(dir.path, failure)) {
                               return std::unexpected(std::format("{} is not a directory", dir.path.native()));
                           }
                           return {};
                       }};
}

inline HealthCheck payments_check(const HttpGateway& gateway) {
    return HealthCheck{"payments", [&gateway] { return gateway.ping(); }};
}

// ---- requests ----

// Request is one request to place an order.
struct Request {
    std::string id;
    Order order;
};

// RequestLog is the logger of one request.
struct RequestLog {
    Logger log;
};

inline RequestLog make_request_log(const Logger& log, const Request& request) {
    return RequestLog{log.with("request", request.id)};
}

// OrderHandler handles one request. A new one is made for every request, with that request and
// its logger; the service behind it is shared.
class OrderHandler {
  public:
    using dicxx_inject = void(const Request&, const RequestLog&, OrderService&);

    OrderHandler(const Request& request, const RequestLog& log, OrderService& service)
        : request_(request), log_(log.log), service_(service) {}

    std::expected<Receipt, Error> handle() {
        auto receipt = service_.place(request_.order);
        if (!receipt.has_value()) {
            log_.error("order refused", {{"order", request_.order.id}, {"error", receipt.error()}});
            return receipt;
        }
        log_.info("order placed", {{"order", request_.order.id}, {"payment", receipt->payment_id}});
        return receipt;
    }

  private:
    const Request& request_;
    Logger log_;
    OrderService& service_;
};

}  // namespace shop
