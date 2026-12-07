// Factories that the library refuses at compile time. Each case is compiled on its own, with its
// macro defined, and the build checks the text of the diagnostic.
#include <functional>
#include <string>

#include "dicxx/dicxx.hpp"
#include "dicxx/factory.hpp"

namespace misuse {

struct Logger {};
struct Range {
    int lo;
    int hi;
};
inline Range make_range(int lo, const Logger&, int hi) { return Range{lo, hi}; }

// a constructor that would take a component by rvalue reference, and one that takes a void*
struct Session {
    Session(Logger&& logger, int id) : id(id) { static_cast<void>(logger); }
    int id;
};
struct Raw {
    Raw(void* anything, int id) : anything(anything), id(id) {}
    void* anything;
    int id;
};
// what the caller supplies may be an rvalue reference
struct Parcel {
    Parcel(const Logger&, std::string&& text) : text(std::move(text)) {}
    std::string text;
};
inline std::string describe(int a, int b) { return std::to_string(a + b); }

#if defined(MISUSE_REPEATED_IN_FACTORY)
auto f = dicxx::factory<Range(int, int)>(&make_range);
#elif defined(MISUSE_REPEATED_IN_CONSTRUCTOR)
auto f = dicxx::factory<std::string(int)>(&describe);
#elif defined(MISUSE_ABSENT_IN_CONSTRUCTOR)
auto f = dicxx::factory<Range(double)>(&make_range);
#elif defined(MISUSE_WRONG_NUMBER_OF_POSITIONS)
auto f = dicxx::factory<Range(int, int)>(&make_range, dicxx::assisted_at<0>);
#elif defined(MISUSE_POSITION_OUT_OF_RANGE)
auto f = dicxx::factory<Range(int, int)>(&make_range, dicxx::assisted_at<0, 7>);
#elif defined(MISUSE_POSITION_TWICE)
auto f = dicxx::factory<Range(int, int)>(&make_range, dicxx::assisted_at<0, 0>);
#elif defined(MISUSE_NOT_CALLABLE)
auto f = dicxx::factory<int()>(5);
#elif defined(MISUSE_COMPONENT_BY_RVALUE)
auto f = dicxx::factory_of<Session(int), Session>();
#elif defined(MISUSE_COMPONENT_THAT_IS_NONE)
auto f = dicxx::factory_of<Raw(int), Raw>();
#elif defined(MISUSE_NONE)
auto f = dicxx::factory<Range(int, int)>(&make_range, dicxx::assisted_at<0, 2>);
auto parcels = dicxx::factory_of<Parcel(std::string&&), Parcel>();
#else
#error "define the case to compile"
#endif

}  // namespace misuse

int main() { return 0; }
