// A call through a functoid against the direct call of the same function: what the indirection
// costs that lets a provisioner call a provider without knowing its signature. README.md has the
// results.
//
//     benchmark_functoid [repetitions]
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <print>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "dicxx/dicxx.hpp"
#include "measure.hpp"

namespace {

using benchmarks::Clock;
using benchmarks::hide;
using benchmarks::Times;

// One repetition makes this many calls: one call takes less time than the clock resolves.
constexpr std::size_t calls = 10'000;

constexpr std::uint64_t combine(std::uint64_t a, std::uint64_t b) {
    constexpr std::uint64_t multiplier = 0x9E3779B97F4A7C15ULL;
    constexpr int shift = 29;
    const std::uint64_t mixed = (a ^ b) * multiplier;
    return mixed ^ (mixed >> shift);
}

struct Left {
    std::uint64_t value;
};
struct Right {
    std::uint64_t value;
};

// Sum is what the function produces and what the constructor constructs.
struct Sum {
    Sum(const Left& left, const Right& right) : value(combine(left.value, right.value)) {}
    std::uint64_t value;
};

// add is the function that is called directly and through functoids.
Sum add(const Left& left, const Right& right) { return Sum(left, right); }

constexpr std::uint64_t first_left = 3;
constexpr std::uint64_t first_right = 5;

std::uint64_t value_of(const Sum& sum) { return sum.value; }
std::uint64_t value_of(std::uint64_t number) { return number; }

// repeated times `calls` calls of an operation of the two arguments, which the optimiser does not
// know, per repetition. The values that the calls return are added to `used`.
template <class Operation> Times repeated(std::size_t repetitions, std::uint64_t& used, Operation&& operation) {
    Left left{first_left};
    Right right{first_right};
    Times times;
    for (std::size_t r = 0; r < repetitions; ++r) {
        std::uint64_t sum = 0;
        const Clock::time_point start = Clock::now();
        for (std::size_t call = 0; call < calls; ++call) {
            sum += operation(*hide(&left), *hide(&right));
        }
        const Clock::time_point stop = Clock::now();
        times.add(stop - start, calls);
        used += sum;
        // the next repetition computes other values
        left.value = sum;
    }
    return times;
}

// through times calls of the provider of a functoid, as a provisioner makes them: the arguments
// are addresses of components, and the result is constructed in storage of the caller.
template <class X> Times through(const dicxx::Functoid<X>& functoid, std::size_t repetitions, std::uint64_t& used) {
    static_assert(std::is_trivially_destructible_v<X>, "the benchmark leaves the results without destroying them");
    dicxx::Failure failure;
    return repeated(repetitions, used, [&functoid, &failure](Left& left, Right& right) {
        void* arguments[] = {&left, &right};
        alignas(X) std::byte storage[sizeof(X)];
        const dicxx::Provider& provider = *hide(&functoid.provider());
        const bool made = provider.invoke(dicxx::Invocation{hide(&arguments[0]), &failure}, storage);
        return made ? value_of(*std::launder(reinterpret_cast<X*>(storage))) : 0;
    });
}

}  // namespace

int main(int argc, char** argv) {
    const std::size_t repetitions = benchmarks::repetitions_from(argc, argv);
    std::uint64_t used = 0;

    const Times nothing = repeated(repetitions, used, [](Left& left, Right&) { return left.value; });
    const Times direct = repeated(repetitions, used, [](Left& left, Right& right) { return add(left, right).value; });
    const Times pointer = repeated(repetitions, used, [](Left& left, Right& right) {
        Sum (*const function)(const Left&, const Right&) = hide(&add);
        return function(left, right).value;
    });
    const Times function = through(dicxx::functoid<&add>(), repetitions, used);
    const Times function_pointer = through(dicxx::functoid(&add), repetitions, used);
    const Times closure = through(
        dicxx::functoid([](const Left& left, const Right& right) { return Sum(left, right); }), repetitions, used);
    const Times construction = through(dicxx::constructor<Sum>(), repetitions, used);
    constexpr auto increment = [](Sum&& sum) { return sum.value + 1; };
    const Times mapped_direct =
        repeated(repetitions, used, [&](Left& left, Right& right) { return increment(add(left, right)); });
    const Times mapped = through(dicxx::functoid<&add>().map(increment), repetitions, used);

    std::println("A function of two components that returns a value, called directly and through functoids.");
    benchmarks::print_build();
    std::println("Times are those of one call; a repetition makes as many calls as the column says.");
    std::println("");

    // the ratios are those of the minima: on a machine that others use too, the minimum of a time
    // of a few cycles is steadier than its median
    benchmarks::Table table({"measurement", "repetitions", "operations", "median", "minimum", "minimum / direct call",
                             "minimum / call through a pointer"});
    auto row = [&](std::string name, const Times& times) {
        std::vector<std::string> cells = benchmarks::row_of(std::move(name), times);
        cells.push_back(benchmarks::ratio_text(times.minimum(), direct.minimum()));
        cells.push_back(benchmarks::ratio_text(times.minimum(), pointer.minimum()));
        table.row(std::move(cells));
    };
    row("nothing: the loop, which reads one argument", nothing);
    row("direct call, which the compiler may inline: add(left, right)", direct);
    row("call through a pointer that the compiler cannot follow", pointer);
    row("functoid<&add>()", function);
    row("functoid(&add), a pointer to the function", function_pointer);
    row("functoid(closure)", closure);
    row("constructor<Sum>()", construction);
    row("direct call and a second function: increment(add(left, right))", mapped_direct);
    row("functoid<&add>().map(increment)", mapped);
    table.print();
    std::println("sum of what the measured operations produced: {}", used);
    return EXIT_SUCCESS;
}
