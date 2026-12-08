// Ownership: where the components of a locator live, how they reach those who depend on them, and
// when their lives end. Gore has no such tests, because a Go component is a value that the garbage
// collector owns; here the locator owns objects with addresses, and a mistake is undefined
// behaviour. The tests are meant to run under AddressSanitizer and UndefinedBehaviorSanitizer.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "core/ownership_fixtures.hpp"
#include "dicxx/dicxx.hpp"

namespace {

using namespace dicxx;
using namespace ownership;

using Keys = std::vector<Key>;

Locator must_produce(const Module& m, const Keys& wanted) {
    const Injector injector;
    auto plan = injector.plan(m, Activation{}, wanted);
    if (!plan.has_value()) {
        ::testing::check(false, "planning failed: " + plan.error().to_string());
        throw ::testing::Abort{};
    }
    auto produced = injector.produce(*plan);
    if (!produced.has_value()) {
        ::testing::check(false, "provisioning failed: " + produced.error().to_string());
        throw ::testing::Abort{};
    }
    return std::move(*produced);
}

// must_fail produces a module whose provisioning is expected to fail, and returns the error.
ProvisioningError must_fail(const Module& m, const Keys& wanted) {
    const Injector injector;
    auto plan = injector.plan(m, Activation{}, wanted);
    if (!plan.has_value()) {
        ::testing::check(false, "planning failed: " + plan.error().to_string());
        throw ::testing::Abort{};
    }
    auto produced = injector.produce(*plan);
    if (produced.has_value()) {
        ::testing::check(false, "provisioning succeeded");
        throw ::testing::Abort{};
    }
    return std::move(produced.error());
}

// file_of checks that a Writer is the Writer of a File, at the address the language gives that
// base, and returns the File.
File& file_of(Writer& writer) {
    File* file = dynamic_cast<File*>(&writer);
    REQUIRE(file != nullptr);
    CHECK(static_cast<Writer*>(file) == &writer);
    // the Writer is not where the File starts: an address that was not adjusted is another one
    CHECK(static_cast<const void*>(file) != static_cast<const void*>(&writer));
    return *file;
}

// duplex_of does the same for a Stream, which is a virtual base of a Duplex.
Duplex& duplex_of(Stream& stream) {
    Duplex* duplex = dynamic_cast<Duplex*>(&stream);
    REQUIRE(duplex != nullptr);
    CHECK(static_cast<Stream*>(duplex) == &stream);
    CHECK(static_cast<const void*>(duplex) != static_cast<const void*>(&stream));
    return *duplex;
}

// Extent is the storage of one object.
struct Extent {
    std::uintptr_t begin;
    std::size_t size;
};

template <class T> Extent extent_of(const T& object) {
    return Extent{reinterpret_cast<std::uintptr_t>(std::addressof(object)), sizeof(T)};
}

// disjoint reports whether no two of the extents overlap.
bool disjoint(std::vector<Extent> extents) {
    std::ranges::sort(extents, {}, &Extent::begin);
    for (std::size_t i = 1; i < extents.size(); ++i) {
        if (extents[i - 1].begin + extents[i - 1].size > extents[i].begin) {
            return false;
        }
    }
    return true;
}

template <class T> bool aligned(const T& object) {
    return reinterpret_cast<std::uintptr_t>(std::addressof(object)) % alignof(T) == 0;
}

// overwritten is what a test fills an object with to see that nothing else changes.
constexpr unsigned char overwritten = 0xFF;

// Announce is a deleter that records its call.
struct Announce {
    Log* log;
    void operator()(Probe* probe) const {
        log->add("deleter");
        delete probe;
    }
};

// Seen is what a function saw of a Subject that it received in every form.
struct Seen {
    Subject* by_reference;
    const Subject* by_const_reference;
    Subject* by_pointer;
    const Subject* by_const_pointer;
    int copied_value;
    int copies;
};

// Keeper keeps a share of a Probe.
struct Keeper {
    std::shared_ptr<Probe> share;
};

// Witness is what a function saw of two empty components.
struct Witness {
    const Nothing* nothing;
    const Nil* nil;
};

}  // namespace

// ---- construction in place ----

TEST(a_component_that_can_be_neither_copied_nor_moved_is_made_where_it_lives) {
    static_assert(!std::is_copy_constructible_v<Pinned> && !std::is_move_constructible_v<Pinned>);
    static_assert(!std::is_copy_constructible_v<PinnedEngine> && !std::is_move_constructible_v<PinnedEngine>);
    const Module m = module(
        make<Settings>().from_value(Settings{4}),
        // by its constructor
        make<Pinned>(),
        // by functions that return it by value: the result is constructed in the storage of the
        // locator
        make<Pinned>().named("closure").from([](const Settings& settings) { return Pinned(settings); }),
        make<Pinned>().named("function").from<&make_pinned>(),
        make<Pinned>().named("pointer").from(&make_pinned),
        // by the constructor of an implementation, for the key of its interface
        make<Engine>().from<PinnedEngine>());
    Locator locator = must_produce(m, {key_of<Pinned>(), key_of<Pinned>("closure"), key_of<Pinned>("function"),
                                       key_of<Pinned>("pointer"), key_of<Engine>()});
    CHECK(locator.get<Pinned>().constructed_at == &locator.get<Pinned>());
    CHECK_EQ(locator.get<Pinned>().level, 4);
    for (const char* name : {"closure", "function", "pointer"}) {
        const Pinned& pinned = locator.get<Pinned>(name);
        CHECK(pinned.constructed_at == &pinned);
        CHECK_EQ(pinned.level, 4);
    }
    Engine& engine = locator.get<Engine>();
    const PinnedEngine* implementation = dynamic_cast<PinnedEngine*>(&engine);
    REQUIRE(implementation != nullptr);
    CHECK(implementation->constructed_at == implementation);
    CHECK_EQ(engine.power(), 40);
}

TEST(an_abstract_base_class_is_injected_by_reference_and_by_pointer) {
    static_assert(std::is_abstract_v<Engine>);
    const Module m = module(make<Settings>().from_value(Settings{2}), make<Engine>().from<PinnedEngine>(), make<Car>(),
                            make<Garage>());
    Locator locator = must_produce(m, roots<Car, Garage>());
    Engine& engine = locator.get<Engine>();
    CHECK(&locator.get<Car>().engine == &engine);
    CHECK(locator.get<Garage>().engine == &engine);
    CHECK_EQ(locator.get<Car>().engine.power(), 20);
    CHECK_EQ(locator.get<Garage>().engine->power(), 20);
}

// ---- the address of a base class ----

TEST(a_class_is_bound_to_the_key_of_its_second_base) {
    Locator locator = must_produce(module(make<Writer>().from<File>(), make<Scribe>()), roots<Scribe>());
    Writer& writer = locator.get<Writer>();
    File& file = file_of(writer);
    Scribe& scribe = locator.get<Scribe>();
    CHECK(scribe.writer == &writer);
    // the constructor of the scribe wrote through the reference it was given
    CHECK_EQ(file.content, "scribe;");
    CHECK_EQ(writer.writes, 1);
    scribe.writer->write("more;");
    CHECK_EQ(file.read(), "scribe;more;");
    // the key of the other base, and that of the class, are other keys
    CHECK(locator.find<Reader>() == nullptr);
    CHECK(locator.find<File>() == nullptr);

    // the same for a function that returns the class by value
    const Module by_function = module(make<Writer>().from([] { return file_with("made;"); }), make<Scribe>());
    Locator made = must_produce(by_function, roots<Scribe>());
    CHECK_EQ(file_of(made.get<Writer>()).read(), "made;scribe;");
    CHECK(made.get<Scribe>().writer == &made.get<Writer>());
}

TEST(a_class_is_aliased_to_both_of_its_bases) {
    const Module m =
        module(make<File>().from<File>().aliased<Reader>().aliased<Writer>(), make<Scribe>(), make<Lector>());
    Locator locator = must_produce(m, roots<Scribe, Lector>());
    File& file = locator.get<File>();
    Reader& reader = locator.get<Reader>();
    Writer& writer = locator.get<Writer>();
    CHECK(&reader == static_cast<Reader*>(&file));
    CHECK(&writer == static_cast<Writer*>(&file));
    CHECK(&file_of(writer) == &file);
    CHECK(dynamic_cast<File*>(&reader) == &file);
    CHECK(dynamic_cast<Writer*>(&reader) == &writer);
    CHECK(locator.get<Scribe>().writer == &writer);
    CHECK(locator.get<Lector>().reader == &reader);
    // what was written through one base is read through the other
    CHECK_EQ(locator.get<Lector>().reader->read(), "scribe;");
    writer.write("more;");
    CHECK_EQ(reader.read(), "scribe;more;");
}

TEST(a_class_is_used_as_both_of_its_bases) {
    const Module m = module(
        make<File>().named("log").from([] { return file_with("start;"); }),
        make<Reader>().use<File>("log"),
        make<Writer>().use<File>("log"),
        make<Scribe>(),
        make<Lector>());
    Locator locator = must_produce(m, roots<Scribe, Lector>());
    File& file = locator.get<File>("log");
    CHECK(&locator.get<Reader>() == static_cast<Reader*>(&file));
    CHECK(&locator.get<Writer>() == static_cast<Writer*>(&file));
    CHECK(&file_of(locator.get<Writer>()) == &file);
    CHECK(locator.get<Scribe>().writer == static_cast<Writer*>(&file));
    CHECK_EQ(locator.get<Lector>().reader->read(), "start;scribe;");

    // a function that returns a reference or a pointer to another component does the same
    const Module by_function = module(
        make<File>(),
        make<Reader>().from([](File* whole) -> Reader* { return whole; }),
        make<Writer>().from([](File& whole) -> Writer& { return whole; }),
        make<Scribe>(),
        make<Lector>());
    Locator referring = must_produce(by_function, roots<Scribe, Lector>());
    File& whole = referring.get<File>();
    CHECK(&referring.get<Reader>() == static_cast<Reader*>(&whole));
    CHECK(&file_of(referring.get<Writer>()) == &whole);
    CHECK_EQ(referring.get<Lector>().reader->read(), "scribe;");
}

TEST(a_resource_is_bound_to_the_key_of_a_base_of_its_value) {
    Log log;
    const Module m = module(
        make<Writer>().from([&log]() -> Resource<File> {
            return {file_with("resource;"), [&log](File& file) { log.add("release " + file.read()); }};
        }),
        make<Scribe>(),
        make<Reader>().from_resource([] { return file_with("acquired;"); },
                                     [&log](File& file) { log.add("close " + file.read()); }),
        make<Lector>());
    {
        Locator locator = must_produce(m, roots<Scribe, Lector>());
        Writer& writer = locator.get<Writer>();
        CHECK_EQ(file_of(writer).read(), "resource;scribe;");
        CHECK(locator.get<Scribe>().writer == &writer);
        Reader& reader = locator.get<Reader>();
        const File* acquired = dynamic_cast<File*>(&reader);
        REQUIRE(acquired != nullptr);
        CHECK(static_cast<const Reader*>(acquired) == &reader);
        CHECK(locator.get<Lector>().reader == &reader);
        CHECK_EQ(reader.read(), "acquired;");
    }
    // the release function receives the object itself, with what was done to it through its base
    CHECK_EQ(log.text(), "close acquired; release resource;scribe;");
}

TEST(a_derived_class_ends_as_itself_under_the_key_of_a_base_without_a_virtual_destructor) {
    static_assert(!std::has_virtual_destructor_v<Plain>);
    Log log;
    const Module m = module(
        make<Plain>().from([&log] { return Fancy(log, "value"); }),
        make<Plain>().named("unique").from([&log] { return std::make_unique<Fancy>(log, "unique"); }),
        make<Plain>().named("shared").from([&log] { return std::make_shared<Fancy>(log, "shared"); }),
        make<Plain>().named("resource").from([&log]() -> Resource<Fancy> { return {Fancy(log, "resource"), {}}; }));
    {
        Locator locator = must_produce(
            m, {key_of<Plain>(), key_of<Plain>("unique"), key_of<Plain>("shared"), key_of<Plain>("resource")});
        for (Plain* plain : {&locator.get<Plain>(), &locator.get<Plain>("unique"), &locator.get<Plain>("shared"),
                             &locator.get<Plain>("resource")}) {
            CHECK_EQ(plain->number, 1);
            // the whole object is there, not a copy of its base
            CHECK_EQ(static_cast<Fancy*>(plain)->extra, 2);
        }
        CHECK_EQ(static_cast<Fancy&>(locator.get<Plain>("shared")).probe.name(), "shared");
    }
    CHECK_EQ(log.text(), "+value +unique +shared +resource -resource -shared -unique -value");
}

TEST(a_class_is_bound_to_the_keys_of_its_virtual_base_and_of_the_bases_between) {
    const Module m = module(make<Duplex>().from<Duplex>().aliased<Stream>().aliased<Input>(),
                            make<Output>().use<Duplex>(), make<Pump>());
    Locator locator = must_produce(m, roots<Pump, Stream, Input>());
    Duplex& duplex = locator.get<Duplex>();
    Stream& stream = locator.get<Stream>();
    Input& input = locator.get<Input>();
    Output& output = locator.get<Output>();
    CHECK(&duplex_of(stream) == &duplex);
    CHECK(&input == static_cast<Input*>(&duplex));
    CHECK(&output == static_cast<Output*>(&duplex));
    CHECK(static_cast<const void*>(&output) != static_cast<const void*>(&duplex));
    CHECK(dynamic_cast<Stream*>(&output) == &stream);
    CHECK(dynamic_cast<Input*>(&output) == &input);
    Pump& pump = locator.get<Pump>();
    CHECK(pump.output == &output);
    // the state of the one virtual base, through three of the ways to it
    pump.output->put(10);
    CHECK_EQ(stream.position, 10);
    CHECK_EQ(input.get(), 11);
    CHECK_EQ(stream.name(), "duplex");

    // bound to the key of the virtual base alone, by the constructor of the class
    Locator direct = must_produce(module(make<Stream>().from<Duplex>()), roots<Stream>());
    CHECK_EQ(duplex_of(direct.get<Stream>()).name(), "duplex");
}

TEST(a_unique_ptr_to_a_derived_class_is_bound_to_a_base_key) {
    const Module m = module(
        make<Writer>().from([] { return std::make_unique<File>(file_with("unique;")); }),
        make<Scribe>(),
        make<Stream>().from([] { return std::make_unique<Duplex>(); }),
        // the pointer may be one to the base already
        make<Reader>().from([]() -> std::unique_ptr<Reader> { return std::make_unique<File>(file_with("reader;")); }),
        make<Lector>());
    Locator locator = must_produce(m, roots<Scribe, Stream, Lector>());
    Writer& writer = locator.get<Writer>();
    File& file = file_of(writer);
    CHECK(locator.get<Scribe>().writer == &writer);
    CHECK_EQ(file.read(), "unique;scribe;");
    Stream& stream = locator.get<Stream>();
    CHECK_EQ(duplex_of(stream).name(), "duplex");
    CHECK_EQ(stream.name(), "duplex");
    CHECK(locator.get<Lector>().reader == &locator.get<Reader>());
    CHECK_EQ(locator.get<Lector>().reader->read(), "reader;");
}

TEST(a_shared_ptr_to_a_derived_class_is_bound_to_a_base_key) {
    const Module m = module(
        make<Writer>().from([] { return std::make_shared<File>(file_with("shared;")); }),
        make<Scribe>(),
        make<Stream>().from([] { return std::make_shared<Duplex>(); }),
        make<Reader>().from([]() -> std::shared_ptr<Reader> { return std::make_shared<File>(file_with("reader;")); }),
        make<Lector>());
    Locator locator = must_produce(m, roots<Scribe, Stream, Lector>());
    Writer& writer = locator.get<Writer>();
    File& file = file_of(writer);
    CHECK(locator.get<Scribe>().writer == &writer);
    CHECK_EQ(file.read(), "shared;scribe;");
    Stream& stream = locator.get<Stream>();
    CHECK_EQ(duplex_of(stream).name(), "duplex");
    CHECK_EQ(stream.name(), "duplex");
    CHECK(locator.get<Lector>().reader == &locator.get<Reader>());
    CHECK_EQ(locator.get<Lector>().reader->read(), "reader;");
}

TEST(the_elements_of_a_set_of_a_base_class_are_the_bases_of_their_objects) {
    File outside = file_with("outside;");
    const Module m = module(
        make<File>().named("used").from([] { return file_with("used;"); }),
        many<Writer>()
            .add<File>()
            .add([] { return file_with("value;"); })
            .add([] { return std::make_unique<File>(file_with("unique;")); })
            .add([] { return std::make_shared<File>(file_with("shared;")); })
            .add([&outside]() -> File& { return outside; })
            .use<File>("used"),
        many<Stream>()
            .add<Duplex>()
            .add([] { return std::make_unique<Duplex>(); })
            .add([] { return std::make_shared<Duplex>(); }));
    Locator locator = must_produce(m, {key_of<Set<Writer>>(), key_of<Set<Stream>>()});
    const Set<Writer>& writers = locator.get<Set<Writer>>();
    std::vector<std::string> contents;
    for (Writer& writer : writers) {
        File& file = file_of(writer);
        // a virtual call through the element changes the object it is the base of
        writer.write("written;");
        contents.push_back(file.read());
    }
    CHECK(contents == std::vector<std::string>({"written;", "value;written;", "unique;written;", "shared;written;",
                                                "outside;written;", "used;written;"}));
    REQUIRE_EQ(writers.size(), std::size_t{6});
    CHECK(&writers[4] == static_cast<Writer*>(&outside));
    CHECK(&writers[5] == static_cast<Writer*>(&locator.get<File>("used")));
    const Set<Stream>& streams = locator.get<Set<Stream>>();
    CHECK_EQ(streams.size(), std::size_t{3});
    for (Stream& stream : streams) {
        CHECK_EQ(duplex_of(stream).name(), "duplex");
        CHECK_EQ(stream.name(), "duplex");
    }
}

TEST(the_address_of_a_component_is_never_taken_with_its_own_operator) {
    Unaddressable outside;
    const Module m = module(
        make<Unaddressable>(),
        modify<Unaddressable>().by([](Unaddressable& changed) { changed.value += 1; }),
        make<Unaddressable>().named("function").from([] { return Unaddressable(); }),
        make<Unaddressable>().named("value").from_value(Unaddressable()),
        make<Unaddressable>().named("reference").from_reference(outside),
        make<Unaddressable>().named("returned").from([&outside]() -> Unaddressable& { return outside; }),
        make<Unaddressable>().named("resource").from([]() -> Resource<Unaddressable> { return {Unaddressable(), {}}; }),
        make<Unaddressable>().named("unique").from([] { return std::make_unique<Unaddressable>(); }),
        make<Unaddressable>().named("used").use<Unaddressable>(),
        many<Unaddressable>().add<Unaddressable>().use<Unaddressable>("function"),
        make<int>().from([](Unaddressable& a, const Unaddressable* b, Unaddressable c, const Set<Unaddressable>& set) {
            return a.value + b->value + c.value + static_cast<int>(set.size());
        }));
    Locator locator = must_produce(
        m, {key_of<int>(), key_of<Unaddressable>("value"), key_of<Unaddressable>("reference"),
            key_of<Unaddressable>("returned"), key_of<Unaddressable>("resource"), key_of<Unaddressable>("unique"),
            key_of<Unaddressable>("used")});
    constexpr int three_modified_and_a_set_of_two = 3 * 2 + 2;
    CHECK_EQ(locator.get<int>(), three_modified_and_a_set_of_two);
    const Unaddressable* const function = std::addressof(locator.get<Unaddressable>("function"));
    CHECK(std::addressof(locator.get<Unaddressable>("reference")) == std::addressof(outside));
    CHECK(std::addressof(locator.get<Unaddressable>("returned")) == std::addressof(outside));
    CHECK(std::addressof(locator.get<Unaddressable>("used")) == std::addressof(locator.get<Unaddressable>()));
    CHECK(std::addressof(locator.get<Set<Unaddressable>>()[1]) == function);
    CHECK_EQ(locator.get<Unaddressable>("resource").value + locator.get<Unaddressable>("unique").value, 2);
}

// ---- addresses ----

TEST(addresses_are_stable_while_the_storage_of_the_locator_grows) {
    // enough to fill dozens of chunks of storage after the anchor and its holder were made
    constexpr int named_fillers = 200;
    constexpr int set_fillers = 200;
    // neighbours are filled with different bytes, none of them zero
    constexpr int patterns = 251;
    const auto pattern_of = [](int index) { return static_cast<unsigned char>(index % patterns + 1); };
    const auto filler = [&](int index) {
        return functoid([pattern = pattern_of(index)] { return Filler(pattern); }).add_dependency<Holder>();
    };
    const auto intact = [&](const Filler& made, int index) { return made.intact(pattern_of(index)); };
    Module m = module(make<Anchor>(), make<Holder>());
    Keys wanted = roots<Holder>();
    for (int i = 0; i < named_fillers; ++i) {
        const std::string name = "filler" + std::to_string(i);
        m = module(m, make<Filler>().named(name).from(filler(i)));
        wanted.push_back(key_of<Filler>(name));
    }
    for (int i = 0; i < set_fillers; ++i) {
        m = module(m, many<Filler>().add(filler(i)));
    }
    wanted.push_back(key_of<Set<Filler>>());
    Locator locator = must_produce(m, wanted);

    // the anchor and its holder were made before everything else
    constexpr std::size_t anchor_holder_and_set = 3;
    REQUIRE_EQ(locator.keys().size(), static_cast<std::size_t>(named_fillers) + anchor_holder_and_set);
    CHECK(locator.keys()[0] == key_of<Anchor>());
    CHECK(locator.keys()[1] == key_of<Holder>());
    Holder& holder = locator.get<Holder>();
    Anchor& anchor = locator.get<Anchor>();
    CHECK(holder.anchor == &anchor);
    CHECK_EQ(holder.anchor->value, 42);

    // nothing that was made later lies where something else is
    std::vector<Extent> extents{extent_of(anchor), extent_of(holder)};
    int damaged = 0;
    for (int i = 0; i < named_fillers; ++i) {
        const Filler& made = locator.get<Filler>("filler" + std::to_string(i));
        damaged += intact(made, i) ? 0 : 1;
        extents.push_back(extent_of(made));
    }
    const Set<Filler>& set = locator.get<Set<Filler>>();
    REQUIRE_EQ(set.size(), static_cast<std::size_t>(set_fillers));
    for (int i = 0; i < set_fillers; ++i) {
        const Filler& made = set[static_cast<std::size_t>(i)];
        damaged += intact(made, i) ? 0 : 1;
        extents.push_back(extent_of(made));
    }
    extents.push_back(extent_of(set));
    CHECK_EQ(damaged, 0);
    CHECK(disjoint(extents));
}

TEST(addresses_are_stable_when_the_locator_is_moved) {
    constexpr int further_locators = 100;
    Log log;
    const Module m =
        module(make<Anchor>(), make<Holder>(), make<Probe>().from([&log](Holder&) { return Probe(log, "probe"); }));
    const Keys wanted = roots<Probe>();
    Locator first = must_produce(m, wanted);
    Holder* const holder = &first.get<Holder>();
    Anchor* const anchor = &first.get<Anchor>();
    Probe* const probe = &first.get<Probe>();
    CHECK(holder->anchor == anchor);
    const auto same = [&](const Locator& locator) {
        return &locator.get<Holder>() == holder && &locator.get<Anchor>() == anchor && &locator.get<Probe>() == probe &&
               locator.get<Holder>().anchor == anchor;
    };
    {
        // an injector that inherits the locator refers to what the locator holds, not to the
        // Locator object
        const Injector inheriting(first);
        auto below = inheriting.plan(module(make<Holder>().named("below")), Activation{}, {key_of<Holder>("below")});
        REQUIRE(below.has_value());
        auto child = inheriting.produce(*below);
        REQUIRE(child.has_value());
        CHECK(child->get<Holder>("below").anchor == anchor);

        // move construction
        Locator second = std::move(first);
        CHECK(same(second));
        CHECK(first.closed());
        CHECK(&child->get<Anchor>() == anchor);
        CHECK(child->get<Holder>("below").anchor == &second.get<Anchor>());
        {
            auto later = inheriting.produce(*below);
            REQUIRE(later.has_value());
            CHECK(later->get<Holder>("below").anchor == anchor);
        }
        // a child ends before its parent
        CHECK(child->close().empty());

        // the moves of a vector that grows
        std::vector<Locator> locators;
        locators.push_back(std::move(second));
        for (int i = 0; i < further_locators; ++i) {
            locators.push_back(must_produce(m, wanted));
        }
        CHECK(same(locators.front()));
        CHECK_EQ(log.count("-probe"), 0);

        // move assignment ends the components that the target had, and no others
        Locator third = must_produce(m, wanted);
        third = std::move(locators.front());
        CHECK_EQ(log.count("-probe"), 1);
        CHECK(same(third));
        CHECK(!third.closed());
        CHECK(locators.front().closed());
    }
    // every locator ended its components once, however often it was moved
    constexpr int first_and_third = 2;
    CHECK_EQ(log.count("+probe"), further_locators + first_and_third);
    CHECK_EQ(log.count("-probe"), further_locators + first_and_third);
}

// ---- alignment and size ----

TEST(over_aligned_types_are_aligned) {
    static_assert(alignof(CacheLine) == 64 && alignof(Aligned) == 1024 && alignof(HugeAligned) == storage_chunk);
    const Module m = module(
        make<Byte>().named("first"),
        make<CacheLine>(),
        make<Byte>().named("second"),
        make<Aligned>(),
        make<Byte>().named("third"),
        make<CacheLine>().named("function").from([] { return CacheLine(); }),
        make<Byte>().named("fourth"),
        make<CacheLine>().named("resource").from([]() -> Resource<CacheLine> { return {CacheLine(), {}}; }),
        make<Byte>().named("fifth"),
        make<HugeAligned>(),
        make<Byte>().named("sixth"),
        make<CacheLine>().named("unique").from([] { return std::make_unique<CacheLine>(); }),
        many<Aligned>().add<Aligned>().add([] { return Aligned(); }));
    const Keys wanted{key_of<Byte>("first"),  key_of<CacheLine>(),           key_of<Byte>("second"), key_of<Aligned>(),
                      key_of<Byte>("third"),  key_of<CacheLine>("function"), key_of<Byte>("fourth"),
                      key_of<CacheLine>("resource"), key_of<Byte>("fifth"),  key_of<HugeAligned>(),
                      key_of<Byte>("sixth"),  key_of<CacheLine>("unique"),   key_of<Set<Aligned>>()};
    Locator locator = must_produce(m, wanted);
    // one byte lies between any two of the aligned objects, in the order of the module
    CHECK(locator.keys() == wanted);
    std::vector<Extent> extents;
    for (const char* name : {"first", "second", "third", "fourth", "fifth", "sixth"}) {
        CHECK_EQ(locator.get<Byte>(name).value, 'b');
        extents.push_back(extent_of(locator.get<Byte>(name)));
    }
    CHECK(aligned(locator.get<CacheLine>()));
    extents.push_back(extent_of(locator.get<CacheLine>()));
    for (const char* name : {"function", "resource", "unique"}) {
        CacheLine& line = locator.get<CacheLine>(name);
        CHECK(aligned(line));
        // writing all of it damages nothing else
        line.bytes.fill(overwritten);
        extents.push_back(extent_of(line));
    }
    CHECK(aligned(locator.get<Aligned>()));
    CHECK_EQ(locator.get<Aligned>().tag, 'a');
    extents.push_back(extent_of(locator.get<Aligned>()));
    HugeAligned& huge = locator.get<HugeAligned>();
    CHECK(aligned(huge));
    huge.bytes.fill(overwritten);
    extents.push_back(extent_of(huge));
    for (Aligned& element : locator.get<Set<Aligned>>()) {
        CHECK(aligned(element));
        CHECK_EQ(element.tag, 'a');
        extents.push_back(extent_of(element));
    }
    CHECK(disjoint(extents));
    for (const char* name : {"first", "second", "third", "fourth", "fifth", "sixth"}) {
        CHECK_EQ(locator.get<Byte>(name).value, 'b');
    }
}

TEST(empty_types_are_components_with_addresses_of_their_own) {
    static_assert(std::is_empty_v<Nothing> && std::is_empty_v<Nil>);
    const Module m = module(
        make<Nothing>(),
        make<Nil>(),
        make<Nothing>().named("other"),
        make<Nil>().named("made").from([] { return Nil{}; }),
        make<Witness>().from([](Nothing& nothing, const Nil* nil) { return Witness{&nothing, nil}; }));
    Locator locator = must_produce(
        m, {key_of<Nothing>(), key_of<Nil>(), key_of<Nothing>("other"), key_of<Nil>("made"), key_of<Witness>()});
    const std::vector<const void*> addresses{&locator.get<Nothing>(), &locator.get<Nil>(),
                                             &locator.get<Nothing>("other"), &locator.get<Nil>("made")};
    for (std::size_t i = 0; i < addresses.size(); ++i) {
        for (std::size_t j = i + 1; j < addresses.size(); ++j) {
            CHECK(addresses[i] != addresses[j]);
        }
    }
    // a dependent receives the component, not some other empty object
    CHECK(locator.get<Witness>().nothing == &locator.get<Nothing>());
    CHECK(locator.get<Witness>().nil == &locator.get<Nil>());
}

TEST(a_type_larger_than_a_chunk_of_storage_is_a_component) {
    const Module m = module(
        make<Byte>().named("before"),
        make<Huge>(),
        make<Byte>().named("between"),
        make<Huge>().named("second").from([] { return Huge(); }),
        make<Huge>().named("resource").from([]() -> Resource<Huge> { return {Huge(), {}}; }),
        make<Byte>().named("after"));
    const Keys wanted{key_of<Byte>("before"), key_of<Huge>(),           key_of<Byte>("between"),
                      key_of<Huge>("second"), key_of<Huge>("resource"), key_of<Byte>("after")};
    Locator locator = must_produce(m, wanted);
    CHECK(locator.keys() == wanted);
    std::vector<Extent> extents;
    for (Huge* huge : {&locator.get<Huge>(), &locator.get<Huge>("second"), &locator.get<Huge>("resource")}) {
        CHECK(huge->intact());
        // writing all of it stays inside the storage and damages nothing else
        huge->bytes.fill(overwritten);
        extents.push_back(extent_of(*huge));
    }
    for (const char* name : {"before", "between", "after"}) {
        CHECK_EQ(locator.get<Byte>(name).value, 'b');
        extents.push_back(extent_of(locator.get<Byte>(name)));
    }
    CHECK(disjoint(extents));
}

// ---- parameters ----

TEST(every_form_of_parameter_sees_the_component_or_a_copy_of_it) {
    const Module m = module(
        make<Subject>(),
        // a modification receives the component itself too
        modify<Subject>().by([](Subject& subject) { subject.value += 10; }),
        modify<Subject>().by([](Subject* subject) { subject->value += 100; }),
        // by a constructor, by the members of an aggregate, by a function
        make<Forms>(),
        make<Members>(),
        make<Seen>().from([](Subject& a, const Subject& b, Subject* c, const Subject* d, Subject e) {
            return Seen{&a, &b, c, d, e.value, e.copies};
        }));
    constexpr int modified = 117;
    Locator locator = must_produce(m, roots<Forms, Members, Seen>());
    Subject& subject = locator.get<Subject>();
    CHECK_EQ(subject.value, modified);
    // the component was constructed where it lives
    CHECK_EQ(subject.copies, 0);

    const Forms& forms = locator.get<Forms>();
    CHECK(forms.by_reference == &subject);
    CHECK(forms.by_const_reference == &subject);
    CHECK(forms.by_pointer == &subject);
    CHECK(forms.by_const_pointer == &subject);
    CHECK(&forms.copy != &subject);
    CHECK_EQ(forms.copy.value, modified);
    // one copy for the parameter that is taken by value, none on the way
    CHECK_EQ(forms.copy.copies, 1);

    const Members& members = locator.get<Members>();
    CHECK(&members.by_reference == &subject);
    CHECK(members.by_const_pointer == &subject);
    CHECK_EQ(members.copy.value, modified);
    CHECK_EQ(members.copy.copies, 1);

    const Seen& seen = locator.get<Seen>();
    CHECK(seen.by_reference == &subject);
    CHECK(seen.by_const_reference == &subject);
    CHECK(seen.by_pointer == &subject);
    CHECK(seen.by_const_pointer == &subject);
    CHECK_EQ(seen.copied_value, modified);
    CHECK_EQ(seen.copies, 1);

    // a change of the component shows through every reference and pointer and in no copy
    subject.value = 1;
    CHECK_EQ(forms.by_const_reference->value, 1);
    CHECK_EQ(members.by_reference.value, 1);
    CHECK_EQ(forms.copy.value, modified);
    CHECK_EQ(members.copy.value, modified);

    // the function of a run receives its components in the same forms
    auto ran = Injector().run(m, Activation{},
                              [](Subject& a, const Subject& b, Subject* c, const Subject* d, Subject e, Forms& made) {
                                  return &a == &b && &a == c && &a == d && made.by_pointer == &a && e.copies == 1 &&
                                         e.value == a.value;
                              });
    REQUIRE(ran.has_value());
    CHECK(*ran);
}

// ---- the end of a component ----

TEST(lives_end_in_the_reverse_order_of_construction) {
    Log log;
    std::weak_ptr<Probe> shared;
    // Every component depends on the one before it, so the order of construction is the order here.
    // Without static reflection the parameter of a closure has no name where it is declared:
    // annotate_arg names it.
    const Module m = module(
        make<Probe>().named("value").from([&log] { return Probe(log, "value"); }),
#if DICXX_REFLECTION
        make<Probe>().named("unique").from(
            [&log]([[=dicxx::named("value")]] Probe&) { return std::make_unique<Probe>(log, "unique"); }),
        make<Probe>().named("deleter").from([&log]([[=dicxx::named("unique")]] Probe&) {
            return std::unique_ptr<Probe, Announce>(new Probe(log, "deleted"), Announce{&log});
        }),
        make<Probe>().named("shared").from([&log, &shared]([[=dicxx::named("deleter")]] Probe&) {
            std::shared_ptr<Probe> made = std::make_shared<Probe>(log, "shared");
            shared = made;
            return made;
        }),
        make<Probe>().named("resource").from([&log]([[=dicxx::named("shared")]] Probe&) -> Resource<Probe> {
            return {Probe(log, "resource"), [&log](Probe& probe) { log.add("release " + probe.name()); }};
        }),
        make<Handle>().from_resource(
            [&log]([[=dicxx::named("resource")]] Probe&) {
                log.add("open");
                return Handle{3};
            },
            [&log](Handle& handle) { log.add("close " + std::to_string(handle.descriptor)); }),
#else
        make<Probe>()
            .named("unique")
            .from([&log](Probe&) { return std::make_unique<Probe>(log, "unique"); })
            .annotate_arg(0, "value"),
        make<Probe>()
            .named("deleter")
            .from([&log](Probe&) { return std::unique_ptr<Probe, Announce>(new Probe(log, "deleted"), Announce{&log}); })
            .annotate_arg(0, "unique"),
        make<Probe>()
            .named("shared")
            .from([&log, &shared](Probe&) {
                std::shared_ptr<Probe> made = std::make_shared<Probe>(log, "shared");
                shared = made;
                return made;
            })
            .annotate_arg(0, "deleter"),
        make<Probe>()
            .named("resource")
            .from([&log](Probe&) -> Resource<Probe> {
                return {Probe(log, "resource"), [&log](Probe& probe) { log.add("release " + probe.name()); }};
            })
            .annotate_arg(0, "shared"),
        make<Handle>()
            .from_resource(
                [&log](Probe&) {
                    log.add("open");
                    return Handle{3};
                },
                [&log](Handle& handle) { log.add("close " + std::to_string(handle.descriptor)); })
            .annotate_arg(0, "resource"),
#endif
        // a value that the component is constructed from
        make<Sprout>().from([&log](Handle&) { return Seed(log, "seed"); }),
        // a component that a modification replaces: the earlier object lives until the end
        make<Part>().from([&log](Sprout&) { return Original(log); }),
        modify<Part>().by([&log](const Part& part) { return Decorated(log, part); }),
        make<Probe>().named("last").from([&log](Part&) { return Probe(log, "last"); }));
    {
        Locator locator = must_produce(m, {key_of<Probe>("last")});
        CHECK_EQ(log.text(), "+value +unique +deleted +shared +resource open +seed +sprout -seed +original +decorated "
                             "+last");
        CHECK_EQ(shared.use_count(), 1L);
        CHECK_EQ(locator.get<Probe>("deleter").name(), "deleted");
        CHECK_EQ(locator.get<Sprout>().name, "seed sprout");
        CHECK_EQ(locator.get<Part>().name, "decorated original");
        CHECK(dynamic_cast<Decorated*>(&locator.get<Part>()) != nullptr);
        log.clear();
    }
    CHECK_EQ(log.text(), "-last -decorated(inner alive) -original -sprout close 3 release resource -resource -shared "
                         "deleter -deleted -unique -value");
    CHECK(shared.expired());
}

TEST(a_shared_ptr_gives_up_its_share_when_the_locator_ends) {
    Log log;
    std::shared_ptr<File> outside = std::make_shared<File>(file_with("outside;"));
    std::shared_ptr<Probe> kept;
    const Module m = module(
        // the object the pointer shares is the component; the locator keeps the share
        make<Writer>().from([&outside] { return outside; }),
        make<Scribe>(),
        // a shared_ptr is a component of its own type when that is what is asked for
        make<std::shared_ptr<Probe>>().from([&log] { return std::make_shared<Probe>(log, "probe"); }),
        make<Keeper>());
    {
        Locator locator = must_produce(m, roots<Scribe, Keeper>());
        CHECK_EQ(outside.use_count(), 2L);
        CHECK(&locator.get<Writer>() == static_cast<Writer*>(outside.get()));
        CHECK(locator.get<Scribe>().writer == static_cast<Writer*>(outside.get()));

        // the component, the copy that the keeper took, and the copy made here
        kept = locator.get<std::shared_ptr<Probe>>();
        CHECK_EQ(kept.use_count(), 3L);
        CHECK(locator.get<Keeper>().share == kept);
    }
    CHECK_EQ(outside.use_count(), 1L);
    CHECK_EQ(outside->read(), "outside;scribe;");
    // what is shared with the outside outlives the locator
    CHECK_EQ(kept.use_count(), 1L);
    CHECK_EQ(log.text(), "+probe");
    kept.reset();
    CHECK_EQ(log.text(), "+probe -probe");
}

TEST(a_null_pointer_result_is_a_provisioning_failure) {
    Log log;
    const std::string_view refusal = "the provider returned a null pointer";
    const auto before = make<Probe>().from([&log] { return Probe(log, "before"); });
    // fails checks the binding of a Writer that turns out to be null, after the probe was made
    const auto fails = [&](const char* what, const BoundDsl<Writer>& made) {
        log.clear();
        const BoundDsl<Writer> bound = made.add_dependency<Probe>();
        const ProvisioningError error = must_fail(module(before, bound, make<Scribe>()), roots<Scribe>());
        const bool named = error.key == key_of<Writer>() && error.binding.has_value() &&
                           *error.binding == bound.definitions()[0];
        const bool described = error.cause.message == refusal && error.cause.exception == nullptr &&
                               !error.cause.error.has_value() && error.cleanup.empty();
        if (!named || !described || log.text() != "+before -before") {
            ::testing::check(false, std::string(what) + ": " + error.to_string() + "; events: " + log.text());
        }
    };
    using Fallible = std::expected<std::unique_ptr<File>, std::string>;
    fails("a null unique_ptr", make<Writer>().from([]() -> std::unique_ptr<File> { return nullptr; }));
    fails("a null unique_ptr to the base", make<Writer>().from([]() -> std::unique_ptr<Writer> { return nullptr; }));
    fails("a null shared_ptr", make<Writer>().from([]() -> std::shared_ptr<File> { return nullptr; }));
    fails("a null pointer", make<Writer>().from([]() -> File* { return nullptr; }));
    fails("a null pointer to the base", make<Writer>().from([]() -> Writer* { return nullptr; }));
    fails("a null unique_ptr in a std::expected", make<Writer>().from([]() -> Fallible { return nullptr; }));

    // an element of a set
    {
        log.clear();
        const auto set = many<Writer>().add<File>().add(
            functoid([]() -> std::unique_ptr<File> { return nullptr; }).add_dependency<Probe>());
        const ProvisioningError error = must_fail(module(before, set), {key_of<Set<Writer>>()});
        CHECK(error.key == key_of<Set<Writer>>());
        REQUIRE(error.binding.has_value());
        // after the declaration of the set and its first element
        CHECK(*error.binding == set.definitions()[2]);
        CHECK_EQ(error.cause.message, refusal);
        CHECK_EQ(log.text(), "+before -before");
    }
    // what a modification replaces a component by
    {
        log.clear();
        const auto replace = modify<Writer>().by([](Writer&, Probe&) -> std::shared_ptr<File> { return nullptr; });
        const Module m = module(before, make<Writer>().from<File>(), replace);
        const ProvisioningError error = must_fail(m, roots<Writer>());
        CHECK(error.key == key_of<Writer>());
        REQUIRE(error.binding.has_value());
        CHECK(*error.binding == replace.definitions()[0]);
        CHECK_EQ(error.cause.message, refusal);
        CHECK_EQ(log.text(), "+before -before");
    }
    // a shared_ptr that is itself the component may be null
    {
        const Module m = module(make<std::shared_ptr<Probe>>().from([] { return std::shared_ptr<Probe>(); }));
        Locator locator = must_produce(m, roots<std::shared_ptr<Probe>>());
        CHECK(locator.get<std::shared_ptr<Probe>>() == nullptr);
    }
}

TEST(a_copy_for_a_parameter_that_throws_is_a_provisioning_failure) {
    Log log;
    const auto taker = make<int>().from([](Probe&, Fragile) { return 1; });
    const Module m = module(make<Probe>().from([&log] { return Probe(log, "before"); }), make<Fragile>(), taker);
    const ProvisioningError error = must_fail(m, roots<int>());
    CHECK(error.key == key_of<int>());
    REQUIRE(error.binding.has_value());
    CHECK(*error.binding == taker.definitions()[0]);
    CHECK_EQ(error.cause.message, "a Fragile was copied");
    CHECK(error.cause.exception != nullptr);
    CHECK_EQ(log.text(), "+before -before");
}

TEST(a_converting_constructor_that_throws_is_a_provisioning_failure) {
    Log log;
    const auto bound = make<Brittle>().from([&log](Probe&) { return Seed(log, "seed"); });
    const Module m = module(make<Probe>().from([&log] { return Probe(log, "before"); }), bound);
    const ProvisioningError error = must_fail(m, roots<Brittle>());
    CHECK(error.key == key_of<Brittle>());
    REQUIRE(error.binding.has_value());
    CHECK(*error.binding == bound.definitions()[0]);
    CHECK_EQ(error.cause.message, "the seed did not sprout");
    // the value that the provider returned is destroyed, and then what was made before
    CHECK_EQ(log.text(), "+before +seed -seed -before");
}

// ---- values and references ----

TEST(from_value_gives_every_locator_its_own_copy) {
    int copies = 0;
    const Module m = module(make<Counter>().from_value(Counter(&copies)));
    // the module keeps a copy of the value it was given
    const int kept = copies;
    Locator first = must_produce(m, roots<Counter>());
    Locator second = must_produce(m, roots<Counter>());
    CHECK_EQ(copies, kept + 2);
    CHECK(&first.get<Counter>() != &second.get<Counter>());
    first.get<Counter>().value = 6;
    CHECK_EQ(second.get<Counter>().value, 5);
    // a later locator starts from the value of the module, not from what an earlier one made of it
    Locator third = must_produce(m, roots<Counter>());
    CHECK_EQ(third.get<Counter>().value, 5);
    CHECK_EQ(first.get<Counter>().value, 6);
}

TEST(from_reference_gives_every_locator_the_object_itself) {
    Log log;
    int copies = 0;
    {
        Probe outside(log, "outside");
        Counter counter(&copies);
        File file;
        const Module m = module(
            make<Probe>().from_reference(outside),
            make<Counter>().from_reference(counter),
            // the object may be of a class derived from the key's
            make<Writer>().from_reference(file),
            make<Scribe>());
        {
            Locator first = must_produce(m, roots<Probe, Counter, Scribe>());
            Locator second = must_produce(m, roots<Probe, Counter, Scribe>());
            CHECK(&first.get<Probe>() == &outside);
            CHECK(&second.get<Probe>() == &outside);
            CHECK(&first.get<Counter>() == &counter);
            CHECK(&second.get<Counter>() == &counter);
            CHECK(&first.get<Writer>() == static_cast<Writer*>(&file));
            CHECK(first.get<Scribe>().writer == static_cast<Writer*>(&file));
            first.get<Counter>().value = 6;
            CHECK_EQ(second.get<Counter>().value, 6);
        }
        // nothing was copied, and the locators did not end what they do not own
        CHECK_EQ(copies, 0);
        CHECK_EQ(log.text(), "+outside");
        CHECK_EQ(counter.value, 6);
        CHECK_EQ(file.read(), "scribe;scribe;");
    }
    CHECK_EQ(log.text(), "+outside -outside");
}

TEST(a_locator_outlives_the_module_the_plan_and_the_injector) {
    Log log;
    std::optional<Locator> locator;
    {
        // what the functions capture lives in the module, and the locator still needs it at its end
        const Module m = module(
            make<Handle>().from_resource(
                [&log, opened = std::string("open")] {
                    log.add(opened);
                    return Handle{4};
                },
                [&log, closed = std::string("close ")](Handle& handle) {
                    log.add(closed + std::to_string(handle.descriptor));
                }),
            make<Probe>().from([&log, name = std::string("probe")](Handle&) { return Probe(log, name); }));
        const Injector injector;
        auto plan = injector.plan(m, Activation{}, roots<Probe>());
        REQUIRE(plan.has_value());
        auto produced = injector.produce(*plan);
        REQUIRE(produced.has_value());
        locator.emplace(std::move(*produced));
    }
    CHECK_EQ(locator->get<Probe>().name(), "probe");
    CHECK_EQ(locator->plan().steps().size(), std::size_t{2});
    CHECK(locator->close().empty());
    CHECK_EQ(log.text(), "open +probe -probe close 4");
}

namespace {

// Grudge throws when its life ends.
struct Grudge {
    ~Grudge() noexcept(false) { throw std::runtime_error("does not go quietly"); }
};

// Ended counts the objects of the classes below that a test has ended, and by whom.
struct Ended {
    int by_a_deleter_of_the_program = 0;
    int by_a_default_deleter_of_the_program = 0;
    int destroyed = 0;
};

// Pooled is a class for which the program says what the default deleter does.
struct Pooled {
    Ended* ended;
    ~Pooled() { ++ended->destroyed; }
};

// Touchy is a class whose destructor is declared to throw, and does when it is told to.
struct Touchy {
    Ended* ended;
    bool angry = false;
    ~Touchy() noexcept(false) {
        ++ended->destroyed;
        if (angry) {
            throw std::runtime_error("touched at the end");
        }
    }
};

// Careless is like Touchy, with a default deleter of the program that is not declared noexcept.
struct Careless {
    Ended* ended;
    ~Careless() noexcept(false) { ++ended->destroyed; }
};

// QuietDeleter is a deleter of the program that is declared noexcept.
struct QuietDeleter {
    void operator()(Touchy* touchy) const noexcept {
        ++touchy->ended->by_a_deleter_of_the_program;
        delete touchy;
    }
};

// Opaque is a class that is declared and not defined, as the handle of a C library is.
struct Opaque;

// CopyLimit is a release function whose copies can be made to fail.
struct CopyLimit {
    CopyLimit(std::vector<std::string>& events, const bool& refuse) : events(&events), refuse(&refuse) {}
    CopyLimit(const CopyLimit& other) : events(other.events), refuse(other.refuse) {
        if (*refuse) {
            throw std::runtime_error("the release function could not be copied");
        }
    }
    void operator()(int& descriptor) const { events->push_back("close " + std::to_string(descriptor)); }
    // a value that shows when it was moved from: the text is gone then
    void operator()(std::string& name) const { events->push_back("close " + name); }
    std::vector<std::string>* events;
    const bool* refuse;
};

}  // namespace

template <> struct std::default_delete<Pooled> {
    void operator()(Pooled* pooled) const noexcept {
        ++pooled->ended->by_a_default_deleter_of_the_program;
        delete pooled;
    }
};

template <> struct std::default_delete<Careless> {
    void operator()(Careless* careless) const {
        ++careless->ended->by_a_default_deleter_of_the_program;
        delete careless;
    }
};

// Found by review: a unique_ptr ends its pointee in a destructor that must not throw, so a
// component that throws at its end and is kept through one ended the program.
//
// The library calls the deleter of the pointer itself for that. A standard library may declare
// the call of std::default_delete noexcept, and that of LLVM does: there the library calls delete
// in its place, which is what std::default_delete does, when the destructor of the class may
// throw.
TEST(a_component_kept_through_a_unique_ptr_may_throw_at_its_end) {
    using namespace dicxx;
    const Module by_value = module(make<Grudge>());
    auto first = Injector().produce(plan(by_value, Activation{}, roots<Grudge>()).value());
    REQUIRE(first.has_value());
    CHECK_EQ(first->close().size(), std::size_t{1});

    const Module by_pointer = module(make<Grudge>().from([] { return std::make_unique<Grudge>(); }));
    auto second = Injector().produce(plan(by_pointer, Activation{}, roots<Grudge>()).value());
    REQUIRE(second.has_value());
    const std::vector<ReleaseError> errors = second->close();
    REQUIRE_EQ(errors.size(), std::size_t{1});
    CHECK_EQ(errors[0].message, "does not go quietly");
    CHECK(errors[0].key == key_of<Grudge>());
}

// which of the two the library does: delete, and delete[] for an array, only for the
// std::default_delete of the standard library, where that is declared noexcept, and a class whose
// destructor may throw
static_assert(dicxx::detail::deleted_by_the_library<Touchy, std::default_delete<Touchy>>() ==
              dicxx::detail::default_delete_must_not_throw);
static_assert(dicxx::detail::deleted_by_the_library<Grudge, std::default_delete<Grudge>>() ==
              dicxx::detail::default_delete_must_not_throw);
static_assert(!dicxx::detail::deleted_by_the_library<Touchy, QuietDeleter>());
static_assert(!dicxx::detail::deleted_by_the_library<Pooled, std::default_delete<Pooled>>());
static_assert(!dicxx::detail::deleted_by_the_library<Careless, std::default_delete<Careless>>());
static_assert(!dicxx::detail::deleted_by_the_library<std::string, std::default_delete<std::string>>());
static_assert(!dicxx::detail::deleted_by_the_library<Opaque, std::default_delete<Opaque>>());
static_assert(dicxx::detail::deleted_by_the_library<Touchy[], std::default_delete<Touchy[]>>() ==
              dicxx::detail::default_delete_must_not_throw);
static_assert(dicxx::detail::deleted_by_the_library<Touchy[][2], std::default_delete<Touchy[][2]>>() ==
              dicxx::detail::default_delete_must_not_throw);
static_assert(!dicxx::detail::deleted_by_the_library<Pooled[], std::default_delete<Pooled[]>>());
static_assert(!dicxx::detail::deleted_by_the_library<std::string[], std::default_delete<std::string[]>>());
static_assert(!dicxx::detail::deleted_by_the_library<Opaque[], std::default_delete<Opaque[]>>());
static_assert(!dicxx::detail::deleted_by_the_library<Touchy[], QuietDeleter>());

// The deleter that a pointer has is called in every other case, whichever standard library it is:
// a deleter of the program, also when it is declared noexcept and the destructor may throw; a
// std::default_delete that the program specializes for a class whose destructor does not throw;
// and one that is not declared noexcept. Each object ends once.
TEST(the_deleter_of_a_unique_ptr_ends_its_pointee) {
    using namespace dicxx;
    Ended ended;
    const Module m = module(
        make<Touchy>().from([&ended] { return std::unique_ptr<Touchy, QuietDeleter>(new Touchy{&ended}); }),
        make<Pooled>().from([&ended](Touchy&) { return std::unique_ptr<Pooled>(new Pooled{&ended}); }),
        make<Careless>().from([&ended](Pooled&) { return std::unique_ptr<Careless>(new Careless{&ended}); }));
    {
        Locator locator = must_produce(m, {key_of<Careless>()});
        CHECK_EQ(ended.destroyed, 0);
        CHECK(locator.close().empty());
    }
    CHECK_EQ(ended.by_a_deleter_of_the_program, 1);
    CHECK_EQ(ended.by_a_default_deleter_of_the_program, 2);
    CHECK_EQ(ended.destroyed, 3);

    // a class whose destructor may throw and does not: the standard deleter or delete, once
    Ended quiet;
    const Module plain = module(make<Touchy>().from([&quiet] { return std::unique_ptr<Touchy>(new Touchy{&quiet}); }));
    {
        Locator locator = must_produce(plain, {key_of<Touchy>()});
        CHECK(locator.close().empty());
    }
    CHECK_EQ(quiet.destroyed, 1);

    // and one that does: reported, and its memory is given back all the same
    Ended loud;
    const Module angry =
        module(make<Touchy>().from([&loud] { return std::unique_ptr<Touchy>(new Touchy{&loud, true}); }));
    Locator locator = must_produce(angry, {key_of<Touchy>()});
    const std::vector<ReleaseError> errors = locator.close();
    REQUIRE_EQ(errors.size(), std::size_t{1});
    CHECK_EQ(errors[0].message, "touched at the end");
    CHECK_EQ(loud.destroyed, 1);
}

// Found by review: a component may itself be a std::unique_ptr to an array, and the standard
// library that declares the call of std::default_delete noexcept declares it so for arrays too.
// An element that threw at its end ended the program there. The library calls delete[] in the
// place of that deleter, under the condition under which it calls delete for one object.
TEST(a_unique_ptr_to_an_array_may_have_an_element_that_throws_at_its_end) {
    using namespace dicxx;
    using Three = std::unique_ptr<Touchy[]>;
    Ended ended;
    const Module m =
        module(make<Three>().from([&ended] { return Three(new Touchy[3]{{&ended}, {&ended, true}, {&ended}}); }));
    Locator locator = must_produce(m, {key_of<Three>()});
    CHECK_EQ(ended.destroyed, 0);
    const std::vector<ReleaseError> errors = locator.close();
    REQUIRE_EQ(errors.size(), std::size_t{1});
    CHECK_EQ(errors[0].message, "touched at the end");
    CHECK(errors[0].key == key_of<Three>());
    // the elements before the one that threw ended too, and the memory of the array is given back
    CHECK_EQ(ended.destroyed, 3);

    // an array none of whose elements throws ends quietly, by whichever of the two
    Ended quiet;
    const Module calm = module(make<Three>().from([&quiet] { return Three(new Touchy[2]{{&quiet}, {&quiet}}); }));
    {
        Locator made = must_produce(calm, {key_of<Three>()});
        CHECK(made.close().empty());
    }
    CHECK_EQ(quiet.destroyed, 2);
}

// Found by review: when the copy of the release function for a locator throws, what was acquired
// just before was never released.
TEST(what_was_acquired_is_released_when_its_release_function_cannot_be_kept) {
    using namespace dicxx;
    std::vector<std::string> events;
    bool refuse = false;
    const Module m = module(make<int>().from_resource(
        [&events] {
            events.push_back("open 3");
            return 3;
        },
        CopyLimit(events, refuse)));
    const auto planned = plan(m, Activation{}, roots<int>());
    REQUIRE(planned.has_value());
    refuse = true;
    const auto produced = Injector().produce(*planned);
    REQUIRE(!produced.has_value());
    CHECK(produced.error().to_string().find("the release function could not be copied") != std::string::npos);
    REQUIRE_EQ(events.size(), std::size_t{2});
    CHECK_EQ(events[0], "open 3");
    CHECK_EQ(events[1], "close 3");

    // what is released is the value itself, not what is left of it after it was moved away
    events.clear();
    refuse = false;
    const std::string long_name = "a connection with a name too long for the small buffer of a string";
    const Module named = module(make<std::string>().from_resource([&long_name] { return long_name; }, CopyLimit(events, refuse)));
    const auto planned_named = plan(named, Activation{}, roots<std::string>());
    REQUIRE(planned_named.has_value());
    refuse = true;
    REQUIRE(!Injector().produce(*planned_named).has_value());
    REQUIRE_EQ(events.size(), std::size_t{1});
    CHECK_EQ(events[0], "close " + long_name);
}
