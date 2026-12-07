// Probe: whether the addresses of static objects can be compared during constant evaluation.
//
// GCC does not accept such a comparison as a constant expression when it must not assume that an
// address is not null (-fno-delete-null-pointer-checks, which -fsanitize=undefined implies), for
// objects that the linker merges: inline variables, instances of variable templates, the results
// of std::define_static_string, and the objects behind typeid. A comparison with nullptr is
// refused too. Comparing what the objects contain always works, and so does letting the language
// tell two types apart by throwing and catching; the library does both during constant
// evaluation. The program prints which of the address comparisons the compiler accepts; the build
// checks the answer against the flags it was built with.
#include <cstdio>
#include <meta>
#include <string>
#include <string_view>

namespace probe {

struct Descriptor {
    const char* name;
    std::size_t size;
};

template <class T>
inline constexpr Descriptor descriptor{std::define_static_string(std::meta::display_string_of(^^T)),
                                       std::meta::display_string_of(^^T).size()};

template <bool> struct Constant {};

template <class A, class B>
concept addresses_compare = requires { typename Constant<(&descriptor<A> != &descriptor<B>)>; };

template <class A>
concept address_is_not_null = requires { typename Constant<(&descriptor<A> != nullptr)>; };

// the contents are compared in both modes
constexpr std::string_view name_of(const Descriptor* d) { return std::string_view(d->name, d->size); }
static_assert(name_of(&descriptor<int>) != name_of(&descriptor<long>));
static_assert(name_of(&descriptor<int>) == name_of(&descriptor<int>));
static_assert(name_of(&descriptor<int>) == "int");

// A text in static storage becomes a std::string through a range of iterators. The constructors of
// std::string from a pointer compare the pointer with nullptr, and so does appending when the
// string has to grow.
constexpr std::string copy_of(const Descriptor* d) {
    std::string_view name = name_of(d);
    std::string out(name.begin(), name.end());
    out += std::string(name.begin(), name.end());
    return out;
}
static_assert(copy_of(&descriptor<int>) == "intint");

// What tells two static objects apart exactly in both modes, without comparing their addresses or
// anything they contain: each holds a function that throws a tag of its type and a function that
// tries to catch its own tag (exceptions during constant evaluation, P3068). The functions are
// called through the pointers; the pointers are never compared.
template <class T> struct Tag {};
template <class T> constexpr void announce() { throw Tag<T>{}; }
template <class T> constexpr bool recognise(void (*announced)()) {
    try {
        announced();
    } catch (const Tag<T>&) {
        return true;
    } catch (...) {
    }
    return false;
}
struct Identity {
    void (*announce)();
    bool (*recognise)(void (*)());
};
template <class T> inline constexpr Identity identity{&announce<T>, &recognise<T>};
constexpr bool same(const Identity* a, const Identity* b) { return a->recognise(b->announce); }

// two types that print alike and are declared at one position: every use of the template makes a
// new closure type
template <class T, class Unique = decltype([] {})> struct Strong {};
using First = Strong<int>;
using Second = Strong<int>;
static_assert(same(&identity<int>, &identity<int>));
static_assert(!same(&identity<int>, &identity<long>));
static_assert(same(&identity<First>, &identity<First>));
static_assert(!same(&identity<First>, &identity<Second>));
static_assert(std::meta::display_string_of(std::meta::dealias(^^First)) ==
              std::meta::display_string_of(std::meta::dealias(^^Second)));

}  // namespace probe

int main() {
    std::printf("addresses of static objects compare during constant evaluation: %s\n",
                probe::addresses_compare<int, long> ? "yes" : "no");
    std::printf("the address of a static object is known not to be null during constant evaluation: %s\n",
                probe::address_is_not_null<int> ? "yes" : "no");
    return 0;
}
