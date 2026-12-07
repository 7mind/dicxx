// Probe: a const local variable of an aggregate type that holds a short std::string, during
// constant evaluation. GCC 16.2 refuses it with "modifying a const object" (GCC 13.3 does too);
// without the const, or with the value returned from a function, the same code is accepted. The
// library and its documents therefore never name such an aggregate as a const local in a constexpr
// function. The build compiles this file both ways and checks both answers.
#include <cstddef>
#include <string>

namespace probe {

struct Named {
    std::string id;
    bool flag = false;
};

constexpr std::size_t size_of_the_name() {
#ifdef PROBE_WITHOUT_CONST
    Named named{.id = "x", .flag = true};
#else
    const Named named{.id = "x", .flag = true};
#endif
    return named.id.size();
}
static_assert(size_of_the_name() == 1);

}  // namespace probe

int main() { return 0; }
