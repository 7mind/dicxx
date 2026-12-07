// Probe: P1306R5, expansion statements, over a static array of reflections, over a pack and over a
// tuple-like value. Every iteration is instantiated with its own constant.
#include <array>
#include <meta>
#include <string>
#include <tuple>

#if !defined(__cpp_expansion_statements) || __cpp_expansion_statements < 202506L
#error "the compiler does not announce P1306 expansion statements"
#endif

namespace probe {

struct Reading {
    int celsius = 21;
    long pascal = 101325;
    short percent = 40;
};

inline constexpr auto members =
    std::define_static_array(std::meta::nonstatic_data_members_of(^^Reading, std::meta::access_context::unchecked()));

// every member has another type; the body is instantiated once per member
long total(const Reading& r) {
    long sum = 0;
    template for (constexpr auto member : members) {
        sum += static_cast<long>(r.[:member:]);
    }
    return sum;
}

constexpr int sum_of_sizes() {
    int sum = 0;
    template for (constexpr auto member : members) {
        sum += static_cast<int>(sizeof(typename[:std::meta::type_of(member):]));
    }
    return sum;
}
static_assert(sum_of_sizes() == static_cast<int>(sizeof(int) + sizeof(long) + sizeof(short)));

template <class... Ts> constexpr std::size_t count_integral(const Ts&... values) {
    std::size_t n = 0;
    template for (const auto& v : {values...}) {
        n += std::is_integral_v<std::remove_cvref_t<decltype(v)>> ? 1 : 0;
    }
    return n;
}
static_assert(count_integral(1, 2L, short{3}) == 3);

constexpr int tuple_total() {
    int sum = 0;
    template for (auto element : std::tuple{1, 2L, short{3}}) {
        sum += static_cast<int>(element);
    }
    return sum;
}
static_assert(tuple_total() == 6);

}  // namespace probe

int main() { return probe::total(probe::Reading{}) == 21 + 101325 + 40 ? 0 : 1; }
