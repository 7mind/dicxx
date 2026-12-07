// Probe: annotations (P3394R4) on parameters, read through the parameters of a declaration
// (P3096R12). They are what makes a named dependency a property of the declaration:
//
//     Replication(Database& primary, [[=named("replica")]] Database& replica);
//
// The probe covers the parameters of a free function, of a constructor, of a member function, of
// the call operator of a closure, and of a function template's instantiation; an annotation with
// a value of its own type; several annotations on one parameter; and a redeclaration, which keeps
// the annotations of the first declaration.
#include <meta>
#include <string_view>

namespace probe {

struct named {
    const char* name;
    consteval explicit named(std::string_view text) : name(std::define_static_string(text)) {}
};
struct optional_t {};
inline constexpr optional_t optional{};

consteval std::string_view name_of(std::meta::info parameter) {
    for (std::meta::info annotation : std::meta::annotations_of_with_type(parameter, ^^named)) {
        return std::meta::extract<named>(annotation).name;
    }
    return {};
}
consteval bool is_optional(std::meta::info parameter) {
    return !std::meta::annotations_of_with_type(parameter, ^^optional_t).empty();
}
consteval std::meta::info parameter(std::meta::info function, std::size_t index) {
    return std::meta::parameters_of(function)[index];
}

// a free function, declared and then defined: the annotations are those of the declaration
int connect([[=named("primary")]] int primary, int plain, [[=named("replica"), =optional]] int replica);
int connect(int primary, int plain, int replica) { return primary + plain + replica; }
static_assert(name_of(parameter(^^connect, 0)) == "primary");
static_assert(name_of(parameter(^^connect, 1)).empty());
static_assert(name_of(parameter(^^connect, 2)) == "replica");
static_assert(is_optional(parameter(^^connect, 2)) && !is_optional(parameter(^^connect, 0)));
static_assert(std::meta::annotations_of(parameter(^^connect, 2)).size() == 2);
// the annotation does not change the type of the parameter or of the function
static_assert(std::meta::type_of(parameter(^^connect, 0)) == ^^int);
static_assert(std::meta::type_of(^^connect) == ^^int(int, int, int));

// a constructor and a member function
struct Pool {
    Pool(int size, [[=named("replica")]] int replica);
    int lease([[=named("tenant")]] int tenant) const;
};
consteval std::meta::info constructor_of(std::meta::info type) {
    for (std::meta::info member : std::meta::members_of(type, std::meta::access_context::unchecked())) {
        if (std::meta::is_constructor(member) && !std::meta::is_copy_constructor(member) &&
            !std::meta::is_move_constructor(member)) {
            return member;
        }
    }
    return std::meta::info{};
}
static_assert(name_of(parameter(constructor_of(^^Pool), 0)).empty());
static_assert(name_of(parameter(constructor_of(^^Pool), 1)) == "replica");
static_assert(name_of(parameter(^^Pool::lease, 0)) == "tenant");

// the call operator of a closure
inline constexpr auto closure = []([[=named("lhs")]] int a, int b) { return a + b; };
consteval std::meta::info call_operator_of(std::meta::info closure_type) {
    for (std::meta::info member : std::meta::members_of(closure_type, std::meta::access_context::unchecked())) {
        if (std::meta::is_function(member) && std::meta::is_operator_function(member) &&
            std::meta::operator_of(member) == std::meta::operators::op_parentheses) {
            return member;
        }
    }
    return std::meta::info{};
}
static_assert(name_of(parameter(call_operator_of(^^decltype(closure)), 0)) == "lhs");
static_assert(name_of(parameter(call_operator_of(^^decltype(closure)), 1)).empty());

// an instantiation of a function template
template <class T> T scaled([[=named("factor")]] T factor, T value) { return factor * value; }
static_assert(name_of(parameter(^^scaled<int>, 0)) == "factor");
static_assert(name_of(parameter(^^scaled<long>, 1)).empty());

}  // namespace probe

int main() { return probe::connect(0, 0, 0) + probe::closure(0, 0) + probe::scaled(0, 0); }
