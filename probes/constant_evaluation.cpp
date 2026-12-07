// Probe: what the library does during constant evaluation besides reflection: containers and
// strings with transient allocation, polymorphic objects on the constexpr heap, an intrusive
// reference count with different run-time and compile-time paths (P1938 `if consteval`), a cast
// back from void* (P2738R1), std::expected and std::optional, algorithms, source locations, and
// exceptions that are thrown and caught inside one evaluation (P3068R5).
#include <algorithm>
#include <expected>
#include <memory>
#include <optional>
#include <source_location>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace probe {

// transient containers
constexpr int containers() {
    std::vector<std::pair<int, std::string>> entries{{3, "c"}, {1, "a"}, {2, "b"}};
    std::ranges::sort(entries);
    std::vector<std::vector<int>> nested(3);
    nested[1].push_back(static_cast<int>(entries.front().second.size()));
    std::vector<bool> flags(10, false);
    flags[7] = true;
    return entries[0].first + nested[1][0] + (flags[7] ? 10 : 0);
}
static_assert(containers() == 12);

// polymorphic objects that are created and destroyed within the evaluation
struct Shape {
    constexpr virtual ~Shape() = default;
    constexpr virtual int corners() const = 0;
};
struct Triangle : Shape {
    constexpr int corners() const override { return 3; }
};
struct Square : Shape {
    constexpr int corners() const override { return 4; }
};
constexpr int polymorphism() {
    std::vector<std::unique_ptr<Shape>> shapes;
    shapes.push_back(std::make_unique<Triangle>());
    shapes.push_back(std::make_unique<Square>());
    int corners = 0;
    for (const auto& s : shapes) {
        corners += s->corners();
    }
    const Shape* base = shapes[1].get();
    return corners + static_cast<const Square*>(base)->corners();
}
static_assert(polymorphism() == 11);

// a reference count that is atomic at run time and plain during constant evaluation
struct Counted {
    mutable int references = 0;
    constexpr void retain() const {
        if consteval {
            ++references;
        } else {
            __atomic_fetch_add(&references, 1, __ATOMIC_RELAXED);
        }
    }
    constexpr bool release() const {
        if consteval {
            return --references == 0;
        } else {
            return __atomic_sub_fetch(&references, 1, __ATOMIC_ACQ_REL) == 0;
        }
    }
};
constexpr bool counting() {
    auto* object = new Counted;
    object->retain();
    object->retain();
    bool first = object->release();
    bool second = object->release();
    delete object;
    return !first && second;
}
static_assert(counting());

// a typed pointer survives a round trip through void*
constexpr int erased() {
    int value = 5;
    void* p = &value;
    return *static_cast<int*>(p);
}
static_assert(erased() == 5);

// std::expected and std::optional
constexpr std::expected<int, std::string> parse(char c) {
    if (c < '0' || c > '9') {
        return std::unexpected(std::string("not a digit"));
    }
    return c - '0';
}
static_assert(parse('7').value() == 7);
static_assert(parse('x').error() == "not a digit");
static_assert(std::optional<int>(parse('4').value()).value_or(0) == 4);

// source locations
constexpr unsigned line_of(std::source_location where = std::source_location::current()) { return where.line(); }
static_assert(line_of() == __LINE__);

// exceptions inside one constant evaluation
constexpr int guarded(int divisor) {
    try {
        if (divisor == 0) {
            throw std::invalid_argument("zero");
        }
        return 100 / divisor;
    } catch (const std::invalid_argument&) {
        return -1;
    }
}
static_assert(guarded(4) == 25 && guarded(0) == -1);

}  // namespace probe

int main() {
    // the same functions at run time
    return probe::containers() == 12 && probe::polymorphism() == 11 && probe::counting() && probe::guarded(0) == -1
               ? 0
               : 1;
}
