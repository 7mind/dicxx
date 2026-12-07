// The run-time cost of every phase of the library on a generated application, against the same
// application wired by hand. generate.sh writes the application (graph.hpp) and what joins it
// with the library (module.hpp); the program is built once per size of the application.
// README.md says what is measured and has the results.
//
//     benchmark_runtime_100 [repetitions]
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <format>
#include <memory>
#include <new>
#include <print>
#include <string>
#include <utility>
#include <vector>

#include "dicxx/dicxx.hpp"
#include "graph.hpp"
#include "measure.hpp"
#include "module.hpp"

namespace {

using benchmarks::Clock;
using benchmarks::keep;
using benchmarks::require;
using benchmarks::timed;
using benchmarks::Times;

// A repetition of a measurement of the hand-wired application constructs this many components:
// one application is constructed in less time than the clock resolves.
constexpr std::size_t hand_wired_components = 10'000;
constexpr std::size_t hand_wired_batch = std::max<std::size_t>(1, hand_wired_components / graph::components);

// A repetition that times the production, the closing and the destruction of locators has as many
// locators as make this many components: a small application is closed in little more time than
// two readings of the clock take.
constexpr std::size_t locator_components = 100;
constexpr std::size_t locator_batch = std::max<std::size_t>(1, locator_components / graph::components);

// A repetition of a measurement of lookups reads the sample of components this often.
constexpr std::size_t lookup_rounds = 1000;

// Slot is the memory of one hand-wired application.
struct Slot {
    alignas(graph::Handwired) std::byte bytes[sizeof(graph::Handwired)];

    graph::Handwired* wired() noexcept { return std::launder(reinterpret_cast<graph::Handwired*>(bytes)); }
};

// Measurements holds the times of everything the program measures. `used` is the sum of what the
// measured operations produced: it is printed, so that none of them is without effect.
struct Measurements {
    Times clock;
    Times build;
    Times plan;
    Times thaw;
    Times verify;
    Times produce;
    Times close;
    Times destroy;
    Times production;
    Times construct_by_hand;
    Times destroy_by_hand;
    Times lookup;
    Times member_access;
    Times whole_by_hand;
    Times whole_planned;
    Times whole_thawed;
    int examined = 0;
    std::uint64_t used = 0;
};

// check_once establishes, before anything is timed, that the library and the hand-wired code
// construct the same application: the same values, and the same components destroyed.
void check_once() {
    const dicxx::Module module = graph::app();
    require(module.size() == graph::bindings, "the module has another number of bindings than the generator says");
    const auto planned = dicxx::plan(module, graph::assembly(), graph::roots());
    require(planned.has_value(), "planning failed");
    require(planned->steps().size() == graph::components,
            "the plan has another number of steps than the application has components");
    const auto thawed = graph::static_plan().thaw(module);
    require(thawed.has_value(), "the static plan does not join the module");
    require(thawed->to_string() == planned->to_string(), "the static plan is not the plan that planning gives");
    const dicxx::Report report = dicxx::verify(module, dicxx::Verification().roots<graph::Root>());
    require(report.ok(), "verification failed");

    const std::uint64_t torn_before = graph::torn;
    std::uint64_t by_library = 0;
    {
        auto locator = dicxx::Injector().produce(*planned);
        require(locator.has_value(), "provisioning failed");
        by_library = locator->get<graph::Root>().read();
        require(graph::lookups(*locator) != 0, "the sample of components has no values");
        require(locator->close().empty(), "closing the locator failed");
    }
    const std::uint64_t torn_by_library = graph::torn - torn_before;
    std::uint64_t by_hand = 0;
    {
        const graph::Handwired wired;
        by_hand = wired.root.read();
    }
    const std::uint64_t torn_by_hand = graph::torn - torn_before - torn_by_library;
    require(by_library == by_hand, "the root of the library differs from the root wired by hand");
    require(torn_by_library == torn_by_hand, "the library destroyed other components than the hand-wired code");
}

void measure_clock(Measurements& m, std::size_t repetitions) {
    for (std::size_t r = 0; r < repetitions; ++r) {
        timed(m.clock, [] {});
    }
}

// measure_phases times the phases of the library one by one: every repetition builds a module,
// plans it, joins it with the static plan, verifies it, and produces, closes and destroys
// locators.
void measure_phases(Measurements& m, std::size_t repetitions) {
    const dicxx::Activation assembly = graph::assembly();
    const std::vector<dicxx::Key> roots = graph::roots();
    const dicxx::Verification verification = dicxx::Verification().roots<graph::Root>();
    const dicxx::Injector injector;
    std::vector<std::expected<dicxx::Locator, dicxx::ProvisioningError>> produced;
    produced.reserve(locator_batch);
    for (std::size_t r = 0; r < repetitions; ++r) {
        const dicxx::Module module = timed(m.build, [] { return graph::app(); });
        m.used += module.size();

        const auto planned = timed(m.plan, [&] { return dicxx::plan(module, assembly, roots); });
        require(planned.has_value(), "planning failed");
        m.used += planned->steps().size();

        const auto thawed = timed(m.thaw, [&] { return graph::static_plan().thaw(module); });
        require(thawed.has_value(), "the static plan does not join the module");
        m.used += thawed->steps().size();

        const dicxx::Report report = timed(m.verify, [&] { return dicxx::verify(module, verification); });
        require(report.ok(), "verification failed");
        m.examined = report.examined;
        m.used += static_cast<std::uint64_t>(report.examined);

        const Clock::time_point start = Clock::now();
        for (std::size_t i = 0; i < locator_batch; ++i) {
            produced.push_back(injector.produce(*planned));
        }
        const Clock::time_point made = Clock::now();
        for (const auto& locator : produced) {
            require(locator.has_value(), "provisioning failed");
            m.used += locator->get<graph::Root>().read();
        }
        const Clock::time_point closing = Clock::now();
        for (auto& locator : produced) {
            m.used += locator->close().size();
        }
        const Clock::time_point closed = Clock::now();
        produced.clear();
        const Clock::time_point destroyed = Clock::now();
        m.produce.add(made - start, locator_batch);
        m.close.add(closed - closing, locator_batch);
        m.destroy.add(destroyed - closed, locator_batch);
    }
}

// measure_production produces from one plan again and again: what a program does that keeps its
// plan.
void measure_production(Measurements& m, std::size_t repetitions) {
    const dicxx::Module module = graph::app();
    const auto planned = dicxx::plan(module, graph::assembly(), graph::roots());
    require(planned.has_value(), "planning failed");
    const dicxx::Injector injector;
    for (std::size_t r = 0; r < repetitions; ++r) {
        timed(m.production, [&] {
            const auto produced = injector.produce(*planned);
            require(produced.has_value(), "provisioning failed");
            m.used += produced->get<graph::Root>().read();
            // the destructor of the locator closes it
        });
    }
}

void measure_by_hand(Measurements& m, std::size_t repetitions) {
    std::vector<Slot> slots(hand_wired_batch);
    for (std::size_t r = 0; r < repetitions; ++r) {
        const Clock::time_point start = Clock::now();
        for (Slot& slot : slots) {
            ::new (slot.bytes) graph::Handwired;
        }
        keep(slots.data());
        const Clock::time_point constructed = Clock::now();
        for (Slot& slot : slots) {
            m.used += slot.wired()->root.read();
        }
        const Clock::time_point destroying = Clock::now();
        for (std::size_t i = slots.size(); i-- > 0;) {
            std::destroy_at(slots[i].wired());
        }
        keep(&graph::torn);
        const Clock::time_point destroyed = Clock::now();
        m.construct_by_hand.add(constructed - start, slots.size());
        m.destroy_by_hand.add(destroyed - destroying, slots.size());
    }
}

void measure_lookups(Measurements& m, std::size_t repetitions) {
    const dicxx::Module module = graph::app();
    const auto planned = dicxx::plan(module, graph::assembly(), graph::roots());
    require(planned.has_value(), "planning failed");
    const auto locator = dicxx::Injector().produce(*planned);
    require(locator.has_value(), "provisioning failed");
    const graph::Handwired wired;
    constexpr std::size_t lookups_per_repetition = lookup_rounds * graph::lookup_count;
    for (std::size_t r = 0; r < repetitions; ++r) {
        std::uint64_t sum = 0;
        const Clock::time_point start = Clock::now();
        for (std::size_t round = 0; round < lookup_rounds; ++round) {
            sum += graph::lookups(*benchmarks::hide(&*locator));
        }
        const Clock::time_point looked_up = Clock::now();
        for (std::size_t round = 0; round < lookup_rounds; ++round) {
            sum += graph::lookups(*benchmarks::hide(&wired));
        }
        const Clock::time_point accessed = Clock::now();
        m.lookup.add(looked_up - start, lookups_per_repetition);
        m.member_access.add(accessed - looked_up, lookups_per_repetition);
        m.used += sum;
    }
}

// measure_whole times an assembly from nothing to nothing in the three ways: by hand; with a plan
// that is made at run time; with the plan that the compiler made.
void measure_whole(Measurements& m, std::size_t repetitions) {
    const dicxx::Activation assembly = graph::assembly();
    const std::vector<dicxx::Key> roots = graph::roots();
    const dicxx::Injector injector;
    for (std::size_t r = 0; r < repetitions; ++r) {
        const Clock::time_point start = Clock::now();
        for (std::size_t i = 0; i < hand_wired_batch; ++i) {
            graph::Handwired wired;
            keep(&wired);
            m.used += wired.root.read();
        }
        const Clock::time_point stop = Clock::now();
        m.whole_by_hand.add(stop - start, hand_wired_batch);

        timed(m.whole_planned, [&] {
            const dicxx::Module module = graph::app();
            const auto planned = dicxx::plan(module, assembly, roots);
            require(planned.has_value(), "planning failed");
            const auto produced = injector.produce(*planned);
            require(produced.has_value(), "provisioning failed");
            m.used += produced->get<graph::Root>().read();
        });

        timed(m.whole_thawed, [&] {
            const dicxx::Module module = graph::app();
            const auto thawed = graph::static_plan().thaw(module);
            require(thawed.has_value(), "the static plan does not join the module");
            const auto produced = injector.produce(*thawed);
            require(produced.has_value(), "provisioning failed");
            m.used += produced->get<graph::Root>().read();
        });
    }
}

// per_component renders the median of a measurement divided by the number of components.
std::string per_component(const Times& times) {
    return benchmarks::time_text(times.median() / static_cast<double>(graph::components));
}

void print_measurements(const Measurements& m) {
    benchmarks::Table table({"measurement", "repetitions", "operations", "median", "minimum", "median per component"});
    auto row = [&](std::string name, const Times& times, const std::string& each) {
        std::vector<std::string> cells = benchmarks::row_of(std::move(name), times);
        cells.push_back(each);
        table.row(std::move(cells));
    };
    const std::string no_components;
    row("nothing: two readings of the clock", m.clock, no_components);
    row("build the module: app()", m.build, per_component(m.build));
    row("plan", m.plan, per_component(m.plan));
    row("thaw the plan of plan_static", m.thaw, per_component(m.thaw));
    row(std::format("verify ({} pairs examined)", m.examined), m.verify, per_component(m.verify));
    row("produce", m.produce, per_component(m.produce));
    row("close", m.close, per_component(m.close));
    row("destroy the closed locator", m.destroy, per_component(m.destroy));
    row("produce and destroy, again from one plan", m.production, per_component(m.production));
    row("by hand: construct", m.construct_by_hand, per_component(m.construct_by_hand));
    row("by hand: destroy", m.destroy_by_hand, per_component(m.destroy_by_hand));
    row("Locator::get of one component", m.lookup, no_components);
    row("by hand: read of one member", m.member_access, no_components);
    row("whole, by hand: construct, destroy", m.whole_by_hand, per_component(m.whole_by_hand));
    row("whole, planned at run time: app(), plan, produce, destroy", m.whole_planned, per_component(m.whole_planned));
    row("whole, planned by the compiler: app(), thaw, produce, destroy", m.whole_thawed, per_component(m.whole_thawed));
    table.print();

    benchmarks::Table ratios({"comparison", "ratio of the medians", "ratio of the minima"});
    auto ratio = [&](std::string name, const Times& numerator, const Times& denominator) {
        ratios.row({std::move(name), benchmarks::ratio_text(numerator.median(), denominator.median()),
                    benchmarks::ratio_text(numerator.minimum(), denominator.minimum())});
    };
    ratio("produce / by hand: construct", m.produce, m.construct_by_hand);
    ratio("close / by hand: destroy", m.close, m.destroy_by_hand);
    ratio("produce and destroy, again from one plan / whole, by hand", m.production, m.whole_by_hand);
    ratio("whole, planned at run time / whole, by hand", m.whole_planned, m.whole_by_hand);
    ratio("whole, planned by the compiler / whole, by hand", m.whole_thawed, m.whole_by_hand);
    ratio("whole, planned by the compiler / whole, planned at run time", m.whole_thawed, m.whole_planned);
    ratio("thaw / plan", m.thaw, m.plan);
    ratio("Locator::get / by hand: read of one member", m.lookup, m.member_access);
    ratios.print();
}

}  // namespace

int main(int argc, char** argv) {
    const std::size_t repetitions = benchmarks::repetitions_from(argc, argv);
    check_once();

    std::println("An application of {} components, wired by the library and by hand.", graph::components);
    std::println("components: {}; bindings: {}; keys with two tagged bindings: {}; axes: {}; width: {}; depth: {};",
                 graph::components, graph::bindings, graph::variants, graph::axes, graph::width, graph::depth);
    std::println("dependencies of a component: at most {}, of the root: {}; translation units of the module: {}",
                 graph::most_dependencies, graph::root_dependencies, graph::parts);
    benchmarks::print_build();
    std::println("Times are those of one operation; a repetition runs the operation as often as the column says.");
    std::println("");

    Measurements m;
    measure_clock(m, repetitions);
    measure_phases(m, repetitions);
    measure_production(m, repetitions);
    measure_by_hand(m, repetitions);
    measure_lookups(m, repetitions);
    measure_whole(m, repetitions);
    print_measurements(m);
    std::println("sum of what the measured operations produced: {}", m.used);
    return EXIT_SUCCESS;
}
