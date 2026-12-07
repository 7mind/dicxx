// StaticPlan: a plan that the compiler made.
//
// Planning is constexpr, so a program can have the plan of an assembly computed during constant
// evaluation: that planning succeeds is then checked by the compiler, and the plan is static data
// of the program. At run time nothing is solved: the plan is joined with the module, whose
// bindings carry the code that makes the components.
#pragma once

#include <cstdint>
#include <expected>
#include <meta>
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

constexpr std::uint64_t mix_shape(std::uint64_t hash, std::uint64_t value) noexcept {
    return (hash ^ value) * 0x9E3779B97F4A7C15ULL;
}

constexpr std::uint64_t shape_of(const Provider& provider, std::uint64_t hash) {
    hash = mix_shape(hash, provider.result().hash());
    hash = mix_shape(hash, provider.params().size());
    for (const Param& p : provider.params()) {
        hash = mix_shape(hash, p.key.hash());
    }
    return hash;
}

// shape_of is a hash of everything about a binding that planning reads, and of the types that
// provisioning relies on: the kind, the key, the place of the definition in its file, the
// condition, the signature of the provider, and for a subcontext its local keys and its result.
// Two modules whose bindings have the same shapes in the same order have the same plans.
constexpr std::uint64_t shape_of(const Binding& binding) {
    std::uint64_t hash = binding.identity_hash();
    hash = mix_shape(hash, binding.tags().size());
    for (const Choice& tag : binding.tags()) {
        hash = mix_shape(hash, tag.axis().hash());
        hash = mix_shape(hash, static_cast<std::uint64_t>(tag.index()));
    }
    hash = mix_shape(hash, binding.defects().size());
    if (binding.has_provider()) {
        hash = shape_of(binding.provider(), hash);
    }
    if (const SubcontextData* sub = subcontext_of(binding); sub != nullptr) {
        hash = mix_shape(hash, sub->result.hash());
        hash = mix_shape(hash, sub->locals.size());
        for (const Key& local : sub->locals) {
            hash = mix_shape(hash, local.hash());
        }
        if (sub->extract.has_value()) {
            hash = shape_of(sub->extract->provider(), hash);
        }
    }
    return hash;
}

// shape_of a module is a hash of the shapes of its bindings in their order, and of where each
// stands: the module of a subcontext is hashed inside marks, at the binding that carries it. A
// binding that two modules contain counts in both.
constexpr std::uint64_t shape_of(const Module& module, std::uint64_t hash) {
    constexpr std::uint64_t scope_begins = 0x5C0FEB16;
    constexpr std::uint64_t scope_ends = 0x5C0FEE4D;
    hash = mix_shape(hash, module.bindings().size());
    for (const Binding& b : module.bindings()) {
        hash = mix_shape(hash, shape_of(b));
        if (const SubcontextData* sub = subcontext_of(b); sub != nullptr) {
            hash = mix_shape(hash, scope_begins);
            hash = shape_of(sub->module, hash);
            hash = mix_shape(hash, scope_ends);
        }
    }
    return hash;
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
    // message is the rendered plan, or the rendered planning error.
    constexpr std::string_view message() const noexcept { return std::string_view(message_, message_size_); }

    // thaw joins the plan with a module at run time and gives the Plan that planning that module
    // under the same activation for the same roots gives, without planning.
    //
    // The module must have the shape of the one the plan was made from: the same bindings in the
    // same order and in the same modules of subcontexts, with the same keys, conditions,
    // dependencies, types of what the providers produce, and numbers of defects. The module that
    // the same function builds has it; so has one that differs only in what its providers do. Any
    // other module is refused.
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
        if (detail::shape_of(module, 0) != shape_) {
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
    std::uint64_t shape_ = 0;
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
    const std::string message = planned.has_value() ? planned->to_string() : planned.error().to_string();
    out.message_ = std::define_static_string(message);
    out.message_size_ = message.size();
    if (!planned.has_value()) {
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
    out.shape_ = detail::shape_of(module, 0);
    out.ok_ = true;
    return out;
}

template <std::invocable MakeModule>
    requires std::convertible_to<std::invoke_result_t<MakeModule>, Module>
consteval StaticPlan plan_static(MakeModule make_module, const Activation& activation, const std::vector<Key>& roots) {
    return plan_static(Module(make_module()), activation, roots);
}

}  // namespace dicxx
