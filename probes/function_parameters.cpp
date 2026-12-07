// Probe: P3096R12, function parameter reflection. Arity, parameter types and names, return types,
// for free functions, for the call operator of a closure type and for a function given as a
// pointer; parameter types are spliced into a pack to generate a typed call.
#include <meta>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace probe {

struct Logger {
    int lines = 0;
};

double weigh(int count, const std::string& unit, Logger& log) {
    ++log.lines;
    return count * (unit == "kg" ? 1.0 : 0.001);
}

consteval std::size_t arity(std::meta::info function) { return std::meta::parameters_of(function).size(); }

static_assert(arity(^^weigh) == 3);
static_assert(std::meta::return_type_of(^^weigh) == ^^double);

consteval std::meta::info parameter_type(std::meta::info function, std::size_t index) {
    return std::meta::type_of(std::meta::parameters_of(function)[index]);
}
static_assert(parameter_type(^^weigh, 0) == ^^int);
static_assert(parameter_type(^^weigh, 1) == ^^const std::string&);
static_assert(parameter_type(^^weigh, 2) == ^^Logger&);

consteval std::string_view parameter_name(std::meta::info function, std::size_t index) {
    auto p = std::meta::parameters_of(function)[index];
    return std::meta::has_identifier(p) ? std::meta::identifier_of(p) : std::string_view{};
}
static_assert(parameter_name(^^weigh, 1) == "unit");

// the call operator of a closure type
consteval std::meta::info call_operator_of(std::meta::info closure) {
    for (auto m : std::meta::members_of(closure, std::meta::access_context::unchecked())) {
        if (std::meta::is_function(m) && std::meta::is_operator_function(m) &&
            std::meta::operator_of(m) == std::meta::operators::op_parentheses) {
            return m;
        }
    }
    return std::meta::info{};
}

inline constexpr auto closure = [offset = 1](int a, long b) { return a + b + offset; };
static_assert(arity(call_operator_of(^^decltype(closure))) == 2);
static_assert(parameter_type(call_operator_of(^^decltype(closure)), 1) == ^^long);
static_assert(std::meta::return_type_of(call_operator_of(^^decltype(closure))) == ^^long);

// a function known only as a constant pointer leads back to its declaration
template <auto Function> consteval std::size_t arity_of_pointer() {
    return std::meta::parameters_of(std::meta::reflect_function(*Function)).size();
}
static_assert(arity_of_pointer<&weigh>() == 3);

// typed invocation: the parameter types are spliced into a pack, arguments arrive erased
template <std::meta::info Function>
inline constexpr auto parameters = std::define_static_array(std::meta::parameters_of(Function));

template <class P> decltype(auto) pass(void* erased) {
    using Object = std::remove_cvref_t<P>;
    if constexpr (std::is_lvalue_reference_v<P>) {
        return static_cast<P>(*static_cast<Object*>(erased));
    } else {
        return P(*static_cast<Object*>(erased));
    }
}

template <std::meta::info Function, class Indices> struct Invoker;
template <std::meta::info Function, std::size_t... I> struct Invoker<Function, std::index_sequence<I...>> {
    static decltype(auto) call(void** arguments) {
        return [:Function:](pass<typename[:std::meta::type_of(parameters<Function>[I]):]>(arguments[I])...);
    }
};

template <std::meta::info Function> decltype(auto) invoke(void** arguments) {
    return Invoker<Function, std::make_index_sequence<parameters<Function>.size()>>::call(arguments);
}

}  // namespace probe

int main() {
    int count = 5;
    std::string unit = "kg";
    probe::Logger log;
    void* arguments[] = {&count, &unit, &log};
    double weight = probe::invoke<^^probe::weigh>(arguments);
    return weight == 5.0 && log.lines == 1 ? 0 : 1;
}
