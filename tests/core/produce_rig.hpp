// What the test of a failure at every provider call is made of: the model of a generated module,
// its generator, and components that report what happens to them. Nothing here refers to the
// library.
//
// The generator follows Generate of internal/conformance/model.go, and Rig the rig of
// produce_test.go, of Gore (github.com/7mind/gore, MIT licence) at revision 742f5dd.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace rig {

// ---- the model of a module ----

enum class Kind { make, modify, element };

// Form says what the provider of a binding hands to the locator.
enum class Form {
    // an object that can be neither copied nor moved, returned by value
    in_place,
    // an object that can be moved, as the value of a std::expected
    value,
    // a std::unique_ptr
    unique,
    // a std::shared_ptr
    shared,
    // a value with its release function, as the value of a std::expected
    resource,
    // a value that cannot be moved with its release function, returned as it is
    pinned_resource,
    // a function that acquires and a function that releases
    acquired,
    // nothing: the modification changes the component where it is
    change,
};

// releases reports whether a release function runs for what a provider of the form made.
constexpr bool releases(Form form) {
    return form == Form::resource || form == Form::pinned_resource || form == Form::acquired;
}

// The forms that a binding of each kind can have; a modification can also be a change.
inline constexpr Form made_forms[] = {Form::in_place, Form::value,           Form::unique,  Form::shared,
                                      Form::resource, Form::pinned_resource, Form::acquired};
inline constexpr Form element_forms[] = {Form::in_place, Form::value,    Form::unique,
                                         Form::shared,   Form::resource, Form::pinned_resource};
inline constexpr Form replacement_forms[] = {Form::in_place, Form::value,    Form::unique,
                                             Form::shared,   Form::resource, Form::pinned_resource};

// Tag is the choice at a position on the axis at a position.
struct Tag {
    int axis;
    int choice;
};

// Bind is one binding of a model.
struct Bind {
    std::string id;
    Kind kind;
    // key is the key that is made or modified, or the key of the set of an element
    std::string key;
    std::vector<Tag> tags;
    std::vector<std::string> deps;
    Form form;
};

// Model is a synthetic module with named keys. The keys named in sets are sets.
struct Model {
    std::vector<std::string> sets;
    std::vector<Bind> binds;
    std::vector<std::string> roots;

    bool is_set(const std::string& key) const {
        for (const std::string& set : sets) {
            if (set == key) {
                return true;
            }
        }
        return false;
    }

    // axes lists the axes that the tags mention, in ascending order.
    std::vector<int> axes() const {
        std::set<int> mentioned;
        for (const Bind& bind : binds) {
            for (const Tag& tag : bind.tags) {
                mentioned.insert(tag.axis);
            }
        }
        return std::vector<int>(mentioned.begin(), mentioned.end());
    }
};

// Random draws the same numbers from a seed with every standard library.
class Random {
  public:
    explicit Random(std::uint32_t seed) : engine_(seed) {}

    // below returns a number from 0 to bound - 1.
    int below(int bound) { return static_cast<int>(engine_() % static_cast<std::uint32_t>(bound)); }
    bool chance(int percent) { return below(100) < percent; }
    Form pick(std::span<const Form> forms) {
        return forms[static_cast<std::size_t>(below(static_cast<int>(forms.size())))];
    }

  private:
    std::mt19937 engine_;
};

// The size of a generated model, and the probabilities of its features in percent.
inline constexpr int min_keys = 2;
inline constexpr int max_keys = 7;
inline constexpr int set_percent = 25;
inline constexpr int max_elements = 3;
inline constexpr int element_tag_percent = 35;
inline constexpr int dependency_percent = 35;
inline constexpr int max_alternatives = 2;
inline constexpr int alternative_tag_percent = 45;
inline constexpr int modified_percent = 40;
inline constexpr int max_modifications = 2;
inline constexpr int modification_tag_percent = 30;
inline constexpr int change_percent = 50;
inline constexpr int second_root_percent = 30;

// generate builds a random acyclic model: a key depends only on keys after it. axis_sizes has the
// number of choices of every axis that the tags may use.
//
// Every key that is not a set has one binding without tags and, beside it, alternatives with tags;
// two alternatives may both apply under an activation, and then no plan exists for it.
inline Model generate(Random& random, std::span<const int> axis_sizes) {
    const int axes = 1 + random.below(static_cast<int>(axis_sizes.size()));
    const auto choice_on = [&](int axis) {
        return Tag{axis, random.below(axis_sizes[static_cast<std::size_t>(axis)])};
    };
    const auto tags = [&](int percent) {
        std::vector<Tag> out;
        for (int axis = 0; axis < axes; ++axis) {
            if (random.chance(percent)) {
                out.push_back(choice_on(axis));
            }
        }
        return out;
    };
    const int keys = min_keys + random.below(max_keys - min_keys + 1);
    std::vector<bool> is_set(static_cast<std::size_t>(keys));
    for (int i = 0; i < keys; ++i) {
        is_set[static_cast<std::size_t>(i)] = random.chance(set_percent);
    }
    const auto name = [&](int i) { return (is_set[static_cast<std::size_t>(i)] ? "s" : "k") + std::to_string(i); };
    const auto deps = [&](int i) {
        std::vector<std::string> out;
        for (int j = i + 1; j < keys; ++j) {
            if (random.chance(dependency_percent)) {
                out.push_back(name(j));
            }
        }
        return out;
    };
    Model model;
    int sequence = 0;
    const auto id = [&](const char* prefix) { return prefix + std::to_string(++sequence); };
    // the members of a Bind are drawn in the order in which they are written here
    for (int i = 0; i < keys; ++i) {
        if (is_set[static_cast<std::size_t>(i)]) {
            model.sets.push_back(name(i));
            const int elements = random.below(max_elements + 1);
            for (int e = 0; e < elements; ++e) {
                model.binds.push_back(Bind{id("e"), Kind::element, name(i), tags(element_tag_percent), deps(i),
                                           random.pick(element_forms)});
            }
            continue;
        }
        model.binds.push_back(Bind{id("b"), Kind::make, name(i), {}, deps(i), random.pick(made_forms)});
        const int alternatives = random.below(max_alternatives + 1);
        for (int q = 0; q < alternatives; ++q) {
            std::vector<Tag> condition = tags(alternative_tag_percent);
            if (condition.empty()) {
                // a second binding without tags would conflict with the first under every activation
                condition.push_back(choice_on(random.below(axes)));
            }
            model.binds.push_back(
                Bind{id("b"), Kind::make, name(i), std::move(condition), deps(i), random.pick(made_forms)});
        }
        if (random.chance(modified_percent)) {
            const int modifications = 1 + random.below(max_modifications);
            for (int q = 0; q < modifications; ++q) {
                Bind bind{id("m"), Kind::modify, name(i), tags(modification_tag_percent), deps(i), Form::change};
                if (!random.chance(change_percent)) {
                    bind.form = random.pick(replacement_forms);
                }
                model.binds.push_back(std::move(bind));
            }
        }
    }
    model.roots.push_back(name(0));
    if (keys > min_keys && random.chance(second_root_percent)) {
        model.roots.push_back(name(1));
    }
    return model;
}

// ---- the rig ----

// Fault is the error value of an injected failure.
struct Fault {
    std::string id;

    bool operator==(const Fault&) const = default;
};

// Injected is the exception of an injected failure.
struct Injected : std::runtime_error {
    explicit Injected(const std::string& failed) : std::runtime_error("injected failure of " + failed), id(failed) {}

    std::string id;
};

// ReleaseFailure is what the release function that is to fail throws.
struct ReleaseFailure : std::runtime_error {
    explicit ReleaseFailure(const std::string& failed)
        : std::runtime_error("injected failure of the release of " + failed), id(failed) {}

    std::string id;
};

enum class Mode { none, error, exception };

// Observation is what a provider saw of a component it depends on.
struct Observation {
    // key is the name of the key of the component
    std::string key;
    const void* address;
    // text is the text of a component, or the texts of the elements of a set, as they were then
    std::string text;
};

// Rig drives the providers of a generated module. It numbers their calls, makes one of them fail,
// and records what ran, what was released and what was destroyed:
//
//     run <id>   the provider of a binding ran and did not fail
//     rel <id>   the release function of what the binding made ran
//     del <id>   the object that the binding made was destroyed
//
// It also knows every object of the module that is alive, so that an object that is destroyed
// twice, or never, is noticed.
class Rig {
  public:
    static constexpr int never = -1;

    // start prepares one execution: the call with the number fail_at fails in the given mode, and
    // the release function of what fail_release made throws.
    void start(int fail_at, Mode mode, std::string fail_release) {
        calls_ = 0;
        fail_at_ = fail_at;
        mode_ = mode;
        fail_release_ = std::move(fail_release);
        events_.clear();
        observations_.clear();
    }

    // enter is called by every provider when it runs. For the call that is to fail it returns the
    // fault, or throws; for every other it records the call and returns nothing.
    std::optional<Fault> enter(const std::string& id) {
        const int call = calls_++;
        if (call == fail_at_ && mode_ == Mode::error) {
            return Fault{id};
        }
        if (call == fail_at_ && mode_ == Mode::exception) {
            throw Injected(id);
        }
        events_.push_back("run " + id);
        return std::nullopt;
    }

    // release is the release function of what the binding with the id made.
    void release(const std::string& id) {
        events_.push_back("rel " + id);
        if (id == fail_release_) {
            throw ReleaseFailure(id);
        }
    }

    void observe(Observation observation) { observations_.push_back(std::move(observation)); }

    // born, moved and died follow the life of an object of the module. An object that was moved
    // from is still to be destroyed, and that is not the end of what the binding made.
    void born(const void* object, const std::string& id) {
        if (alive_.contains(object) || husks_.contains(object)) {
            defects_.push_back("an object of " + id + " was constructed where another one lives");
        }
        alive_[object] = id;
    }

    void moved(const void* from, const void* to) {
        const auto found = alive_.find(from);
        if (found == alive_.end()) {
            defects_.push_back("an object that is not alive was moved from");
            return;
        }
        const std::string id = found->second;
        alive_.erase(found);
        husks_.insert(from);
        born(to, id);
    }

    void died(const void* object, const std::string& id) {
        if (husks_.erase(object) == 1) {
            return;
        }
        if (alive_.erase(object) != 1) {
            defects_.push_back("an object of " + id + " that is not alive was destroyed");
            return;
        }
        events_.push_back("del " + id);
    }

    int calls() const { return calls_; }
    const std::vector<std::string>& events() const { return events_; }
    const std::vector<Observation>& observations() const { return observations_; }
    void forget_events() { events_.clear(); }
    void fail_release_of(std::string id) { fail_release_ = std::move(id); }

    // alive counts the objects of the module that exist, those that were moved from included.
    std::size_t alive() const { return alive_.size() + husks_.size(); }
    // defects lists what went wrong with the lives of the objects so far.
    const std::vector<std::string>& defects() const { return defects_; }

  private:
    int calls_ = 0;
    int fail_at_ = never;
    Mode mode_ = Mode::none;
    std::string fail_release_;
    std::vector<std::string> events_;
    std::vector<Observation> observations_;
    std::map<const void*, std::string> alive_;
    std::set<const void*> husks_;
    std::vector<std::string> defects_;
};

// ---- the components ----

// Ballast is a first base class with a virtual function and data, so that the Node of an object is
// not where the object starts.
struct Ballast {
    virtual ~Ballast() = default;
    virtual long weight() const { return mass; }

    long mass = 1;
};

// Node is the type of every component of a generated module: an interface with two
// implementations.
class Node {
  public:
    virtual ~Node() = default;
    // movable tells the implementations apart.
    virtual bool movable() const = 0;

    // text is the id of the binding that made the component, followed by the ids of its
    // modifications.
    const std::string& text() const { return text_; }
    void append(const std::string& id) { text_ += "+" + id; }

  protected:
    explicit Node(std::string text) : text_(std::move(text)) {}
    Node(Node&&) = default;

  private:
    std::string text_;
};

// Pinned is a Node that can be neither copied nor moved.
class Pinned final : public Ballast, public Node {
  public:
    Pinned(Rig& rig, const std::string& id, std::string text) : Node(std::move(text)), rig_(&rig), id_(id) {
        rig_->born(this, id_);
    }
    Pinned(const Pinned&) = delete;
    Pinned& operator=(const Pinned&) = delete;
    ~Pinned() override { rig_->died(this, id_); }
    bool movable() const override { return false; }

  private:
    Rig* rig_;
    std::string id_;
};

// Movable is a Node that can be moved: the object that was moved from is no longer what its
// binding made.
class Movable final : public Ballast, public Node {
  public:
    Movable(Rig& rig, const std::string& id, std::string text) : Node(std::move(text)), rig_(&rig), id_(id) {
        rig_->born(this, id_);
    }
    Movable(Movable&& other) noexcept : Ballast(other), Node(std::move(other)), rig_(other.rig_), id_(other.id_) {
        rig_->moved(&other, this);
    }
    Movable& operator=(Movable&&) = delete;
    ~Movable() override { rig_->died(this, id_); }
    bool movable() const override { return true; }

  private:
    Rig* rig_;
    std::string id_;
};

// Ticket is what the first step of a provider in two steps hands to the second: the text of the
// component to make.
struct Ticket {
    std::string text;
};

}  // namespace rig
