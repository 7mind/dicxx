// Probe: P2996R13, reflection for C++26. The reflection operator, splicers, and the metafunctions
// that name, classify and enumerate entities.
#include <meta>
#include <string_view>
#include <type_traits>

#if !defined(__cpp_impl_reflection) || __cpp_impl_reflection < 202506L
#error "the compiler does not announce P2996 reflection (is -freflection given?)"
#endif

namespace probe {

struct Engine {
    int power;
    double mass;
    void start() {}
};

enum class Fuel { petrol, diesel, electric };

constexpr int twice(int x) { return 2 * x; }

// a type is spliced back from its reflection
using Spliced = [:^^Engine:];
static_assert(std::is_same_v<Spliced, Engine>);

// an expression is spliced from the reflection of a function
static_assert([:^^twice:](21) == 42);

// names
static_assert(std::meta::identifier_of(^^Engine) == "Engine");
static_assert(std::meta::identifier_of(^^twice) == "twice");
static_assert(!std::meta::display_string_of(^^Engine).empty());

// classification
static_assert(std::meta::is_type(^^Engine) && std::meta::is_class_type(^^Engine));
static_assert(std::meta::is_function(^^twice));
static_assert(std::meta::is_enum_type(^^Fuel));

// enumeration of data members and of enumerators
consteval std::size_t data_members(std::meta::info type) {
    return std::meta::nonstatic_data_members_of(type, std::meta::access_context::unchecked()).size();
}
static_assert(data_members(^^Engine) == 2);

consteval bool second_member_is_mass() {
    auto members = std::meta::nonstatic_data_members_of(^^Engine, std::meta::access_context::unchecked());
    return std::meta::identifier_of(members[1]) == "mass" && std::meta::type_of(members[1]) == ^^double;
}
static_assert(second_member_is_mass());

consteval std::string_view enumerator_name(std::meta::info type, std::size_t index) {
    return std::meta::identifier_of(std::meta::enumerators_of(type)[index]);
}
static_assert(enumerator_name(^^Fuel, 2) == "electric");
static_assert(std::meta::extract<Fuel>(std::meta::enumerators_of(^^Fuel)[1]) == Fuel::diesel);

// a member is accessed through a splice of its reflection
consteval std::meta::info member_named(std::meta::info type, std::string_view name) {
    for (auto m : std::meta::nonstatic_data_members_of(type, std::meta::access_context::unchecked())) {
        if (std::meta::identifier_of(m) == name) {
            return m;
        }
    }
    return std::meta::info{};
}

// a template is instantiated from reflections of its arguments
template <class A, class B> struct Pair {};
static_assert(std::meta::substitute(^^Pair, {^^int, ^^Engine}) == ^^Pair<int, Engine>);

}  // namespace probe

int main() {
    probe::Engine e{90, 1.5};
    return e.[:probe::member_named(^^probe::Engine, "power"):] == 90 ? 0 : 1;
}
