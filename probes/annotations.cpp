// Probe: P3394R4, annotations for reflection, on constructors, data members, types, enumerators
// and parameters (parameter_annotations.cpp looks at parameters more closely). A text in an
// annotation needs static storage (P3491R3): a pointer to a string literal is not a permitted
// annotation value.
#include <meta>
#include <string>
#include <string_view>

namespace probe {

struct named {
    const char* name;
    consteval explicit named(std::string_view text) : name(std::define_static_string(text)) {}
};

struct inject_t {};
inline constexpr inject_t inject{};

consteval std::string_view name_of(std::meta::info entity) {
    for (auto a : std::meta::annotations_of_with_type(entity, ^^named)) {
        return std::meta::extract<named>(a).name;
    }
    return {};
}

consteval bool marked(std::meta::info entity) {
    return !std::meta::annotations_of_with_type(entity, ^^inject_t).empty();
}

// function parameters
int connect([[=named("primary")]] const std::string& url, int retries);
static_assert(name_of(std::meta::parameters_of(^^connect)[0]) == "primary");
static_assert(name_of(std::meta::parameters_of(^^connect)[1]).empty());
static_assert(std::meta::annotations_of(std::meta::parameters_of(^^connect)[1]).empty());

// constructors and their parameters
struct Pool {
    explicit Pool(int size);
    [[=inject]] Pool(int size, [[=named("replica")]] const std::string& url);
};
consteval std::meta::info marked_constructor(std::meta::info type) {
    for (auto m : std::meta::members_of(type, std::meta::access_context::unchecked())) {
        if (std::meta::is_constructor(m) && marked(m)) {
            return m;
        }
    }
    return std::meta::info{};
}
static_assert(std::meta::parameters_of(marked_constructor(^^Pool)).size() == 2);
static_assert(name_of(std::meta::parameters_of(marked_constructor(^^Pool))[1]) == "replica");

// data members
struct Settings {
    [[=named("listen")]] std::string address;
    int workers;
};
static_assert(name_of(std::meta::nonstatic_data_members_of(^^Settings, std::meta::access_context::unchecked())[0]) ==
              "listen");

// types and enumerators; the annotation of an enumerator follows its name
enum class [[=named("repo")]] Repository { prod [[=named("production")]], dummy };
static_assert(name_of(^^Repository) == "repo");
static_assert(name_of(std::meta::enumerators_of(^^Repository)[0]) == "production");
static_assert(name_of(std::meta::enumerators_of(^^Repository)[1]).empty());

// the parameters of a closure's call operator
inline constexpr auto closure = []([[=named("lhs")]] int a, int b) { return a + b; };
consteval std::meta::info call_operator_of(std::meta::info closure_type) {
    for (auto m : std::meta::members_of(closure_type, std::meta::access_context::unchecked())) {
        if (std::meta::is_function(m) && std::meta::is_operator_function(m) &&
            std::meta::operator_of(m) == std::meta::operators::op_parentheses) {
            return m;
        }
    }
    return std::meta::info{};
}
static_assert(name_of(std::meta::parameters_of(call_operator_of(^^decltype(closure)))[0]) == "lhs");

}  // namespace probe

int main() { return 0; }
