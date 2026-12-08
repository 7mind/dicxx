// StaticPlan: a plan that the compiler made.
//
// Planning is constexpr, so a program can have the plan of an assembly computed during constant
// evaluation: that planning succeeds is then checked by the compiler, and the plan is static data
// of the program. At run time nothing is solved: the plan is joined with the module, whose
// bindings carry the code that makes the components.
#pragma once

#include "dicxx/version.hpp"

#include <cstdint>
#include <expected>
#if DICXX_DEFINE_STATIC
#include <meta>
#endif
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/axis.hpp"
#include "dicxx/detail/index_map.hpp"
#include "dicxx/module.hpp"
#include "dicxx/plan.hpp"
#include "dicxx/planner.hpp"

namespace dicxx {

namespace detail {

// The tables of a static plan. Their members are public and their pointers refer to static
// storage, so that the tables can leave constant evaluation.
//
// The static storage is that of std::define_static_string and std::define_static_array (P3491).
// Without them (the frontend without static reflection) a StaticPlan keeps what the tables hold in
// itself: detail/static_plan_classic.hpp, which is included below. What a walk over a module reads,
// and the rule of thaw, are the same for both.

struct FrozenKey {
    const TypeDescriptor* type;
    // a name may contain any character, so its size is kept
    const char* name;
    std::size_t name_size;
};

struct FrozenKeys {
    const FrozenKey* data;
    std::size_t size;
};

// FrozenBindings names bindings by their ordinals: the positions among the different bindings of a
// module in the order in which `flatten` meets them.
struct FrozenBindings {
    const std::int32_t* data;
    std::size_t size;
};

struct FrozenStep {
    FrozenKey key;
    StepKind kind;
    // the ordinal of the binding of the step, or no_binding
    std::int32_t binding;
    FrozenBindings modifications;
    FrozenBindings elements;
    FrozenKeys dependencies;
    // the position of the plan of a subcontext among the plans, or no_subplan
    std::int32_t subplan;
};

struct FrozenChoice {
    const TypeDescriptor* axis;
    const AxisDescriptor* descriptor;
    std::int32_t index;
};

struct FrozenPlan {
    const FrozenStep* steps;
    std::size_t size;
    FrozenKeys roots;
};

inline constexpr std::int32_t no_binding = -1;
inline constexpr std::int32_t no_subplan = -1;

// flatten lists the different bindings of a module and of the modules of its subcontexts, each
// module after the binding that carries it. The same module gives the same list at every
// evaluation of the function that builds it.
constexpr void flatten(const Module& module, IndexMap<Binding, BindingIdentityHash>& out) {
    for (const Binding& b : module.bindings()) {
        out.insert(b);
        if (const SubcontextData* sub = subcontext_of(b); sub != nullptr) {
            flatten(sub->module, out);
        }
    }
}

// Shape is what a walk over a module and the modules of its subcontexts reads: everything about
// every binding that planning reads, the types that provisioning relies on, and where every
// binding stands. Two modules whose walks read the same have the same plans, binding for binding.
//
// It is kept as it is read, not as a hash: types are compared as types. A hash of printed names
// would take two types that print alike for one, and one type that two translation units print
// differently for two.
struct Shape {
    std::vector<std::uint64_t> numbers;
    std::vector<TypeId> types;
    std::vector<Name> names;

    constexpr void number(std::uint64_t value) { numbers.push_back(value); }
    constexpr void type(const TypeId& value) { types.push_back(value); }
    constexpr void key(const Key& value) {
        types.push_back(value.type);
        names.push_back(value.name);
    }
};

constexpr void describe(const Provider& provider, Shape& shape) {
    shape.type(provider.result());
    shape.number(provider.params().size());
    for (const Param& p : provider.params()) {
        shape.key(p.key);
        shape.number(static_cast<std::uint64_t>(p.kind));
    }
}

// describe reads a binding: which definition it is among those of the module (one that two
// modules contain is one definition, at two places), its kind, its key, its condition, the number
// of its defects, the signature of its provider, and for a subcontext its local keys and its
// result. Where the definition stands in its file is not read: planning does not read it either,
// so a module built by other source code of the same shape has the same plan.
constexpr void describe(const Binding& binding, std::int32_t ordinal, Shape& shape) {
    shape.number(static_cast<std::uint64_t>(ordinal));
    shape.number(static_cast<std::uint64_t>(binding.kind()));
    shape.key(binding.key());
    shape.number(binding.tags().size());
    for (const Choice& tag : binding.tags()) {
        shape.type(tag.axis());
        shape.number(static_cast<std::uint64_t>(tag.index()));
    }
    shape.number(binding.defects().size());
    shape.number(binding.has_provider() ? 1 : 0);
    if (binding.has_provider()) {
        describe(binding.provider(), shape);
    }
    const SubcontextData* sub = subcontext_of(binding);
    shape.number(sub != nullptr ? 1 : 0);
    if (sub != nullptr) {
        shape.key(sub->result);
        shape.number(sub->locals.size());
        for (const Key& local : sub->locals) {
            shape.key(local);
        }
        shape.number(sub->extract.has_value() ? 1 : 0);
        if (sub->extract.has_value()) {
            describe(sub->extract->provider(), shape);
        }
    }
}

// describe reads a module: the number of its bindings, then each binding, and after a binding
// that carries the module of a subcontext that module. The numbers say where each module ends.
constexpr void describe(const Module& module, const IndexMap<Binding, BindingIdentityHash>& ordinals, Shape& shape) {
    shape.number(module.bindings().size());
    for (const Binding& b : module.bindings()) {
        describe(b, ordinals.find(b), shape);
        if (const SubcontextData* sub = subcontext_of(b); sub != nullptr) {
            describe(sub->module, ordinals, shape);
        }
    }
}

#if !DICXX_DEFINE_STATIC

}  // namespace detail

}  // namespace dicxx

#include "dicxx/detail/static_plan_classic.hpp"

namespace dicxx {

#else

struct FrozenName {
    const char* text;
    std::size_t size;
};

// FrozenShape is a Shape in static storage.
struct FrozenShape {
    const std::uint64_t* numbers = nullptr;
    std::size_t numbers_size = 0;
    const TypeDescriptor* const* types = nullptr;
    std::size_t types_size = 0;
    const FrozenName* names = nullptr;
    std::size_t names_size = 0;
};

consteval FrozenShape freeze(const Shape& shape) {
    std::vector<const TypeDescriptor*> types;
    for (const TypeId& type : shape.types) {
        types.push_back(TypeAccess::descriptor(type));
    }
    std::vector<FrozenName> names;
    for (const Name& name : shape.names) {
        names.push_back(FrozenName{std::define_static_string(name.view()), name.size()});
    }
    FrozenShape out;
    out.numbers = std::define_static_array(shape.numbers).data();
    out.numbers_size = shape.numbers.size();
    out.types = std::define_static_array(types).data();
    out.types_size = types.size();
    out.names = std::define_static_array(names).data();
    out.names_size = names.size();
    return out;
}

// same reports whether a module that was read now has the shape that was kept.
constexpr bool same(const FrozenShape& kept, const Shape& read) {
    if (kept.numbers_size != read.numbers.size() || kept.types_size != read.types.size() ||
        kept.names_size != read.names.size()) {
        return false;
    }
    for (std::size_t i = 0; i < kept.numbers_size; ++i) {
        if (kept.numbers[i] != read.numbers[i]) {
            return false;
        }
    }
    for (std::size_t i = 0; i < kept.types_size; ++i) {
        if (TypeAccess::restore(kept.types[i]) != read.types[i]) {
            return false;
        }
    }
    for (std::size_t i = 0; i < kept.names_size; ++i) {
        if (std::string_view(kept.names[i].text, kept.names[i].size) != read.names[i].view()) {
            return false;
        }
    }
    return true;
}

consteval FrozenKey freeze(const Key& key) {
    return FrozenKey{TypeAccess::descriptor(key.type), std::define_static_string(key.name.view()), key.name.size()};
}

consteval FrozenKeys freeze(const std::vector<Key>& keys) {
    std::vector<FrozenKey> frozen;
    for (const Key& k : keys) {
        frozen.push_back(freeze(k));
    }
    return FrozenKeys{std::define_static_array(frozen).data(), frozen.size()};
}

consteval FrozenBindings freeze(const std::vector<Binding>& bindings, const IndexMap<Binding, BindingIdentityHash>& ordinals) {
    std::vector<std::int32_t> frozen;
    for (const Binding& b : bindings) {
        frozen.push_back(ordinals.find(b));
    }
    return FrozenBindings{std::define_static_array(frozen).data(), frozen.size()};
}

// freeze appends the tables of a plan, those of its subcontexts first, and returns its position.
consteval std::int32_t freeze(const Plan& plan, const IndexMap<Binding, BindingIdentityHash>& ordinals,
                              std::vector<FrozenPlan>& plans) {
    std::vector<FrozenStep> steps;
    for (const Step& step : plan.steps()) {
        FrozenStep frozen{};
        frozen.key = freeze(step.key);
        frozen.kind = step.kind;
        frozen.binding = step.binding.has_value() ? ordinals.find(*step.binding) : no_binding;
        frozen.modifications = freeze(step.modifications, ordinals);
        frozen.elements = freeze(step.elements, ordinals);
        frozen.dependencies = freeze(step.dependencies);
        frozen.subplan = step.subplan.has_value() ? freeze(*step.subplan, ordinals, plans) : no_subplan;
        steps.push_back(frozen);
    }
    plans.push_back(FrozenPlan{std::define_static_array(steps).data(), steps.size(), freeze(plan.roots())});
    return static_cast<std::int32_t>(plans.size() - 1);
}

constexpr Key thaw(const FrozenKey& key) {
    return Key{TypeAccess::restore(key.type), Name(std::string_view(key.name, key.name_size))};
}

constexpr std::vector<Key> thaw(const FrozenKeys& keys) {
    std::vector<Key> out;
    out.reserve(keys.size);
    for (std::size_t i = 0; i < keys.size; ++i) {
        out.push_back(thaw(keys.data[i]));
    }
    return out;
}

}  // namespace detail

// StaticPlan is the outcome of plan_static: the plan as static data, or the reason why there is
// none.
class StaticPlan {
  public:
    // ok reports whether planning succeeded.
    constexpr bool ok() const noexcept { return ok_; }
    // message is the rendered planning error, and empty when planning succeeded. The compiler does
    // not make the text of a plan: every step names the file of its definition, and rendering
    // them cost a third of the constant evaluation, more under a long path. thaw(module) gives
    // the plan, and its to_string the text, when the program runs.
    constexpr std::string_view message() const noexcept { return std::string_view(message_, message_size_); }

    // thaw joins the plan with a module at run time and gives the Plan that planning that module
    // under the same activation for the same roots gives, without planning.
    //
    // The module must have the shape of the one the plan was made from: the same bindings in the
    // same order and in the same modules of subcontexts, with the same keys, conditions,
    // dependencies, types of what the providers produce, and numbers of defects; and where one
    // definition stood at two places, one definition stands at those two places. The module that
    // the same function builds has it, in every translation unit; so has one that differs only in
    // what its providers do. Any other module is refused. Types are compared as types, not by
    // their names.
    constexpr std::expected<Plan, std::string> thaw(const Module& module) const {
        if (!ok_) {
            return std::unexpected(detail::text(message()));
        }
        detail::IndexMap<Binding, detail::BindingIdentityHash> bindings;
        detail::flatten(module, bindings);
        if (bindings.size() != bindings_) {
            return std::unexpected("the plan was made from a module of " + detail::decimal(bindings_) +
                                   " bindings, this module has " + detail::decimal(bindings.size()));
        }
        detail::Shape shape;
        detail::describe(module, bindings, shape);
        if (!detail::same(shape_, shape)) {
            return std::unexpected("the plan was not made from this module: the bindings differ in their keys, conditions, "
                                   "dependencies or results, or in the modules they stand in");
        }
        std::vector<Choice> choices;
        for (std::size_t i = 0; i < choices_size_; ++i) {
            const detail::FrozenChoice& c = choices_[i];
            choices.push_back(detail::ChoiceAccess::restore(detail::TypeAccess::restore(c.axis), c.descriptor, c.index));
        }
        return thaw_plan(top_, Activation(std::move(choices)), bindings);
    }

  private:
    friend consteval StaticPlan plan_static(const Module& module, const Activation& activation, const std::vector<Key>& roots);

    constexpr std::expected<Plan, std::string> thaw_plan(std::int32_t at, const Activation& activation,
                                                         const detail::IndexMap<Binding, detail::BindingIdentityHash>& bindings) const {
        const detail::FrozenPlan& frozen = plans_[at];
        std::vector<Step> steps;
        steps.reserve(frozen.size);
        for (std::size_t i = 0; i < frozen.size; ++i) {
            const detail::FrozenStep& from = frozen.steps[i];
            Step step;
            step.key = detail::thaw(from.key);
            step.kind = from.kind;
            if (from.binding != detail::no_binding) {
                step.binding = bindings[from.binding];
            }
            for (std::size_t m = 0; m < from.modifications.size; ++m) {
                step.modifications.push_back(bindings[from.modifications.data[m]]);
            }
            for (std::size_t e = 0; e < from.elements.size; ++e) {
                step.elements.push_back(bindings[from.elements.data[e]]);
            }
            step.dependencies = detail::thaw(from.dependencies);
            if (from.subplan != detail::no_subplan) {
                auto subplan = thaw_plan(from.subplan, activation, bindings);
                if (!subplan.has_value()) {
                    return subplan;
                }
                step.subplan = std::move(*subplan);
            }
            steps.push_back(std::move(step));
        }
        return Plan(activation, detail::thaw(frozen.roots), std::move(steps));
    }

    bool ok_ = false;
    const char* message_ = "";
    std::size_t message_size_ = 0;
    const detail::FrozenPlan* plans_ = nullptr;
    std::int32_t top_ = 0;
    const detail::FrozenChoice* choices_ = nullptr;
    std::size_t choices_size_ = 0;
    // the number of different bindings of the module the plan was made from, and its shape
    std::size_t bindings_ = 0;
    detail::FrozenShape shape_;
};

// plan_static plans during constant evaluation. It is given the module, or the constexpr function
// that builds it:
//
//     constexpr dicxx::StaticPlan production = dicxx::plan_static(app, {Repo::prod}, dicxx::roots<Server>());
//     static_assert(production.ok(), production.message());
//
//     auto locator = injector.produce(production.thaw(app()).value());
//
// The plan knows no surroundings: every key must be bound by the module.
consteval StaticPlan plan_static(const Module& module, const Activation& activation, const std::vector<Key>& roots) {
    StaticPlan out;
    const auto planned = plan(module, activation, roots);
    if (!planned.has_value()) {
        const std::string message = planned.error().to_string();
        out.message_ = std::define_static_string(message);
        out.message_size_ = message.size();
        return out;
    }
    detail::IndexMap<Binding, detail::BindingIdentityHash> ordinals;
    detail::flatten(module, ordinals);
    std::vector<detail::FrozenPlan> plans;
    out.top_ = detail::freeze(*planned, ordinals, plans);
    out.plans_ = std::define_static_array(plans).data();
    std::vector<detail::FrozenChoice> choices;
    for (const Choice& c : activation.choices()) {
        choices.push_back(detail::FrozenChoice{detail::TypeAccess::descriptor(c.axis()), detail::ChoiceAccess::descriptor(c), c.index()});
    }
    out.choices_ = std::define_static_array(choices).data();
    out.choices_size_ = choices.size();
    out.bindings_ = ordinals.size();
    detail::Shape shape;
    detail::describe(module, ordinals, shape);
    out.shape_ = detail::freeze(shape);
    out.ok_ = true;
    return out;
}

#endif  // DICXX_DEFINE_STATIC

template <std::invocable MakeModule>
    requires std::convertible_to<std::invoke_result_t<MakeModule>, Module>
consteval StaticPlan plan_static(MakeModule make_module, const Activation& activation, const std::vector<Key>& roots) {
    return plan_static(Module(make_module()), activation, roots);
}

}  // namespace dicxx
