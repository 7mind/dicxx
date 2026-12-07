// A generator of random modules for the comparison of verification with planning: a fixed family
// of key types, enumerations as axes, and providers that count their runs.
//
// Adapted from Generate of internal/conformance/model.go and from rigModule of produce_test.go of
// Gore (github.com/7mind/gore, MIT licence) at revision 742f5dd. Gore draws from Go's math/rand;
// the models here come from another sequence of numbers and are not Gore's.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "core/verify_app.hpp"
#include "dicxx/dicxx.hpp"

namespace generated {

// Axis lists the choices of one axis.
using Axis = std::vector<dicxx::Choice>;

// AxisFamily is what a model can have as its axis at one place: an axis of one, of two or of three
// choices.
struct AxisFamily {
    Axis one;
    Axis two;
    Axis three;
};

// axis_families lists the families, by place.
inline std::vector<AxisFamily> axis_families() {
    using dicxx::Choice;
    return {
        {{Choice(P1::v0)}, {Choice(P2::v0), Choice(P2::v1)}, {Choice(P3::v0), Choice(P3::v1), Choice(P3::v2)}},
        {{Choice(Q1::v0)}, {Choice(Q2::v0), Choice(Q2::v1)}, {Choice(Q3::v0), Choice(Q3::v1), Choice(Q3::v2)}},
        {{Choice(R1::v0)}, {Choice(R2::v0), Choice(R2::v1)}, {Choice(R3::v0), Choice(R3::v1), Choice(R3::v2)}},
    };
}

// Random is a sequence of numbers that is the same on every platform (SplitMix64).
class Random {
  public:
    explicit Random(std::uint64_t seed) : state_(seed) {}

    std::uint64_t next() {
        state_ += increment;
        std::uint64_t z = state_;
        z = (z ^ (z >> 30)) * first_multiplier;
        z = (z ^ (z >> 27)) * second_multiplier;
        return z ^ (z >> 31);
    }

    // below returns a number in [0, bound).
    int below(int bound) { return static_cast<int>(next() % static_cast<std::uint64_t>(bound)); }

    // chance is true with the given probability.
    bool chance(double probability) { return static_cast<double>(next() >> unused_bits) * unit < probability; }

  private:
    static constexpr std::uint64_t increment = 0x9E3779B97F4A7C15ULL;
    static constexpr std::uint64_t first_multiplier = 0xBF58476D1CE4E5B9ULL;
    static constexpr std::uint64_t second_multiplier = 0x94D049BB133111EBULL;
    // a double holds 53 bits exactly
    static constexpr int unused_bits = 11;
    static constexpr double unit = 1.0 / 9007199254740992.0;

    std::uint64_t state_;
};

// any_of draws a choice of an axis.
inline dicxx::Choice any_of(Random& random, const Axis& axis) {
    return axis[static_cast<std::size_t>(random.below(static_cast<int>(axis.size())))];
}

enum class BindKind { plain, mutator, element };

// Bind is one binding of a model.
struct Bind {
    BindKind kind = BindKind::plain;
    // key is the key the binding is for; for an element, the key of the set.
    int key = 0;
    std::vector<dicxx::Choice> tags;
    // dependencies are keys of the model.
    std::vector<int> dependencies;
};

// Model is a synthetic module: keys by number, bindings, roots, and the axes its tags are drawn
// from.
struct Model {
    int keys = 0;
    std::vector<bool> is_set;
    std::vector<Bind> binds;
    std::vector<int> roots;
    std::vector<Axis> axes;
};

// Shape says what the models of a run look like.
struct Shape {
    // max_keys bounds the number of keys; at most key_types.
    int max_keys;
    // max_axes bounds the number of axes; at most the number of axis families.
    int max_axes;
    bool sets;
    bool mutators;
    // back_edges also draws dependencies on earlier keys and on the key itself, so that bindings
    // can depend on each other in a circle. Gore's generator has none.
    bool back_edges;
    // bare_mutators also draws mutators for keys that may have no definition. Gore's generator
    // gives every mutated key an untagged definition.
    bool bare_mutators;
};

// generate draws a model.
inline Model generate(Random& random, const Shape& shape) {
    // the probabilities and the bounds of Generate of Gore
    constexpr double set_key = 0.25;
    constexpr double mutated_key = 0.25;
    constexpr double later_dependency = 0.35;
    constexpr double element_tag = 0.35;
    constexpr double definition_tag = 0.45;
    constexpr double mutator_tag = 0.3;
    constexpr double second_root = 0.3;
    constexpr int most_elements = 3;
    constexpr int most_alternatives = 2;
    constexpr int most_mutators = 2;
    constexpr int most_definitions = 4;
    constexpr int fewest_keys = 2;
    // those of the random problems of Gore's internal/solver/verify_test.go, for back edges
    constexpr double earlier_dependency = 0.12;
    constexpr double own_dependency = 0.03;
    // An enumeration has all its enumerators as choices, so the number of choices is drawn with
    // the axis: one now and then, else two or three.
    constexpr double one_choice = 0.1;
    constexpr double three_choices = 0.5;
    // with bare mutators, how often a mutated key keeps its untagged definition
    constexpr double default_kept = 0.5;

    Model model;
    const std::vector<AxisFamily> families = axis_families();
    const int axes = 1 + random.below(shape.max_axes);
    for (int place = 0; place < axes; ++place) {
        const AxisFamily& family = families[static_cast<std::size_t>(place)];
        if (random.chance(one_choice)) {
            model.axes.push_back(family.one);
        } else {
            model.axes.push_back(random.chance(three_choices) ? family.three : family.two);
        }
    }
    auto tags = [&](double probability) {
        std::vector<dicxx::Choice> out;
        for (const Axis& axis : model.axes) {
            if (random.chance(probability)) {
                out.push_back(any_of(random, axis));
            }
        }
        return out;
    };
    model.keys = fewest_keys + random.below(shape.max_keys - 1);
    for (int key = 0; key < model.keys; ++key) {
        model.is_set.push_back(shape.sets && random.chance(set_key));
    }
    // a mutator does not list the key it mutates
    auto dependencies = [&](int key, bool on_itself) {
        std::vector<int> out;
        for (int other = 0; other < model.keys; ++other) {
            if (other > key && random.chance(later_dependency)) {
                out.push_back(other);
            } else if (shape.back_edges && other < key && random.chance(earlier_dependency)) {
                out.push_back(other);
            } else if (shape.back_edges && other == key && on_itself && random.chance(own_dependency)) {
                out.push_back(other);
            }
        }
        return out;
    };
    for (int key = 0; key < model.keys; ++key) {
        if (model.is_set[static_cast<std::size_t>(key)]) {
            for (int count = random.below(most_elements + 1); count > 0; --count) {
                model.binds.push_back(Bind{BindKind::element, key, tags(element_tag), dependencies(key, true)});
            }
        } else if (shape.mutators && random.chance(mutated_key)) {
            if (!shape.bare_mutators || random.chance(default_kept)) {
                model.binds.push_back(Bind{BindKind::plain, key, {}, dependencies(key, true)});
            }
            // tagged alternatives beside the default
            for (int count = random.below(most_alternatives + 1); count > 0; --count) {
                model.binds.push_back(Bind{BindKind::plain, key, tags(definition_tag), dependencies(key, true)});
            }
            for (int count = 1 + random.below(most_mutators); count > 0; --count) {
                model.binds.push_back(Bind{BindKind::mutator, key, tags(mutator_tag), dependencies(key, false)});
            }
        } else {
            for (int count = random.below(most_definitions + 1); count > 0; --count) {
                model.binds.push_back(Bind{BindKind::plain, key, tags(definition_tag), dependencies(key, true)});
            }
        }
    }
    model.roots.push_back(0);
    if (model.keys > fewest_keys && random.chance(second_root)) {
        model.roots.push_back(1);
    }
    return model;
}

// Built is the module of a model.
struct Built {
    dicxx::Module module;
    // keys are the keys of the model, by number.
    std::vector<dicxx::Key> keys;
    // bindings are the bindings of the binds of the model, in their order.
    std::vector<dicxx::Binding> bindings;
};

namespace detail {

using Tags = std::span<const dicxx::Choice>;

// tagged gives a definition its tags one by one: every definition returns its own type from
// tagged, and none of them can be assigned to.
template <class Definition> dicxx::Module tagged(const Definition& definition, Tags tags) {
    return tags.empty() ? dicxx::module(definition) : tagged(definition.tagged(tags.front()), tags.subspan(1));
}

// KeyOperations builds the definitions of one key type.
struct KeyOperations {
    dicxx::Key single;
    dicxx::Key set;
    dicxx::Module (*declare_set)();
    dicxx::Module (*make)(Tags tags, const std::vector<dicxx::Key>& needs, int* runs);
    dicxx::Module (*modify)(Tags tags, const std::vector<dicxx::Key>& needs, int* runs);
    dicxx::Module (*add_element)(Tags tags, const std::vector<dicxx::Key>& needs, int* runs);
};

template <int Index> dicxx::Module declare_set() { return dicxx::module(dicxx::many<K<Index>>()); }

template <int Index> dicxx::Module make(Tags tags, const std::vector<dicxx::Key>& needs, int* runs) {
    const auto provider = dicxx::functoid([runs] {
        ++*runs;
        return K<Index>{};
    });
    return tagged(dicxx::make<K<Index>>().from(provider.add_dependencies(needs)), tags);
}

template <int Index> dicxx::Module modify(Tags tags, const std::vector<dicxx::Key>& needs, int* runs) {
    const auto provider = dicxx::functoid([runs](K<Index>& made) {
        ++*runs;
        ++made.modifications;
    });
    return tagged(dicxx::modify<K<Index>>().by(provider.add_dependencies(needs)), tags);
}

template <int Index> dicxx::Module add_element(Tags tags, const std::vector<dicxx::Key>& needs, int* runs) {
    const auto provider = dicxx::functoid([runs] {
        ++*runs;
        return K<Index>{};
    });
    return tagged(dicxx::many<K<Index>>().add(provider.add_dependencies(needs)), tags);
}

template <int... Indices>
std::array<KeyOperations, sizeof...(Indices)> operations_of(std::integer_sequence<int, Indices...>) {
    return {KeyOperations{dicxx::key_of<K<Indices>>(), dicxx::key_of<dicxx::Set<K<Indices>>>(), &declare_set<Indices>,
                          &make<Indices>, &modify<Indices>, &add_element<Indices>}...};
}

}  // namespace detail

// build makes the module of a model. Every provider adds one to *runs when it runs.
//
// The sets are declared first, as in Gore's rigModule, and every element comes with a declaration
// of its own.
inline Built build(const Model& model, int* runs) {
    static const std::array<detail::KeyOperations, key_types> operations =
        detail::operations_of(std::make_integer_sequence<int, key_types>());
    Built built;
    for (int key = 0; key < model.keys; ++key) {
        const detail::KeyOperations& of_key = operations[static_cast<std::size_t>(key)];
        const bool is_set = model.is_set[static_cast<std::size_t>(key)];
        built.keys.push_back(is_set ? of_key.set : of_key.single);
        if (is_set) {
            built.module = dicxx::module(built.module, of_key.declare_set());
        }
    }
    for (const Bind& bind : model.binds) {
        const detail::KeyOperations& of_key = operations[static_cast<std::size_t>(bind.key)];
        std::vector<dicxx::Key> needs;
        for (int dependency : bind.dependencies) {
            needs.push_back(built.keys[static_cast<std::size_t>(dependency)]);
        }
        dicxx::Module part;
        switch (bind.kind) {
        case BindKind::plain:
            part = of_key.make(bind.tags, needs, runs);
            break;
        case BindKind::mutator:
            part = of_key.modify(bind.tags, needs, runs);
            break;
        case BindKind::element:
            part = of_key.add_element(bind.tags, needs, runs);
            break;
        }
        // the binding of the bind is the last of its part: an element follows its declaration
        built.bindings.push_back(part.bindings().back());
        built.module = dicxx::module(built.module, part);
    }
    return built;
}

}  // namespace generated
