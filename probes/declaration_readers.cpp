// Probe: what the frontend without static reflection reads from an aggregate and from an
// enumeration, with facilities that Clang 23 and GCC 16 both have.
//
// The data members of an aggregate: a structured binding that introduces a pack (P1061) has one
// name per member, and decltype of a name is the declared type of the member.
//
// The enumerators of an enumeration: __PRETTY_FUNCTION__ of a function template spells its
// template argument. For the value of an enumerator both compilers write the enumerator, and for
// a value that is none a cast; of two enumerators with one value they write the first.
//
// A scoped enumeration that is a member of a class template has its enumerators instantiated when
// something looks into it. GCC 16 writes the enumerator all the same; Clang 23 writes a cast until
// a name was looked up in the enumeration, any name, and the enumerator after that. A structured
// binding reads the data members of a base class as those of a class that has none of its own.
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

struct Counted {
    int count;
};
struct NoMemberOfItsOwn : Counted {};
static_assert(std::is_same_v<Members<NoMemberOfItsOwn>, List<int>>);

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

template <class T> struct Feature {
    enum class Switch { off, on };
};
// looked_into is false, and asking for it looks a name up in the enumeration
template <class E>
inline constexpr bool looked_into = requires { E::no_enumerator_has_this_name; };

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
    const std::string_view untouched = printed<static_cast<Feature<int>::Switch>(1)>();
    std::printf("an enumerator of a member of a class template: [%.*s]\n", static_cast<int>(untouched.size()), untouched.data());
    static_assert(!looked_into<Feature<char>::Switch>);
    const std::string_view looked_at = printed<static_cast<Feature<char>::Switch>(1)>();
    std::printf("after a name was looked up in the enumeration: [%.*s]\n", static_cast<int>(looked_at.size()), looked_at.data());
    return 0;
}
