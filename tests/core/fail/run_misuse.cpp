// Functions that Injector::run refuses at compile time.
#include "dicxx/dicxx.hpp"

namespace misuse {

struct Counter {
    int value = 0;
};

inline dicxx::Module counted() { return dicxx::module(dicxx::make<Counter>().from_value(Counter{1})); }

#if defined(MISUSE_RUN_RETURNS_A_REFERENCE)
// a reference would refer to a component that is gone when the run ends
inline int escaped() {
    auto ran = dicxx::Injector().run(counted(), dicxx::Activation{}, [](Counter& counter) -> Counter& { return counter; });
    return ran.has_value() ? 1 : 0;
}
#elif defined(MISUSE_NONE)
inline int copied() {
    auto ran = dicxx::Injector().run(counted(), dicxx::Activation{}, [](Counter& counter) { return counter; });
    return ran.has_value() ? ran->value : 0;
}
#else
#error "define the case to compile"
#endif

}  // namespace misuse

int main() { return 0; }
