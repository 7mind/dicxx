// The application types of the ownership tests. None of them refers to the library.
#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ownership {

// Log records what constructors, destructors and release functions did, in order.
class Log {
  public:
    void add(std::string event) { events_.push_back(std::move(event)); }

    // text returns the events so far, separated by spaces.
    std::string text() const {
        std::string out;
        for (const std::string& event : events_) {
            if (!out.empty()) {
                out += ' ';
            }
            out += event;
        }
        return out;
    }

    // count returns how often the event was recorded.
    int count(const std::string& event) const {
        int out = 0;
        for (const std::string& recorded : events_) {
            if (recorded == event) {
                ++out;
            }
        }
        return out;
    }

    void clear() { events_.clear(); }

  private:
    std::vector<std::string> events_;
};

// Probe records its construction as "+name" and its destruction as "-name". It can be neither
// copied nor moved.
class Probe {
  public:
    Probe(Log& log, std::string name) : log_(&log), name_(std::move(name)) { log_->add("+" + name_); }
    Probe(const Probe&) = delete;
    Probe& operator=(const Probe&) = delete;
    ~Probe() { log_->add("-" + name_); }

    const std::string& name() const { return name_; }

  private:
    Log* log_;
    std::string name_;
};

struct Settings {
    int level = 3;
};

// Pinned can be neither copied nor moved, and remembers where it was constructed.
struct Pinned {
    explicit Pinned(const Settings& settings) : level(settings.level), constructed_at(this) {}
    Pinned(const Pinned&) = delete;
    Pinned& operator=(const Pinned&) = delete;

    int level;
    const Pinned* constructed_at;
};

inline Pinned make_pinned(const Settings& settings) { return Pinned(settings); }

struct Engine {
    virtual ~Engine() = default;
    virtual int power() const = 0;
};

// PinnedEngine is an implementation of an interface that can be neither copied nor moved.
struct PinnedEngine final : Engine {
    explicit PinnedEngine(const Settings& settings) : level(settings.level), constructed_at(this) {}
    PinnedEngine(const PinnedEngine&) = delete;
    PinnedEngine& operator=(const PinnedEngine&) = delete;
    int power() const override { return level * 10; }

    int level;
    const PinnedEngine* constructed_at;
};

// Car receives the abstract Engine by reference, Garage by pointer.
struct Car {
    explicit Car(Engine& car_engine) : engine(car_engine) {}

    Engine& engine;
};

struct Garage {
    explicit Garage(const Engine* parked_engine) : engine(parked_engine) {}

    const Engine* engine;
};

// Reader and Writer are two polymorphic bases with data of their own, so that the Writer of a File
// is not where the File starts.
struct Reader {
    virtual ~Reader() = default;
    virtual std::string read() const = 0;

    int reads = 0;
};

struct Writer {
    virtual ~Writer() = default;
    virtual void write(const std::string& text) = 0;

    int writes = 0;
};

struct File final : Reader, Writer {
    std::string read() const override { return content; }
    void write(const std::string& text) override {
        content += text;
        ++writes;
    }

    std::string content;
};

inline File file_with(std::string content) {
    File file;
    file.content = std::move(content);
    return file;
}

// Scribe writes through the Writer it was given; Lector reads through its Reader.
struct Scribe {
    explicit Scribe(Writer& scribe_writer) : writer(&scribe_writer) { writer->write("scribe;"); }

    Writer* writer;
};

struct Lector {
    explicit Lector(const Reader& lector_reader) : reader(&lector_reader) {}

    const Reader* reader;
};

// Stream is a virtual base of Input and of Output, which Duplex joins.
struct Stream {
    virtual ~Stream() = default;
    virtual std::string name() const = 0;

    int position = 0;
};

struct Input : virtual Stream {
    virtual int get() { return ++position; }

    int inputs = 0;
};

struct Output : virtual Stream {
    virtual void put(int count) { position += count; }

    int outputs = 0;
};

struct Duplex final : Input, Output {
    std::string name() const override { return "duplex"; }

    int both = 0;
};

// Pump moves an Output it was given by reference.
struct Pump {
    explicit Pump(Output& pump_output) : output(&pump_output) {}

    Output* output;
};

struct Anchor {
    Anchor() = default;

    int value = 42;
};

// Holder keeps the address of the Anchor it was constructed with.
struct Holder {
    explicit Holder(Anchor& held) : anchor(&held) {}

    Anchor* anchor;
};

// Filler takes room in the storage of a locator and can tell whether it was overwritten.
struct Filler {
    static constexpr std::size_t size = 500;

    explicit Filler(unsigned char pattern) { bytes.fill(pattern); }
    bool intact(unsigned char pattern) const {
        for (unsigned char byte : bytes) {
            if (byte != pattern) {
                return false;
            }
        }
        return true;
    }

    std::array<unsigned char, size> bytes;
};

struct alignas(64) CacheLine {
    CacheLine() = default;

    std::array<unsigned char, 64> bytes{};
};

struct alignas(1024) Aligned {
    Aligned() = default;

    char tag = 'a';
};

struct Byte {
    Byte() = default;

    char value = 'b';
};

struct Nothing {};

struct Nil {};

// storage_chunk is the size of the chunks in which a locator takes storage for its components.
inline constexpr std::size_t storage_chunk = 4096;

// Huge is bigger than a chunk of storage.
struct Huge {
    static constexpr std::size_t size = 3 * storage_chunk + 123;
    static constexpr unsigned char pattern = 0x5A;

    Huge() { bytes.fill(pattern); }
    bool intact() const {
        for (unsigned char byte : bytes) {
            if (byte != pattern) {
                return false;
            }
        }
        return true;
    }

    std::array<unsigned char, size> bytes;
};

// HugeAligned is both.
struct alignas(storage_chunk) HugeAligned {
    HugeAligned() = default;

    std::array<unsigned char, 2 * storage_chunk> bytes{};
};

// Subject counts how often it was copied on the way to where it is.
struct Subject {
    Subject() = default;
    Subject(const Subject& other) : value(other.value), copies(other.copies + 1) {}
    Subject(Subject&& other) noexcept : value(other.value), copies(other.copies) {}

    int value = 7;
    int copies = 0;
};

// Forms receives one component in every form a parameter can have.
struct Forms {
    Forms(Subject& a, const Subject& b, Subject* c, const Subject* d, Subject e)
        : by_reference(&a), by_const_reference(&b), by_pointer(c), by_const_pointer(d), copy(std::move(e)) {}

    Subject* by_reference;
    const Subject* by_const_reference;
    Subject* by_pointer;
    const Subject* by_const_pointer;
    Subject copy;
};

// Members is an aggregate: every data member is a parameter.
struct Members {
    Subject& by_reference;
    const Subject* by_const_pointer;
    Subject copy;
};

// Part is the key type of a component that a modification replaces.
struct Part {
    explicit Part(std::string part_name) : name(std::move(part_name)) {}
    Part(const Part&) = delete;
    Part& operator=(const Part&) = delete;
    virtual ~Part() { alive = false; }

    std::string name;
    bool alive = true;
};

struct Original final : Part {
    explicit Original(Log& events) : Part("original"), log(&events) { log->add("+original"); }
    ~Original() override { log->add("-original"); }

    Log* log;
};

// Decorated replaces a Part and refers to it until its own end.
struct Decorated final : Part {
    Decorated(Log& events, const Part& replaced) : Part("decorated " + replaced.name), log(&events), inner(&replaced) {
        log->add("+decorated");
    }
    ~Decorated() override { log->add(inner->alive ? "-decorated(inner alive)" : "-decorated(inner gone)"); }

    Log* log;
    const Part* inner;
};

// Seed is what a provider returns for a Sprout, which is constructed from it.
struct Seed {
    Seed(Log& events, std::string seed_name) : log(&events), name(std::move(seed_name)) { log->add("+seed"); }
    Seed(Seed&& other) noexcept : log(other.log), name(std::move(other.name)) { other.log = nullptr; }
    Seed(const Seed&) = delete;
    Seed& operator=(const Seed&) = delete;
    ~Seed() {
        if (log != nullptr) {
            log->add("-seed");
        }
    }

    Log* log;
    std::string name;
};

struct Sprout {
    // implicit: a Sprout is what becomes of a Seed
    Sprout(Seed&& seed) : log(seed.log), name(seed.name + " sprout") { log->add("+sprout"); }
    Sprout(const Sprout&) = delete;
    Sprout& operator=(const Sprout&) = delete;
    ~Sprout() { log->add("-sprout"); }

    Log* log;
    std::string name;
};

// Brittle is constructed from a Seed, and fails.
struct Brittle {
    Brittle(Seed&&) { throw std::runtime_error("the seed did not sprout"); }
};

// Fragile fails when it is copied.
struct Fragile {
    Fragile() = default;
    Fragile(const Fragile&) { throw std::runtime_error("a Fragile was copied"); }
};

// Plain has no virtual destructor; Fancy derives from it and has something to destroy.
struct Plain {
    int number = 1;
};

struct Fancy : Plain {
    Fancy(Log& log, const std::string& name) : probe(log, name) {}

    Probe probe;
    int extra = 2;
};

// Unaddressable forbids the address-of operator: who needs its address has to ask the language.
struct Unaddressable {
    Unaddressable() = default;
    void operator&() const = delete;

    int value = 1;
};

// Handle is a value that something else must release.
struct Handle {
    int descriptor = 0;
};

// Counter counts the copies of it that were made, in an object the test owns.
struct Counter {
    explicit Counter(int* copies_made) : copies(copies_made) {}
    Counter(const Counter& other) : value(other.value), copies(other.copies) { ++*copies; }
    Counter& operator=(const Counter&) = delete;

    int value = 5;
    int* copies;
};

}  // namespace ownership
