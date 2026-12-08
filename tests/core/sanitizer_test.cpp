// What AddressSanitizer is told about the memory of a locator. A locator takes the memory of its
// components from large blocks, which the sanitizer would see as one allocation each; the library
// marks the bytes that hold no live component, so that the sanitizer notices a component used
// after its destruction and a write past the end of one.
//
// The checks of the marks exist only in a build with the sanitizer; the scenarios run in every
// build.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <string>
#include <vector>

#include "dicxx/dicxx.hpp"

#if defined(__SANITIZE_ADDRESS__)
#if __has_include(<sanitizer/asan_interface.h>)
#include <sanitizer/asan_interface.h>
#else
// as in dicxx/detail/sanitizer.hpp: an installation with the runtime of the sanitizer and without
// its header (the Clang 23 of nixpkgs). The two questions are declared as the header declares them.
extern "C" {
int __asan_address_is_poisoned(void const volatile* addr);
void* __asan_region_is_poisoned(void* beg, std::size_t size);
}
#endif
#endif

namespace {

using namespace dicxx;

// marked reports whether the sanitizer treats the byte as one that must not be touched. Without
// the sanitizer nothing is marked.
bool marked(const void* byte) {
#if defined(__SANITIZE_ADDRESS__)
    return __asan_address_is_poisoned(byte) != 0;
#else
    static_cast<void>(byte);
    return false;
#endif
}

// whole reports that no byte of the object is marked.
template <class T> bool whole(const T& object) {
#if defined(__SANITIZE_ADDRESS__)
    return __asan_region_is_poisoned(const_cast<void*>(static_cast<const void*>(&object)), sizeof(T)) == nullptr;
#else
    static_cast<void>(object);
    return true;
#endif
}

#if defined(__SANITIZE_ADDRESS__)
constexpr bool sanitized = true;
#else
constexpr bool sanitized = false;
#endif

struct Config {
    std::string name = "a configuration whose text does not fit into the object itself";
};

std::vector<std::string>* journal = nullptr;

// Journal collects what the services of a test read when they were destroyed.
struct Journal {
    Journal() { journal = &lines; }
    ~Journal() { journal = nullptr; }
    Journal(const Journal&) = delete;
    std::vector<std::string> lines;
};

// Service reads its dependency when it is destroyed: that is allowed, because a dependency
// outlives what depends on it.
struct Service {
    explicit Service(const Config& c) : config(&c) {}
    ~Service() { journal->push_back(config->name); }
    Service(const Service&) = delete;
    const Config* config;
};

// Flag has no destructor to run: nothing ends its life before the locator ends.
struct Flag {
    bool on = true;
};

Module app() { return module(make<Config>().from([] { return Config{}; }), make<Service>(), make<Flag>().from_value(Flag{})); }

}  // namespace

TEST(a_live_component_is_not_marked_and_its_neighbourhood_is) {
    Journal destroyed;
    auto locator = Injector().produce(plan(app(), Activation{}, roots<Service, Flag>()).value());
    REQUIRE(locator.has_value());
    const Config& config = locator->get<Config>();
    const Service& service = locator->get<Service>();
    CHECK(whole(config));
    CHECK(whole(service));
    CHECK(whole(locator->get<Flag>()));
    // the byte before a component and the byte after it belong to nothing
    CHECK_EQ(marked(reinterpret_cast<const char*>(&service) - 1), sanitized);
    CHECK_EQ(marked(reinterpret_cast<const char*>(&service) + sizeof(Service)), sanitized);
    CHECK_EQ(marked(reinterpret_cast<const char*>(&config) - 1), sanitized);
}

// The sanitizer tracks memory in units of eight bytes, of which it can mark the end and not the
// beginning. So a component of any size and alignment begins at such a unit: otherwise the bytes
// before it could not stay marked, and a write that runs over the end of its neighbour into it
// would go unnoticed.
TEST(a_component_of_one_byte_is_separated_from_its_neighbours_too) {
    const char* const names[] = {"first", "second", "third"};
    Module flags;
    std::vector<Key> wanted;
    for (const char* name : names) {
        flags = module(flags, make<Flag>().named(name).from_value(Flag{}));
        wanted.push_back(key_of<Flag>(name));
    }
    auto locator = Injector().produce(plan(flags, Activation{}, wanted).value());
    REQUIRE(locator.has_value());
    for (const char* name : names) {
        const Flag& flag = locator->get<Flag>(name);
        CHECK(whole(flag));
        CHECK(flag.on);
        CHECK_EQ(marked(reinterpret_cast<const char*>(&flag) - 1), sanitized);
        CHECK_EQ(marked(reinterpret_cast<const char*>(&flag) + sizeof(Flag)), sanitized);
    }
}

TEST(a_destroyed_component_is_marked) {
    Journal destroyed;
    auto locator = Injector().produce(plan(app(), Activation{}, roots<Service, Flag>()).value());
    REQUIRE(locator.has_value());
    const void* config = &locator->get<Config>();
    const void* service = &locator->get<Service>();
    const Flag* flag = &locator->get<Flag>();
    CHECK(locator->close().empty());
    // the service read its configuration while it was destroyed: the dependency was still whole
    REQUIRE_EQ(destroyed.lines.size(), std::size_t{1});
    CHECK(destroyed.lines[0].starts_with("a configuration"));
    // both are gone now, and the sanitizer knows
    CHECK_EQ(marked(service), sanitized);
    CHECK_EQ(marked(config), sanitized);
    // A component without a destructor is gone as well. Found by review: its bytes were left
    // readable, so a read after close went unnoticed.
    CHECK_EQ(marked(flag), sanitized);
}

TEST(the_handle_of_a_subcontext_stays_readable_after_close) {
    const Module with_subcontext = module(make_subcontext<Flag>(module(make<Flag>().from_value(Flag{}))));
    auto locator = Injector().produce(plan(with_subcontext, Activation{}, roots<Subcontext<Flag>>()).value());
    REQUIRE(locator.has_value());
    Subcontext<Flag>& flags = locator->get<Subcontext<Flag>>();
    CHECK(locator->close().empty());
    // a run through a handle that was kept is refused, which takes reading the handle
    CHECK(!marked(&flags));
    CHECK(!flags.run([](Flag&) {}).has_value());
}

TEST(a_failed_provisioning_destroys_in_reverse_order) {
    Journal destroyed;
    const void* seen = nullptr;
    struct Failing {
        Failing(const Service&, const void*& out, const Config& config) {
            out = &config;
            throw std::runtime_error("no");
        }
    };
    const Module failing = module(app(), make<Failing>().from([&seen](const Service& service, const Config& config) {
        return Failing(service, seen, config);
    }));
    auto locator = Injector().produce(plan(failing, Activation{}, roots<Failing>()).value());
    REQUIRE(!locator.has_value());
    REQUIRE(seen != nullptr);
    // The memory of the failed locator is released with it, and what the sanitizer says about
    // freed memory is its own business. The order is observable: the service was destroyed while
    // its configuration was whole.
    REQUIRE_EQ(destroyed.lines.size(), std::size_t{1});
    CHECK(destroyed.lines[0].starts_with("a configuration"));
}
