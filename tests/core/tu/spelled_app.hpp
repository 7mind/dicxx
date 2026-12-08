// What the two units of the spelling test share. Each of them includes spelling.hpp and mentions
// the cache in its own way before it includes this file.
#pragma once

#include <cstdint>
#include <string>

#include "core/tu/spelling.hpp"
#include "dicxx/dicxx.hpp"

namespace spelled {

using UserCache = Cache<User>;

struct Reader {
    explicit Reader(const UserCache& cache) : size(cache.size) {}
    int size;
};

constexpr dicxx::Module app() {
    return dicxx::module(dicxx::make<UserCache>().from([] { return UserCache{}; }), dicxx::make<Reader>());
}

// What a unit says about the cache, each in its own code.
struct Said {
    std::string name;
    std::uint64_t hash;
    std::uint64_t key_hash;
};

}  // namespace spelled

// defined in spelling_short.cpp, which leaves the default out
namespace spelled_short {
spelled::Said said();
dicxx::Locator produce();
bool finds(const dicxx::Locator& locator);
// a plan that the compiler made: where the library has plan_static
#if DICXX_DEFINE_STATIC
const dicxx::StaticPlan& static_plan();
std::string thaws(const dicxx::StaticPlan& plan);
#endif
}  // namespace spelled_short

// defined in spelling_long.cpp, which writes the default out
namespace spelled_long {
spelled::Said said();
dicxx::Locator produce();
bool finds(const dicxx::Locator& locator);
// a plan that the compiler made: where the library has plan_static
#if DICXX_DEFINE_STATIC
const dicxx::StaticPlan& static_plan();
std::string thaws(const dicxx::StaticPlan& plan);
#endif
}  // namespace spelled_long
