// Probe: whether the addresses of static objects can be compared during constant evaluation.
//
// GCC does not accept such a comparison as a constant expression when it must not assume that an
// address is not null (-fno-delete-null-pointer-checks, which -fsanitize=undefined implies), for
// objects that the linker merges: inline variables, instances of variable templates, the results
// of std::define_static_string, and the objects behind typeid. A comparison with nullptr is
// refused too. Comparing what the objects contain always works, so that is what the library does
// during constant evaluation. The program prints which of the two the compiler accepts; the build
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

}  // namespace probe

int main() {
    std::printf("addresses of static objects compare during constant evaluation: %s\n",
                probe::addresses_compare<int, long> ? "yes" : "no");
    std::printf("the address of a static object is known not to be null during constant evaluation: %s\n",
                probe::address_is_not_null<int> ? "yes" : "no");
    return 0;
}
