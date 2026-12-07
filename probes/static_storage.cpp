// Probe: P3491R3, define_static_string and define_static_array: results of constant evaluation that
// outlive it. The element type of a static array must be structural, which std::string_view is not;
// pointers into static strings are.
#include <meta>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#if !defined(__cpp_lib_define_static) || __cpp_lib_define_static < 202506L
#error "the library does not announce P3491 define_static_string and define_static_array"
#endif

namespace probe {

consteval std::string_view shout(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }
    out += '!';
    // the string is computed in a std::string, which cannot leave constant evaluation by itself
    return std::string_view(std::define_static_string(out), out.size());
}
inline constexpr std::string_view loud = shout("plan");
static_assert(loud == "PLAN!");

consteval std::span<const int> squares(int n) {
    std::vector<int> out;
    for (int i = 0; i < n; ++i) {
        out.push_back(i * i);
    }
    return std::define_static_array(out);
}
inline constexpr std::span<const int> table = squares(5);
static_assert(table.size() == 5 && table[4] == 16);

struct Step {
    int key;
    const char* name;
};
consteval std::span<const Step> steps() {
    std::vector<Step> out;
    out.push_back({1, std::define_static_string(std::string("config"))});
    out.push_back({2, std::define_static_string(std::string("server"))});
    return std::define_static_array(out);
}
inline constexpr std::span<const Step> plan = steps();
static_assert(plan.size() == 2 && std::string_view(plan[1].name) == "server");

// two evaluations with one content give one object
static_assert(std::define_static_string(std::string("same")) == std::define_static_string(std::string("same")));

}  // namespace probe

int main() {
    // the results are ordinary static data at run time
    return probe::loud.size() == 5 && probe::table[3] == 9 && probe::plan[0].key == 1 ? 0 : 1;
}
