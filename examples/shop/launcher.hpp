// The shop as a role application: one program with several entrypoints, of which every launch
// runs those that its command line names.
//
//     shop :help
//     shop :seed alice:100 bob:200                  place two orders and end
//     shop :api --listen=127.0.0.1:8080             serve orders until interrupted
//     shop -u repo:prod :seed alice:100 :api        seed, then serve; both use one repository
//     shop -u world:real --payments-url=http://127.0.0.1:9000 :health
//
// After examples/shop/launcher.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026
// Septimal Mind) at revision 742f5dd. module.hpp says how the classes of the shop fit together;
// this file adds the roles, and what the launch of a program supplies: the settings that come from
// the command line, the network, and the place where the log goes.
#pragma once

#include <algorithm>
#include <charconv>
#include <chrono>
#include <expected>
#include <memory>
#include <optional>
#include <ostream>
#include <streambuf>
#include <string>
#include <string_view>
#include <syncstream>
#include <utility>
#include <vector>

#include "dicxx/roles/roles.hpp"

#include "http.hpp"
#include "module.hpp"

namespace shop {

// ---- options of the application ----

constexpr dicxx::cli::ArgDef data_dir_option() {
    return dicxx::cli::arg("data-dir", "d", "the data directory, with -u scene:provided", "<dir>");
}
constexpr dicxx::cli::ArgDef payments_option() {
    return dicxx::cli::arg("payments-url", "p", "the payment service, with -u world:real", "<url>");
}

// option_of returns the value of an option of the application on the command line, or the empty
// text.
inline std::string option_of(const dicxx::cli::RoleAppArgs& args, const dicxx::cli::ArgDef& option) {
    const auto given = args.global_parameters.find_value(option);
    return given.has_value() ? given->value : std::string();
}

// integer reads a decimal number, with or without a sign, that is the whole text.
inline std::optional<int> integer(std::string_view text) {
    if (text.starts_with('+')) {
        text.remove_prefix(1);
    }
    int number = 0;
    const auto read = std::from_chars(text.data(), text.data() + text.size(), number);
    if (text.empty() || read.ec != std::errc() || read.ptr != text.data() + text.size()) {
        return std::nullopt;
    }
    return number;
}

// HealthResults are the results of health checks, each with the name of its check.
using HealthResults = std::vector<std::pair<std::string, std::expected<void, Error>>>;

// health_report renders the results of the health checks, one per line, sorted by name, and tells
// whether all of them passed.
inline std::pair<std::string, bool> health_report(HealthResults results) {
    std::ranges::sort(results, {}, [](const auto& result) { return result.first; });
    std::string report;
    bool healthy = true;
    for (const auto& [name, result] : results) {
        healthy = healthy && result.has_value();
        report += name + ": " + (result.has_value() ? std::string("ok") : result.error()) + "\n";
    }
    return {report, healthy};
}

// ---- the role :api ----

constexpr dicxx::cli::ArgDef listen_option() {
    return dicxx::cli::arg("listen", "l", "the address to listen on (127.0.0.1:8080 by default)", "<host:port>");
}

// api_role serves orders over HTTP.
constexpr dicxx::roles::Descriptor api_role() {
    return {
        .id = "api",
        .doc = "serve orders over HTTP until the application is stopped",
        .notes = "POST /orders with id, customer and amount places an order; GET /health reports the health checks",
        .options = dicxx::cli::options(listen_option()),
    };
}

// Api is the service behind the role :api.
class Api {
  public:
    using dicxx_inject = void(Server&, const Logger&, dicxx::roles::Output);

    Api(Server& server, const Logger& log, dicxx::roles::Output out) : server_(server), log_(log), out_(out) {}

    // start listens, and answers requests in a thread of its own. What it returns stops accepting
    // requests and waits for the one that is being answered.
    std::expected<dicxx::roles::Stop, Error> start(const dicxx::cli::EntrypointArgs& args) {
        constexpr std::string_view default_address = "127.0.0.1:8080";
        const auto given = args.find_value(listen_option());
        auto listening = http::Server::listen(given.has_value() ? std::string_view(given->value) : default_address,
                                              [this](const http::Request& request) { return answer(request); });
        if (!listening.has_value()) {
            return std::unexpected(listening.error());
        }
        http_ = std::move(*listening);
        // the address is what the role was asked for, so it goes to the output and not to the log
        out_.print("listening on http://" + http_->address() + "\n");
        return dicxx::roles::Stop([this] {
            http_->stop();
            log_.info("the API stops", {{"requests", std::to_string(requests_)}});
        });
    }

  private:
    // answer runs in the thread of the HTTP server, for one request at a time.
    http::Response answer(const http::Request& request) {
        if (request.method == "POST" && request.path == "/orders") {
            const std::string id = http::form_value(request.body, "id");
            const std::string customer = http::form_value(request.body, "customer");
            const std::optional<int> amount = integer(http::form_value(request.body, "amount"));
            if (!amount.has_value() || id.empty() || customer.empty()) {
                return {http::bad_request, "an order needs id, customer and amount\n"};
            }
            ++requests_;
            const Request placed{"req-" + std::to_string(requests_), Order{id, customer, *amount}};
            const auto receipt = server_.handle(placed);
            if (!receipt.has_value()) {
                return {http::conflict, receipt.error() + "\n"};
            }
            return {http::ok, receipt->to_string() + "\n"};
        }
        if (request.method == "GET" && request.path == "/health") {
            const auto [report, healthy] = health_report(server_.health());
            return {healthy ? http::ok : http::unavailable, report};
        }
        return {http::not_found, "no such page\n"};
    }

    Server& server_;
    Logger log_;
    dicxx::roles::Output out_;
    std::unique_ptr<http::Server> http_;
    // requests counts the orders that reached the application. It belongs to the thread of the
    // HTTP server while that runs.
    int requests_ = 0;
};

// ---- the role :seed ----

constexpr dicxx::cli::ArgDef prefix_option() {
    return dicxx::cli::arg("prefix", "p", "the prefix of the order identifiers (\"seed\" by default)", "<text>");
}

// seed_role places the orders that its arguments describe.
constexpr dicxx::roles::Descriptor seed_role() {
    return {
        .id = "seed",
        .doc = "place the orders given as customer:amount",
        .options = dicxx::cli::options(prefix_option()),
        .free_args = true,
    };
}

// Seed is the task behind the role :seed. It needs the order service and nothing of the API.
class Seed {
  public:
    using dicxx_inject = void(OrderService&, dicxx::roles::Output);

    Seed(OrderService& service, dicxx::roles::Output out) : service_(service), out_(out) {}

    std::expected<void, Error> start(const dicxx::cli::EntrypointArgs& args) {
        const auto given = args.find_value(prefix_option());
        const std::string prefix = given.has_value() ? given->value : "seed";
        for (std::size_t i = 0; i < args.free_args.size(); ++i) {
            const std::string_view argument = args.free_args[i];
            const std::size_t colon = argument.find(':');
            const std::string_view customer = argument.substr(0, colon);
            const std::optional<int> amount =
                colon == std::string_view::npos ? std::nullopt : integer(argument.substr(colon + 1));
            if (!amount.has_value() || customer.empty()) {
                return std::unexpected("\"" + std::string(argument) + "\" is not an order: customer:amount expected");
            }
            const Order order{prefix + "-" + std::to_string(i + 1), std::string(customer), *amount};
            const auto receipt = service_.place(order);
            if (!receipt.has_value()) {
                return std::unexpected(receipt.error());
            }
            out_.print(receipt->to_string() + "\n");
        }
        return {};
    }

  private:
    OrderService& service_;
    dicxx::roles::Output out_;
};

// ---- the role :health ----

// health_role runs the health checks once.
constexpr dicxx::roles::Descriptor health_role() {
    return {.id = "health", .doc = "run the health checks of this assembly once and fail if one fails"};
}

// Health is the task behind the role :health.
class Health {
  public:
    using dicxx_inject = void(const dicxx::Set<HealthCheck>&, dicxx::roles::Output);

    Health(const dicxx::Set<HealthCheck>& checks, dicxx::roles::Output out) : checks_(checks), out_(out) {}

    std::expected<void, Error> start(const dicxx::cli::EntrypointArgs&) {
        HealthResults results;
        for (const HealthCheck& check : checks_) {
            results.emplace_back(check.name, check.check());
        }
        const auto [report, healthy] = health_report(std::move(results));
        out_.print(report);
        if (!healthy) {
            return std::unexpected("the application is not healthy");
        }
        return {};
    }

  private:
    const dicxx::Set<HealthCheck>& checks_;
    dicxx::roles::Output out_;
};

// ---- what the launch of a program supplies ----

// NetworkClient is the HTTP client of the real world.
class NetworkClient final : public HttpClient {
  public:
    using dicxx_inject = void();

    std::expected<HttpResponse, Error> get(const std::string& url) override {
        return answer_of(http::call("GET", url, ""));
    }
    std::expected<HttpResponse, Error> post(const std::string& url, const std::string& form) override {
        return answer_of(http::call("POST", url, form));
    }

  private:
    static std::expected<HttpResponse, Error> answer_of(std::expected<http::Response, http::Error> answer) {
        if (!answer.has_value()) {
            return std::unexpected(answer.error());
        }
        return HttpResponse{answer->status, std::move(answer->body)};
    }
};

// LogLines is where the logger of the shop writes when the launcher runs the shop: a stream that
// hands every complete line, as a whole, to the stream of the launcher's log. The launcher writes
// its own lines in the same way, so the lines of the two loggers do not mix, whichever threads
// write them.
//
// The logger of the shop keeps its own form and knows no levels: the options -ll and -lf of the
// command line concern the log of the launcher. The stream itself is not for several threads at
// once; the shop logs from one thread at a time.
class LogLines : public std::ostream {
  public:
    using dicxx_inject = void(const dicxx::roles::Logger&);

    explicit LogLines(const dicxx::roles::Logger& launcher) : std::ostream(&lines_), lines_(launcher.stream()) {}

  private:
    class Lines : public std::streambuf {
      public:
        explicit Lines(std::ostream& target) : target_(target) {}

      protected:
        int_type overflow(int_type c) override {
            if (!traits_type::eq_int_type(c, traits_type::eof())) {
                add(traits_type::to_char_type(c));
            }
            return traits_type::not_eof(c);
        }

        std::streamsize xsputn(const char* text, std::streamsize count) override {
            for (std::streamsize i = 0; i < count; ++i) {
                add(text[i]);
            }
            return count;
        }

      private:
        void add(char c) {
            line_ += c;
            if (c == '\n') {
                std::osyncstream(target_) << line_ << std::flush;
                line_.clear();
            }
        }

        std::ostream& target_;
        std::string line_;
    };

    Lines lines_;
};

// noon is the time of the mocked world.
constexpr Time noon() {
    using namespace std::chrono;
    return sys_days{2026y / December / 6} + 12h;
}

// ---- the application ----

// launcher_module binds the roles of the shop, and what the classes of module.hpp expect from
// their surroundings.
constexpr dicxx::Module launcher_module() {
    using namespace dicxx;
    return module(
        make<Api>(), make<Seed>(), make<Health>(),

        // the settings of the application are options of its command line
        make<std::string>().named("data-dir").from([](const cli::RoleAppArgs& args) {
            return option_of(args, data_dir_option());
        }),
        make<std::string>().named("payments-url").from([](const cli::RoleAppArgs& args) {
            return option_of(args, payments_option());
        }),
        // the payment service of the real world is reached over the network
        make<HttpClient>().from<NetworkClient>(),
        // the mocked world has a clock that stands still
        make<FixedClock>().from([] { return FixedClock(noon()); }),
        // the shop logs where the launcher logs
        make<std::ostream>().from<LogLines>());
}

// launcher_roles declares the roles of the shop, beside the modules that bind their components.
constexpr dicxx::roles::Roles launcher_roles() {
    using namespace dicxx;
    return roles::Roles(roles::service<Api>(api_role()), roles::task<Seed>(seed_role()),
                        roles::task<Health>(health_role()), roles::bundled());
}

// launcher is the shop as a role application. Without -u it keeps orders in memory, records
// payments instead of making them, and would look after its data directory itself.
constexpr dicxx::roles::App launcher() {
    using namespace dicxx;
    return roles::App{
        .name = "shop",
        .version = "example",
        .module = module(app(), launcher_module()),
        .roles = launcher_roles(),
        .default_activation = Activation{Repo::dummy, World::mock, Scene::managed},
        .options = cli::options(data_dir_option(), payments_option()),
    };
}

// Every role of the shop can be assembled under every combination of its three axes. The compiler
// checks that here: no constructor runs for it, and nothing of it is in the program.
inline constexpr dicxx::StaticReport launcher_wiring =
    dicxx::roles::check_static(launcher, dicxx::roles::CheckConfig{});
static_assert(launcher_wiring.ok, launcher_wiring.message);

}  // namespace shop
