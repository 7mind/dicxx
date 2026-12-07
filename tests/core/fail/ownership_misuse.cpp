// Misuse of ownership that the library refuses at compile time. Each case is compiled on its own,
// with its macro defined, and the build checks the text of the diagnostic. What a functoid alone
// refuses (a parameter taken by rvalue reference, a copy of what cannot be copied, a reference to
// a const object as a result) is in tests/functoid/fail/misuse.cpp.
#include "dicxx/dicxx.hpp"

namespace misuse {

struct Engine {
    virtual ~Engine() = default;
    virtual int power() const = 0;
};

struct Diesel : Engine {
    int power() const override { return 1; }
};

struct Wheel {
    int size = 0;
};

struct Handle {
    int descriptor = 0;
};

// neither copied nor moved
struct Pinned {
    Pinned() = default;
    Pinned(const Pinned&) = delete;
    Pinned& operator=(const Pinned&) = delete;
    int value = 0;
};

// a release function that can only be moved
struct ReleaseOnce {
    ReleaseOnce() = default;
    ReleaseOnce(ReleaseOnce&&) = default;
    ReleaseOnce(const ReleaseOnce&) = delete;
    void operator()(Handle&) const {}
};

#if defined(MISUSE_UNRELATED_RESULT)
auto m = dicxx::module(dicxx::make<Engine>().from([] { return Wheel{}; }));
#elif defined(MISUSE_UNRELATED_ELEMENT)
auto m = dicxx::module(dicxx::many<Engine>().add([] { return Wheel{}; }));
#elif defined(MISUSE_UNRELATED_REPLACEMENT)
auto m = dicxx::module(dicxx::modify<Engine>().by([](Engine&) { return Wheel{}; }));
#elif defined(MISUSE_UNRELATED_ALIAS)
auto m = dicxx::module(dicxx::make<Diesel>().from<Diesel>().aliased<Wheel>());
#elif defined(MISUSE_RELEASE_OF_ANOTHER_TYPE)
auto m = dicxx::module(dicxx::make<Handle>().from_resource([] { return Handle{3}; }, [](Wheel&) {}));
#elif defined(MISUSE_RUN_RETURNS_A_REFERENCE)
auto ran = dicxx::Injector().run(dicxx::module(dicxx::make<Wheel>().from_value(Wheel{})), dicxx::Activation{},
                                 [](Wheel& wheel) -> Wheel& { return wheel; });
#elif defined(MISUSE_FALLIBLE_VALUE_THAT_CANNOT_BE_MOVED)
auto m = dicxx::module(dicxx::make<Pinned>().from([]() -> std::expected<Pinned, std::string> { return std::expected<Pinned, std::string>(std::in_place); }));
#elif defined(MISUSE_RESOURCE_VALUE_THAT_CANNOT_BE_MOVED)
auto m = dicxx::module(dicxx::make<Pinned>().from_resource([] { return Pinned(); }, [](Pinned&) {}));
#elif defined(MISUSE_RELEASE_THAT_CANNOT_BE_COPIED)
auto m = dicxx::module(dicxx::make<Handle>().from_resource([] { return Handle{3}; }, ReleaseOnce()));
#elif defined(MISUSE_NONE)
// a value that cannot be moved is a component all the same: constructed in place, alone or in a
// Resource that its own function returns
auto pinned = dicxx::module(
    dicxx::make<Pinned>().from([] { return Pinned(); }),
    dicxx::make<Pinned>().named("released").from([] { return dicxx::Resource<Pinned>{Pinned(), [](Pinned&) {}}; }));
auto m = dicxx::module(
    dicxx::make<Engine>().from([] { return Diesel{}; }),
    dicxx::many<Engine>().add([] { return Diesel{}; }),
    dicxx::modify<Engine>().by([](Engine&) { return Diesel{}; }),
    dicxx::make<Diesel>().from<Diesel>().aliased<Engine>("alias"),
    dicxx::make<Handle>().from_resource([] { return Handle{3}; }, [](Handle&) {}));
auto ran = dicxx::Injector().run(dicxx::module(dicxx::make<Wheel>().from_value(Wheel{})), dicxx::Activation{},
                                 [](Wheel& wheel) { return wheel; });
#else
#error "define the case to compile"
#endif

}  // namespace misuse

int main() { return 0; }
