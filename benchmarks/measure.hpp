// What the benchmark programs share: the clock, the repetition of a measurement with the median
// and the minimum of its times, the barriers that keep the optimiser from removing the work that
// is measured, and the table that a program prints.
#pragma once

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <print>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace benchmarks {

using Clock = std::chrono::steady_clock;

// default_repetitions is how often a measurement is repeated when the command line gives no
// number. It is odd, so that the median is one of the times.
inline constexpr std::size_t default_repetitions = 1001;

// require stops the program when a benchmark does not do what it says it measures: its numbers
// would mean nothing.
inline void require(bool condition, std::string_view what) {
    if (!condition) {
        std::println(stderr, "benchmark: {}", what);
        std::exit(EXIT_FAILURE);
    }
}

// repetitions_from reads the number of repetitions from the command line of a program that takes
// it as its only, optional argument.
inline std::size_t repetitions_from(int argc, char** argv) {
    if (argc == 1) {
        return default_repetitions;
    }
    const std::string_view text = argc == 2 ? argv[1] : "";
    std::size_t repetitions = 0;
    const std::from_chars_result parsed = std::from_chars(text.data(), text.data() + text.size(), repetitions);
    if (parsed.ec != std::errc() || parsed.ptr != text.data() + text.size() || repetitions == 0) {
        std::println(stderr, "usage: {} [repetitions]", argv[0]);
        std::exit(EXIT_FAILURE);
    }
    return repetitions;
}

// hide returns the pointer it is given as a value that the optimiser knows nothing about: what the
// program computes through the result is computed at every call, and is not moved out of a loop.
//
// The empty assembler statement, an extension of GCC, emits no instruction.
template <class T> [[gnu::always_inline]] inline T* hide(T* pointer) {
    asm volatile("" : "+r"(pointer));
    return pointer;
}

// keep makes the optimiser assume that the object at the pointer, and all other memory, is read
// and written here by code it does not know: what was computed before is in memory by now.
template <class T> [[gnu::always_inline]] inline void keep(T* object) { asm volatile("" : : "g"(object) : "memory"); }

// Times collects, for every repetition of a measurement, the time of one operation in nanoseconds.
class Times {
  public:
    // add records a repetition that ran the operation `operations` times.
    void add(Clock::duration elapsed, std::size_t operations) {
        const std::chrono::duration<double, std::nano> nanoseconds = elapsed;
        times_.push_back(nanoseconds.count() / static_cast<double>(operations));
        operations_ = operations;
    }

    std::size_t repetitions() const noexcept { return times_.size(); }
    // operations is how often the last repetition ran the operation.
    std::size_t operations() const noexcept { return operations_; }

    double minimum() const { return *std::ranges::min_element(times_); }

    // median is the middle of the times, or the mean of the two in the middle.
    double median() const {
        std::vector<double> sorted = times_;
        std::ranges::sort(sorted);
        const std::size_t middle = sorted.size() / 2;
        return sorted.size() % 2 == 1 ? sorted[middle] : (sorted[middle - 1] + sorted[middle]) / 2;
    }

  private:
    std::vector<double> times_;
    std::size_t operations_ = 0;
};

// timed runs an operation once, adds its time to `times` and returns what the operation returned.
// What the operation returns is destroyed by the caller, after the time was taken.
template <class Operation> auto timed(Times& times, Operation&& operation) {
    if constexpr (std::is_void_v<std::invoke_result_t<Operation&>>) {
        const Clock::time_point start = Clock::now();
        operation();
        const Clock::time_point stop = Clock::now();
        times.add(stop - start, 1);
    } else {
        const Clock::time_point start = Clock::now();
        auto result = operation();
        const Clock::time_point stop = Clock::now();
        times.add(stop - start, 1);
        return result;
    }
}

// time_text renders nanoseconds in the unit that leaves one to three digits before the point.
inline std::string time_text(double nanoseconds) {
    constexpr double thousand = 1000;
    constexpr double few = 10;
    if (nanoseconds < few) {
        return std::format("{:.2f} ns", nanoseconds);
    }
    if (nanoseconds < thousand) {
        return std::format("{:.1f} ns", nanoseconds);
    }
    if (nanoseconds < thousand * thousand) {
        return std::format("{:.2f} us", nanoseconds / thousand);
    }
    if (nanoseconds < thousand * thousand * thousand) {
        return std::format("{:.2f} ms", nanoseconds / (thousand * thousand));
    }
    return std::format("{:.2f} s", nanoseconds / (thousand * thousand * thousand));
}

// ratio_text renders the quotient of two times.
inline std::string ratio_text(double numerator, double denominator) {
    constexpr double few = 10;
    const double ratio = numerator / denominator;
    return ratio < few ? std::format("{:.2f}", ratio) : std::format("{:.1f}", ratio);
}

// Table is what a program prints: a table in the notation of Markdown, with the columns padded so
// that it reads as plain text too. The first column is text, the others are numbers.
class Table {
  public:
    explicit Table(std::vector<std::string> columns) : columns_(std::move(columns)) {}

    void row(std::vector<std::string> cells) {
        require(cells.size() == columns_.size(), "a row of a table has one cell per column");
        rows_.push_back(std::move(cells));
    }

    void print() const {
        std::vector<std::size_t> widths;
        for (std::size_t column = 0; column < columns_.size(); ++column) {
            std::size_t width = columns_[column].size();
            for (const std::vector<std::string>& cells : rows_) {
                width = std::max(width, cells[column].size());
            }
            widths.push_back(width);
        }
        print_row(columns_, widths);
        std::string rule = "|";
        for (std::size_t column = 0; column < columns_.size(); ++column) {
            // a colon at the right end aligns a column of numbers to the right
            rule += " " + std::string(widths[column] - 1, '-') + (column == 0 ? "-" : ":") + " |";
        }
        std::println("{}", rule);
        for (const std::vector<std::string>& cells : rows_) {
            print_row(cells, widths);
        }
        std::println("");
    }

  private:
    static void print_row(const std::vector<std::string>& cells, const std::vector<std::size_t>& widths) {
        std::string line = "|";
        for (std::size_t column = 0; column < cells.size(); ++column) {
            line += column == 0 ? std::format(" {:<{}} |", cells[column], widths[column])
                                : std::format(" {:>{}} |", cells[column], widths[column]);
        }
        std::println("{}", line);
    }

    std::vector<std::string> columns_;
    std::vector<std::vector<std::string>> rows_;
};

// row_of renders a measurement as the cells that every table starts with after the name: the
// repetitions, the operations per repetition, the median and the minimum.
inline std::vector<std::string> row_of(std::string name, const Times& times) {
    return {std::move(name), std::format("{}", times.repetitions()), std::format("{}", times.operations()),
            time_text(times.median()), time_text(times.minimum())};
}

// print_build says how the program was built, as far as the program can know.
inline void print_build() {
#if defined(__OPTIMIZE__)
    constexpr std::string_view optimised = "yes";
#else
    constexpr std::string_view optimised = "no";
#endif
#if defined(NDEBUG)
    constexpr std::string_view assertions = "off";
#else
    constexpr std::string_view assertions = "on";
#endif
#if defined(__SANITIZE_ADDRESS__)
    constexpr std::string_view sanitizer = "on";
#else
    constexpr std::string_view sanitizer = "off";
#endif
    std::println("compiler: GCC {}; optimised: {}; assertions: {}; AddressSanitizer: {}", __VERSION__, optimised,
                 assertions, sanitizer);
}

}  // namespace benchmarks
