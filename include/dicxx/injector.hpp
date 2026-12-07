// Injector: makes plans from modules and executes them.
#pragma once

#include <concepts>
#include <expected>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "dicxx/functoid.hpp"
#include "dicxx/locator.hpp"
#include "dicxx/module.hpp"
#include "dicxx/plan.hpp"
#include "dicxx/planner.hpp"

namespace dicxx {

// RunError tells why Injector::run or Subcontext::run did not return the value of its function:
// no plan, a component that could not be made, an error that the function itself returned, or
// what was thrown while the components were destroyed.
struct RunError {
    std::variant<PlanningError, ProvisioningError, Failure, std::vector<ReleaseError>> cause;
    // cleanup lists what was thrown while the components were destroyed after the function had
    // failed. When the function succeeded, such errors are the cause.
    std::vector<ReleaseError> cleanup = {};

    std::string to_string() const {
        struct Describe {
            std::string operator()(const PlanningError& e) const { return e.to_string(); }
            std::string operator()(const ProvisioningError& e) const { return e.to_string(); }
            std::string operator()(const Failure& e) const { return e.message; }
            std::string operator()(const std::vector<ReleaseError>& errors) const {
                std::string out = "releasing the components failed:";
                for (const ReleaseError& e : errors) {
                    out += " " + e.to_string() + ";";
                }
                return out;
            }
        };
        std::string out = std::visit(Describe{}, cause);
        if (!cleanup.empty()) {
            out += "; releasing the components failed:";
            for (const ReleaseError& e : cleanup) {
                out += " " + e.to_string() + ";";
            }
        }
        return out;
    }
};

namespace detail {

// returnable reports whether a run can give back what its function returns.
template <class X>
inline constexpr bool returnable = std::is_void_v<X> || (std::is_object_v<X> && std::move_constructible<X>);

// RunResult is the result type of a run whose function produces X. It refuses an X that cannot
// leave the run in the words of the library, before std::expected refuses it in its own.
template <class X> struct RunResult {
    static_assert(returnable<X>,
                  "dicxx: a function that is run with components returns nothing or a value that can be moved: a "
                  "reference would refer to a component that is gone when the run ends");
    using type = std::expected<std::conditional_t<returnable<X>, X, void>, RunError>;
};

// faulty_function returns the refusal of a run whose function is no usable functoid, if it is none.
inline std::optional<RunError> faulty_function(const Provider& function, std::string_view what) {
    if (function.defects().empty()) {
        return std::nullopt;
    }
    return RunError{Failure{std::string(what) + ": " + join(function.defects(), "; "), {}, {}}, {}};
}

// call_with_components calls a functoid with the components of a locator, ends the locator, and
// returns the value of the functoid.
//
// `given`, when there is one, is a component for the function alone: the function receives it
// under its key, and the locator keeps what it has under that key.
template <class X>
typename RunResult<X>::type call_with_components(const Functoid<X>& function, Locator locator, const LocatorState& state,
                                                 const Executor::Preset* given = nullptr) {
    const std::vector<Param>& params = function.provider().params();
    std::vector<void*> arguments;
    arguments.reserve(params.size());
    for (const Param& p : params) {
        arguments.push_back(given != nullptr && p.key == given->key ? given->component : state.find(p.key));
    }
    Failure failure;
    Temporary<X> value;
    // if the function throws, the locator is destroyed on the way out and the exception goes on
    const bool ok = function.provider().invoke(Invocation{arguments.data(), &failure}, value.storage());
    if (ok) {
        value.mark_constructed();
    }
    std::vector<ReleaseError> release_errors = locator.close();
    if (!ok) {
        return std::unexpected(RunError{std::move(failure), std::move(release_errors)});
    }
    if (!release_errors.empty()) {
        return std::unexpected(RunError{std::move(release_errors), {}});
    }
    if constexpr (std::is_void_v<X>) {
        return {};
    } else {
        return value.forward();
    }
}

}  // namespace detail

// Injector makes plans from modules and executes them.
//
// An injector is an immutable value and may be used from several threads at once. The default
// Injector has no parent locator.
class Injector {
  public:
    constexpr Injector() noexcept = default;

    // An injector made from a locator inherits it: a key that a module does not bind is taken from
    // the parent, and a key that neither has is a planning error. The locators that the injector
    // produces are children of the parent and must end before it.
    explicit Injector(const Locator& parent) noexcept : parent_(detail::Executor::state_of(parent)) {}

    // plan decides which bindings of the module construct the roots under the activation, and in
    // which order; see dicxx::plan. A key that the module does not bind and the parent locator has
    // is imported.
    constexpr std::expected<Plan, PlanningError> plan(const Module& module, const Activation& activation,
                                                      const std::vector<Key>& roots) const {
        return detail::make_plan(module, activation, roots, outside(nullptr));
    }

    // produce executes a plan: it runs the provider of every step in order and returns a locator
    // with the components. Every call makes its own components; the plan can be produced again.
    //
    // When a provider fails or throws, produce stops, destroys everything it constructed, in the
    // reverse order of construction, and returns the error. The keys the plan imports must be in
    // the parent locator of the injector.
    std::expected<Locator, ProvisioningError> produce(const Plan& plan) const {
        if (parent_ != nullptr && parent_->closed()) {
            return std::unexpected(detail::Executor::closed_parent());
        }
        return detail::Executor::execute(plan, parent_, {});
    }

    // run makes a plan whose roots are the parameters of the function, produces it, calls the
    // function with the components, ends their lives and returns what the function returned:
    //
    //     auto served = injector.run(app(), Activation{Repo::prod}, [](Server& server) { return server.serve(); });
    //
    // The parameters mean what the parameters of a constructor mean. A std::expected that the
    // function returns is unwrapped: its error becomes the error of run. If the function throws,
    // the components are destroyed and the exception goes on.
    template <class Function>
    auto run(const Module& module, const Activation& activation, Function&& function) const {
        auto call = functoid(std::forward<Function>(function));
        using X = typename decltype(call)::produced_type;
        using Result = typename detail::RunResult<X>::type;
        if (auto refusal = detail::faulty_function(call.provider(), "the function of the run")) {
            return Result(std::unexpected(std::move(*refusal)));
        }
        auto planned = plan(module, activation, call.provider().dependencies());
        if (!planned.has_value()) {
            return Result(std::unexpected(RunError{std::move(planned.error()), {}}));
        }
        auto produced = produce(*planned);
        if (!produced.has_value()) {
            return Result(std::unexpected(RunError{std::move(produced.error()), {}}));
        }
        const detail::LocatorState& state = *detail::Executor::state_of(*produced);
        return detail::call_with_components(call, std::move(*produced), state);
    }

    // outside tells which keys the surroundings provide: those listed, and those of the parent
    // locator.
    constexpr detail::Outside outside(const std::vector<Key>* listed) const {
        detail::Outside out;
        out.listed = listed;
        if (parent_ != nullptr) {
            out.has = [](const void* locator, const Key& key) {
                return static_cast<const detail::LocatorState*>(locator)->find(key) != nullptr;
            };
            out.locator = parent_;
        }
        return out;
    }

  private:
    const detail::LocatorState* parent_ = nullptr;
};

}  // namespace dicxx
