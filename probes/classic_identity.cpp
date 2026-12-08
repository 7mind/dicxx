// Probe: the identity and the name of a type without static reflection.
//
// Identity: one static object per type, or one function template specialisation per type, whose
// address stands for the type. Whether two such addresses compare during constant evaluation
// depends on the compiler: Clang 23 accepts it under every set of flags that was tried, GCC 16
// accepts it unless it must not assume that an address is not null, which -fsanitize=undefined
// implies (probes/static_addresses.cpp shows the same with reflection). The program prints the
// answer, and the build checks it against the compiler and the flags.
//
// Name: __PRETTY_FUNCTION__ of a function template spells its template argument. The compilers
// spell differently; the program prints a few names and the build checks the spelling. GCC 16
// leaves out the namespace of the function itself where it qualifies a name ("Server" for
// probe::Server in a function of the namespace probe), which is why the function that is asked
// has a namespace to itself.
#include <cstdio>
#include <string_view>

namespace probe::signatures {

// the signature of this function spells T; where, the signature for a known type tells
template <class T> constexpr const char* signature() noexcept { return __PRETTY_FUNCTION__; }

}  // namespace probe::signatures

namespace probe {

// the same question from a function that shares its namespace with the types it is asked about
template <class T> constexpr const char* signature_among_types() noexcept { return __PRETTY_FUNCTION__; }

using signatures::signature;

template <class T> struct Anchor {
    static constexpr char object = 0;
};
template <class T> constexpr void marker() noexcept {}

template <bool> struct Constant {};

template <class A, class B>
concept objects_compare = requires { typename Constant<(&Anchor<A>::object != &Anchor<B>::object)>; };
template <class A, class B>
concept functions_compare = requires { typename Constant<(&marker<A> != &marker<B>)>; };

constexpr std::size_t length(const char* text) noexcept {
    std::size_t size = 0;
    while (text[size] != '\0') {
        ++size;
    }
    return size;
}

// Frame says where a signature spells the template argument: the name starts where "int" starts
// in the signature for int, and ends as many characters before the end as "int" does there.
struct Frame {
    std::size_t before;
    std::size_t after;
};
constexpr Frame frame_of(const char* signature_for_int) noexcept {
    std::size_t at = length(signature_for_int);
    while (!(signature_for_int[at] == 'i' && signature_for_int[at + 1] == 'n' && signature_for_int[at + 2] == 't')) {
        --at;
    }
    return Frame{at, length(signature_for_int) - at - 3};
}
constexpr std::string_view framed(const char* text, Frame frame) noexcept {
    return std::string_view(text + frame.before, length(text) - frame.before - frame.after);
}

template <class T> constexpr std::string_view name() noexcept { return framed(signature<T>(), frame_of(signature<int>())); }
template <class T> constexpr std::string_view name_among_types() noexcept {
    return framed(signature_among_types<T>(), frame_of(signature_among_types<int>()));
}

struct Server {};
template <class A, class B> struct Pair {};
namespace {
struct Hidden {};
}  // namespace
inline constexpr auto closure = [](int x) { return x; };
using Port = int;

// two types that print alike: every use of the template makes a new closure type
template <class T, class Unique = decltype([] {})> struct Strong {};
using First = Strong<int>;
using Second = Strong<int>;

static_assert(name<int>() == "int");
static_assert(name<Port>() == "int");
static_assert(name<Server>() == "probe::Server");
static_assert(name<First>() == name<Second>());

}  // namespace probe

template <class T> static void show(const char* what) {
    const std::string_view name = probe::name<T>();
    std::printf("%s: [%.*s]\n", what, static_cast<int>(name.size()), name.data());
}

// anchor returns the address of the object of a type: the compiler does not see through it that a
// comparison is one of an address with itself
template <class T> static const void* anchor() { return &probe::Anchor<T>::object; }

int main() {
    std::printf("addresses of static objects compare during constant evaluation: %s\n",
                probe::objects_compare<int, long> ? "yes" : "no");
    std::printf("addresses of functions compare during constant evaluation: %s\n",
                probe::functions_compare<int, long> ? "yes" : "no");
    show<const probe::Server&>("reference");
    show<probe::Pair<probe::Pair<int, int>, const probe::Server*>>("template");
    show<probe::Hidden>("unnamed namespace");
    show<int(probe::Server&)>("function");
    show<std::string_view>("string view");
    show<unsigned long>("integer");
    show<decltype(probe::closure)>("closure");
    const std::string_view among = probe::name_among_types<probe::Server>();
    std::printf("asked in the namespace of the type: [%.*s]\n", static_cast<int>(among.size()), among.data());
    // one object per type in a running program, whatever the compiler said above
    const bool same = anchor<int>() == anchor<probe::Port>();
    const bool different = anchor<probe::First>() != anchor<probe::Second>();
    std::printf("at run time: an alias is its type: %s; types that print alike differ: %s\n", same ? "yes" : "no",
                different ? "yes" : "no");
    return same && different ? 0 : 1;
}
