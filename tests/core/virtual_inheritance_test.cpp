// A component bound through a virtual base class: the address of the base subobject is not at a
// fixed distance from the object, so the binding must convert the pointer of the object that was
// constructed, not add an offset known beforehand.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <string>
#include <vector>

#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;

std::vector<std::string>* destroyed = nullptr;

struct Named {
    virtual ~Named() = default;
    std::string name = "file";
};
struct Readable : virtual Named {
    virtual int read() const = 0;
    long reads = 0;
};
struct Writable : virtual Named {
    virtual void write(int value) = 0;
    long writes = 0;
};
struct File final : Readable, Writable {
    ~File() override {
        if (destroyed != nullptr) {
            destroyed->push_back(name);
        }
    }
    int read() const override { return value; }
    void write(int v) override { value = v; }
    int value = 7;
};

struct Reader {
    explicit Reader(const Readable& source) : source(&source) {}
    const Readable* source;
};

Module app() {
    return module(make<File>(), make<Named>().use<File>(), make<Readable>().use<File>(), make<Writable>().use<File>(),
                  // a second file, constructed for the key of its virtual base
                  make<Named>().named("own").from<File>(), many<Named>().add<File>().use<File>(), make<Reader>());
}

}  // namespace

TEST(a_virtual_base_is_the_base_of_the_object_that_was_constructed) {
    std::vector<std::string> gone;
    destroyed = &gone;
    {
        auto locator = Injector().produce(
            plan(app(), Activation{}, {key_of<Named>(), key_of<Readable>(), key_of<Writable>(), key_of<Named>("own"),
                                       key_of<Set<Named>>(), key_of<Reader>()})
                .value());
        REQUIRE(locator.has_value());
        File& file = locator->get<File>();
        Named& named = locator->get<Named>();
        Readable& readable = locator->get<Readable>();
        Writable& writable = locator->get<Writable>();

        // every view is a subobject of the one file
        CHECK(&named == static_cast<Named*>(&file));
        CHECK(&readable == static_cast<Readable*>(&file));
        CHECK(&writable == static_cast<Writable*>(&file));
        CHECK(dynamic_cast<File*>(&named) == &file);
        // and the virtual base is not where the object begins: a conversion that did nothing
        // would have been wrong
        CHECK(static_cast<const void*>(&named) != static_cast<const void*>(&file));
        CHECK(static_cast<const void*>(&writable) != static_cast<const void*>(&readable));

        writable.write(42);
        CHECK_EQ(readable.read(), 42);
        CHECK_EQ(locator->get<Reader>().source->read(), 42);
        named.name = "renamed";
        CHECK_EQ(file.name, "renamed");

        // the file that was made for the key of the base is another object, complete behind its base
        Named& own = locator->get<Named>("own");
        File* own_file = dynamic_cast<File*>(&own);
        REQUIRE(own_file != nullptr);
        CHECK(own_file != &file);
        CHECK_EQ(own_file->read(), 7);
        own.name = "own";

        // the elements of a set of the base: a third file, and the first one again
        const Set<Named>& all = locator->get<Set<Named>>();
        REQUIRE_EQ(all.size(), std::size_t{2});
        CHECK(dynamic_cast<File*>(&all[0]) != nullptr);
        CHECK(dynamic_cast<File*>(&all[0]) != &file);
        CHECK(&all[1] == &named);
        all[0].name = "element";
    }
    // each of the three files was destroyed once, as a File, in the reverse order of construction
    CHECK(gone == std::vector<std::string>({"element", "own", "renamed"}));
    destroyed = nullptr;
}
