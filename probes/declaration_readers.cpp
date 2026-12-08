// Probe: what the frontend without static reflection reads from an aggregate and from an
// enumeration, with facilities that Clang 23 and GCC 16 both have.
//
// The data members of an aggregate: a structured binding that introduces a pack (P1061) has one
// name per member, and decltype of a name is the declared type of the member.
//
// The enumerators of an enumeration: __PRETTY_FUNCTION__ of a function template spells its
// template argument. For the value of an enumerator both compilers write the enumerator, and for
// a value that is none a cast; of two enumerators with one value they write the first.
#include <cstddef>
#include <cstdio>
#include <string_view>
#include <type_traits>

namespace probe {

template <class... Ts> struct List {
    static constexpr std::size_t size = sizeof...(Ts);
};

template <class T> constexpr auto members_of(T& object) noexcept {
    auto& [... members] = object;
    return List<decltype(members)...>{};
}
template <class T> using Members = decltype(members_of(std::declval<T&>()));

struct Log {};
struct Wiring {
    Log& log;
    const Log* other;
    int number;
};

static_assert(std::is_same_v<Members<Wiring>, List<Log&, const Log*, int>>);

template <auto Value> constexpr const char* signature() noexcept { return __PRETTY_FUNCTION__; }

constexpr std::size_t length(const char* text) noexcept {
    std::size_t size = 0;
    while (text[size] != '\0') {
        ++size;
    }
    return size;
}

// printed is what a signature spells for its template argument: found by where "true" stands in
// the signature for true.
template <auto Value> constexpr std::string_view printed() noexcept {
    const char* for_true = signature<true>();
    std::size_t before = length(for_true);
    while (!(for_true[before] == 't' && for_true[before + 1] == 'r' && for_true[before + 2] == 'u' && for_true[before + 3] == 'e')) {
        --before;
    }
    const std::size_t after = length(for_true) - before - 4;
    const char* text = signature<Value>();
    return std::string_view(text + before, length(text) - before - after);
}

enum class Mode { test, prod, again = prod };

}  // namespace probe

int main() {
    using namespace probe;
    std::printf("members of an aggregate: %zu\n", Members<Wiring>::size);
    const std::string_view enumerator = printed<Mode::prod>();
    const std::string_view none = printed<static_cast<Mode>(7)>();
    const std::string_view twice = printed<Mode::again>();
    std::printf("an enumerator: [%.*s]\n", static_cast<int>(enumerator.size()), enumerator.data());
    std::printf("a value that is none: [%.*s]\n", static_cast<int>(none.size()), none.data());
    std::printf("the second enumerator of a value: [%.*s]\n", static_cast<int>(twice.size()), twice.data());
    return 0;
}
