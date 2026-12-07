// Verification of modules with many axes: does its cost follow the number of axes, or the number
// of activations, which doubles with every axis? README.md has the results.
//
//     benchmark_axes [repetitions]
//
// Every axis has two choices and concerns one key: the key has one binding under each choice. The
// keys are named components of type int. In one arrangement the keys stand side by side: the root
// needs every key and a key needs nothing. In the other they form a chain: the root needs the
// first key, and both bindings of a key need the next key.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/dicxx.hpp"
#include "measure.hpp"

namespace {

using benchmarks::Clock;
using benchmarks::require;
using benchmarks::timed;
using benchmarks::Times;
using dicxx::Choice;

enum class A00 { off, on };
enum class A01 { off, on };
enum class A02 { off, on };
enum class A03 { off, on };
enum class A04 { off, on };
enum class A05 { off, on };
enum class A06 { off, on };
enum class A07 { off, on };
enum class A08 { off, on };
enum class A09 { off, on };
enum class A10 { off, on };
enum class A11 { off, on };
enum class A12 { off, on };
enum class A13 { off, on };
enum class A14 { off, on };
enum class A15 { off, on };
enum class A16 { off, on };
enum class A17 { off, on };
enum class A18 { off, on };
enum class A19 { off, on };
enum class A20 { off, on };
enum class A21 { off, on };
enum class A22 { off, on };
enum class A23 { off, on };

using TwoWay = std::array<Choice, 2>;

template <class... Axes> std::vector<TwoWay> choices_of() { return {TwoWay{Choice(Axes::off), Choice(Axes::on)}...}; }

// all_axes lists the choices of every axis.
const std::vector<TwoWay>& all_axes() {
    static const std::vector<TwoWay> axes = choices_of<A00, A01, A02, A03, A04, A05, A06, A07, A08, A09, A10, A11,
                                                       A12, A13, A14, A15, A16, A17, A18, A19, A20, A21, A22, A23>();
    return axes;
}

// The numbers of axes that are measured. A chain of sixteen is verified a few times only, and no
// longer chain at all: its time grows with the square of the number of partial activations.
constexpr std::array<std::size_t, 3> side_by_side_sizes = {8, 16, 24};
constexpr std::array<std::size_t, 4> chain_sizes = {4, 8, 12, 16};
constexpr std::size_t longest_chain_at_full_repetitions = 12;
constexpr std::size_t long_chain_repetitions = 3;

// Planning under every activation is measured up to this number of axes, and less often than the
// rest: the activations of sixteen axes are 65,536 plans.
constexpr std::size_t most_enumerated_axes = 16;
constexpr std::size_t enumeration_repetitions = 11;

enum class Arrangement { side_by_side, chain };

constexpr std::string_view name_of(Arrangement arrangement) {
    return arrangement == Arrangement::side_by_side ? "side by side" : "chain";
}

struct Root {};

std::string key_name(std::size_t axis) { return std::format("k{:02}", axis); }

// build makes the module of an arrangement with the first `count` axes.
dicxx::Module build(Arrangement arrangement, std::size_t count) {
    using namespace dicxx;
    require(count >= 1 && count <= all_axes().size(), "the number of axes is out of range");
    Module out;
    std::vector<Key> keys;
    for (std::size_t axis = 0; axis < count; ++axis) {
        keys.push_back(key_of<int>(key_name(axis)));
    }
    for (std::size_t axis = 0; axis < count; ++axis) {
        for (int choice : {0, 1}) {
            Functoid<int> value = pure(choice);
            if (arrangement == Arrangement::chain && axis + 1 < count) {
                value = value.add_dependencies({keys[axis + 1]});
            }
            out = module(out, make<int>()
                                  .named(key_name(axis))
                                  .tagged(all_axes()[axis][static_cast<std::size_t>(choice)])
                                  .from(value));
        }
    }
    if (arrangement == Arrangement::chain) {
        keys.resize(1);
    }
    return module(out, make<Root>().from(pure(Root{}).add_dependencies(keys)));
}

// activation_of returns the complete activation whose choices are the bits of `number`.
dicxx::Activation activation_of(std::uint64_t number, std::size_t count) {
    std::vector<Choice> choices;
    choices.reserve(count);
    for (std::size_t axis = 0; axis < count; ++axis) {
        choices.push_back(all_axes()[axis][(number >> axis) & 1U]);
    }
    return dicxx::Activation(std::move(choices));
}

constexpr std::uint64_t activations_of(std::size_t count) { return std::uint64_t{1} << count; }

// plan_every plans the root under every complete activation, one after the other, and returns the
// number of steps of all the plans.
std::uint64_t plan_every(const dicxx::Module& module, std::size_t count) {
    const std::vector<dicxx::Key> roots = dicxx::roots<Root>();
    std::uint64_t steps = 0;
    for (std::uint64_t number = 0; number < activations_of(count); ++number) {
        const auto planned = dicxx::plan(module, activation_of(number, count), roots);
        require(planned.has_value(), "planning failed under an activation of a module that verification accepts");
        steps += planned->steps().size();
    }
    return steps;
}

struct Verified {
    Times times;
    dicxx::Report report;
};

Verified verify(const dicxx::Module& module, std::size_t repetitions, std::uint64_t& used) {
    const dicxx::Verification verification = dicxx::Verification().roots<Root>();
    Verified out;
    for (std::size_t r = 0; r < repetitions; ++r) {
        out.report = timed(out.times, [&] { return dicxx::verify(module, verification); });
        used += static_cast<std::uint64_t>(out.report.examined);
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    const std::size_t repetitions = benchmarks::repetitions_from(argc, argv);
    std::uint64_t used = 0;

    std::println("Modules of two-way axes that each concern one key: the key has a binding under each choice.");
    std::println("side by side: the root needs every key. chain: the root needs the first key, and both bindings of "
                 "a key");
    std::println("need the next key.");
    benchmarks::print_build();
    std::println("");

    benchmarks::Table verification({"arrangement", "axes", "activations", "bindings", "pairs examined", "verdict",
                                    "repetitions", "median", "minimum"});
    benchmarks::Table planning({"arrangement", "axes", "plans", "repetitions", "median", "minimum", "median per plan"});
    auto measure = [&](Arrangement arrangement, std::size_t count, std::size_t verifications) {
        const std::string name(name_of(arrangement));
        const std::string axes = std::format("{}", count);
        const dicxx::Module module = build(arrangement, count);
        const Verified verified = verify(module, verifications, used);
        require(verified.report.ran(), "verification did not run");
        const std::string_view verdict =
            verified.report.incomplete ? "incomplete" : (verified.report.ok() ? "passed" : "failed");
        verification.row({name, axes, std::format("{}", activations_of(count)), std::format("{}", module.size()),
                          std::format("{}", verified.report.examined), std::string(verdict),
                          std::format("{}", verified.times.repetitions()),
                          benchmarks::time_text(verified.times.median()),
                          benchmarks::time_text(verified.times.minimum())});

        // one plan, under the activation of the first choices
        const std::vector<dicxx::Key> roots = dicxx::roots<Root>();
        const dicxx::Activation first = activation_of(0, count);
        Times one;
        for (std::size_t r = 0; r < repetitions; ++r) {
            const auto planned = timed(one, [&] { return dicxx::plan(module, first, roots); });
            require(planned.has_value(), "planning failed");
            used += planned->steps().size();
        }
        planning.row({name + ", one activation", axes, "1", std::format("{}", one.repetitions()),
                      benchmarks::time_text(one.median()), benchmarks::time_text(one.minimum()),
                      benchmarks::time_text(one.median())});

        if (count > most_enumerated_axes) {
            return;
        }
        Times every;
        for (std::size_t r = 0; r < std::min(repetitions, enumeration_repetitions); ++r) {
            used += timed(every, [&] { return plan_every(module, count); });
        }
        planning.row({name + ", every activation", axes, std::format("{}", activations_of(count)),
                      std::format("{}", every.repetitions()), benchmarks::time_text(every.median()),
                      benchmarks::time_text(every.minimum()),
                      benchmarks::time_text(every.median() / static_cast<double>(activations_of(count)))});
    };
    for (std::size_t count : side_by_side_sizes) {
        measure(Arrangement::side_by_side, count, repetitions);
    }
    for (std::size_t count : chain_sizes) {
        const bool long_chain = count > longest_chain_at_full_repetitions;
        measure(Arrangement::chain, count, long_chain ? std::min(repetitions, long_chain_repetitions) : repetitions);
    }

    std::println("Verification: the time of one call of verify for the root.");
    std::println("");
    verification.print();
    std::println("Planning: the time of one call of plan under the first activation, and of one call under every "
                 "activation,");
    std::println("one after the other.");
    std::println("");
    planning.print();
    std::println("sum of what the measured operations produced: {}", used);
    return EXIT_SUCCESS;
}
