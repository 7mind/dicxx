// How the classes of shop.hpp fit together: the axes of the application, its root, and its
// modules. Everything here is checked by the compiler: see the static_assert at the end.
#pragma once

#include <expected>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "dicxx/dicxx.hpp"

#include "shop.hpp"

namespace shop {

// The axes of the application. An axis is an enumeration, so the choices of one axis cannot be
// taken for those of another.
#if DICXX_REFLECTION
enum class [[=dicxx::named("repo")]] Repo { prod, dummy };
enum class [[=dicxx::named("world")]] World { real, mock };
enum class [[=dicxx::named("scene")]] Scene { managed, provided };
#else
// A compiler without static reflection knows no annotation: the function dicxx_axis says the name
// of an axis there (dicxx::AxisDeclaration).
enum class Repo { prod, dummy };
enum class World { real, mock };
enum class Scene { managed, provided };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }
constexpr auto dicxx_axis(World) { return dicxx::AxisDeclaration<World>().named("world"); }
constexpr auto dicxx_axis(Scene) { return dicxx::AxisDeclaration<Scene>().named("scene"); }
#endif

// Server is the root of the application: it handles requests and reports health.
class Server {
  public:
    Server(dicxx::Subcontext<OrderHandler>& handlers, const dicxx::Set<HealthCheck>& checks)
        : handlers_(handlers), checks_(checks) {}

    // handle places the order of a request. Everything that belongs to the request is made for it
    // and destroyed when it is done.
    std::expected<Receipt, Error> handle(Request request) {
        auto handled = handlers_.run([](OrderHandler& handler) { return handler.handle(); }, dicxx::local(request));
        if (!handled.has_value()) {
            return std::unexpected(handled.error().to_string());
        }
        return std::move(*handled);
    }

    // health runs the health checks that this assembly of the application has.
    std::vector<std::pair<std::string, std::expected<void, Error>>> health() const {
        std::vector<std::pair<std::string, std::expected<void, Error>>> out;
        for (const HealthCheck& check : checks_) {
            out.emplace_back(check.name, check.check());
        }
        return out;
    }

  private:
    dicxx::Subcontext<OrderHandler>& handlers_;
    const dicxx::Set<HealthCheck>& checks_;
};

// storage binds the repository of orders.
constexpr dicxx::Module storage() {
    using namespace dicxx;
    return module(
        make<OrderRepository>().tagged(Repo::dummy).from<MemoryRepository>(),
        make<OrderRepository>().tagged(Repo::prod).from<FileRepository>(),

        // The file repository needs a directory. Either the application looks after one itself, or
        // it is told where one is. Under repo:dummy nobody asks for a directory, and neither
        // binding runs.
        make<DataDir>().tagged(Scene::managed).from<TempDataDir>(),
        make<DataDir>().tagged(Scene::provided).from<&existing_data_dir>().annotate_arg(0, "data-dir"));
}

// payments binds the payment gateway.
constexpr dicxx::Module payments() {
    using namespace dicxx;
    return module(
        // which of the strings is the address of the payment service is said here, not in the class
        make<HttpGateway>().from<HttpGateway>().annotate_type<std::string>("payments-url"),
        make<PaymentGateway>().tagged(World::real).use<HttpGateway>(),

        make<RecordingGateway>(),
        make<PaymentGateway>().tagged(World::mock).use<RecordingGateway>());
}

// requests is the module of one request: what is bound here is made anew for every request. The
// request itself is supplied by whoever handles it; the service comes from the application.
constexpr dicxx::Module requests() {
    using namespace dicxx;
    return module(make<RequestLog>().from<&make_request_log>(), make<OrderHandler>());
}

// logging binds the logger of the application.
constexpr dicxx::Module logging() {
    using namespace dicxx;
    return module(make<Logger>().from([](std::ostream& out) { return Logger(out); }));
}

// core is the application without its logger.
constexpr dicxx::Module core() {
    using namespace dicxx;
    return module(
        storage(),
        payments(),

        // a default, and a binding that is more specific where the world is mocked
        make<Clock>().from<SystemClock>(),
        make<Clock>().tagged(World::mock).use<FixedClock>(),

        // whichever logger there is, what the application logs is marked as its own
        modify<Logger>().by([](Logger& log) { return log.with("app", "shop"); }),

        make<ReceiptPrinter>().from(factory<Receipt(Order, std::string)>(&make_receipt)),
        make<OrderService>(),

        // which checks there are depends on how the application is assembled
        many<HealthCheck>()
            .add<&repository_check>()
            .add<&data_dir_check>().tagged(Repo::prod)
            .add<&payments_check>().tagged(World::real),

        make_subcontext<OrderHandler>(requests()).local<Request>(),
        make<Server>());
}

// app is the whole application, with a logger of its own.
constexpr dicxx::Module app() { return dicxx::module(core(), logging()); }

// with_settings names the components that the surroundings of the application supply. Which of
// them are needed depends on the activation.
constexpr dicxx::Verification with_settings(const dicxx::Verification& verification) {
    return verification
        .provided<std::ostream>()                               // where the log goes
        .provided(dicxx::key_of<std::string>("payments-url"))   // world:real
        .provided<HttpClient>()                                 // world:real
        .provided(dicxx::key_of<std::string>("data-dir"))       // repo:prod with scene:provided
        .provided<FixedClock>();                                // world:mock
}

// The application can be assembled in eight ways. That each of them gives a plan, given the
// settings, is checked here by the compiler: an assembly that nobody ran lately cannot break
// unnoticed. No constructor runs for this, and nothing of it is in the program.
#if DICXX_DEFINE_STATIC
inline constexpr dicxx::StaticReport wiring = dicxx::verify_static(app, with_settings(dicxx::Verification().roots<Server>()));
static_assert(wiring.ok, wiring.message);
#else
// verify_static keeps its report in static storage, which the frontend without static reflection
// cannot: the verification runs during constant evaluation all the same, without a report
static_assert(dicxx::verify(app(), with_settings(dicxx::Verification().roots<Server>())).ok());
#endif

}  // namespace shop
