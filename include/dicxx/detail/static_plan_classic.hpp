// A StaticPlan where there is no static storage for its tables: the frontend without static
// reflection, which has no std::define_static_array (P3491).
//
// This header is a part of dicxx/static_plan.hpp, which includes it after what both forms of a
// static plan share (the walk over a module, and its shape). Nothing else includes it.
//
// The other StaticPlan points to tables in static storage. This one keeps in itself what the
// tables hold: numbers, types and the characters of names, each in a table of
// DICXX_STATIC_PLAN_CAPACITY entries, written in one order and read in the same order. The types
// are pointers to the descriptors of the types, which are static objects; nothing in the plan
// points into the plan, so it is a value that a function can return during constant evaluation.
//
// A plan that needs more than the capacity is not made: plan_static then gives a StaticPlan that
// is not ok, and its message says what the plan needs.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/detail/fixed_text.hpp"

// DICXX_STATIC_PLAN_CAPACITY is the number of entries of each of the three tables of a StaticPlan:
// the numbers, the types and the characters of names. A step of a plan takes about six numbers
// and one more for each of its dependencies, a binding of the module about ten; the default holds
// the plan of an application of about 150 components.
#if !defined(DICXX_STATIC_PLAN_CAPACITY)
#define DICXX_STATIC_PLAN_CAPACITY 4096
#endif

namespace dicxx {

namespace detail {

inline constexpr std::size_t static_plan_capacity = DICXX_STATIC_PLAN_CAPACITY;
// static_plan_choices is the number of choices of the activation that a StaticPlan keeps: one per
// axis at most.
inline constexpr std::size_t static_plan_choices = 64;

// PlanRecord is what a static plan keeps, while it is written: without bounds.
struct PlanRecord {
    std::vector<std::uint64_t> numbers;
    std::vector<const TypeDescriptor*> types;
    std::string characters;
    std::vector<const AxisDescriptor*> axes;

    constexpr void number(std::uint64_t value) { numbers.push_back(value); }
    constexpr void type(const TypeId& value) { types.push_back(TypeAccess::descriptor(value)); }
    // a name may contain any character, so its size is written and not a character that ends it
    constexpr void name(std::string_view value) {
        number(value.size());
        characters += value;
    }
    constexpr void key(const Key& value) {
        type(value.type);
        name(value.name.view());
    }
};

// write_shape writes the shape of a module: what `same_shape` compares with the module that a
// plan is joined with.
constexpr void write_shape(const Shape& shape, PlanRecord& out) {
    out.number(shape.numbers.size());
    for (std::uint64_t number : shape.numbers) {
        out.number(number);
    }
    out.number(shape.types.size());
    for (const TypeId& type : shape.types) {
        out.type(type);
    }
    out.number(shape.names.size());
    for (const Name& name : shape.names) {
        out.name(name.view());
    }
}

// write_bindings writes bindings as their ordinals: their positions among the different bindings
// of the module.
constexpr void write_bindings(const std::vector<Binding>& bindings, const IndexMap<Binding, BindingIdentityHash>& ordinals,
                              PlanRecord& out) {
    out.number(bindings.size());
    for (const Binding& binding : bindings) {
        out.number(static_cast<std::uint64_t>(ordinals.find(binding)));
    }
}

// write_plan writes a plan step by step, and the plan of a subcontext inside the step that has it.
constexpr void write_plan(const Plan& plan, const IndexMap<Binding, BindingIdentityHash>& ordinals, PlanRecord& out) {
    out.number(plan.steps().size());
    for (const Step& step : plan.steps()) {
        out.key(step.key);
        out.number(static_cast<std::uint64_t>(step.kind));
        out.number(step.binding.has_value() ? 1 : 0);
        if (step.binding.has_value()) {
            out.number(static_cast<std::uint64_t>(ordinals.find(*step.binding)));
        }
        write_bindings(step.modifications, ordinals, out);
        write_bindings(step.elements, ordinals, out);
        out.number(step.dependencies.size());
        for (const Key& dependency : step.dependencies) {
            out.key(dependency);
        }
        out.number(step.subplan.has_value() ? 1 : 0);
        if (step.subplan.has_value()) {
            write_plan(*step.subplan, ordinals, out);
        }
    }
    out.number(plan.roots().size());
    for (const Key& root : plan.roots()) {
        out.key(root);
    }
}

// PlanTables is a PlanRecord as a value of fixed size.
struct PlanTables {
    std::array<std::uint64_t, static_plan_capacity> numbers{};
    std::array<const TypeDescriptor*, static_plan_capacity> types{};
    std::array<char, static_plan_capacity> characters{};
    std::array<const AxisDescriptor*, static_plan_choices> axes{};
};

// fits reports whether tables of the fixed size hold a record.
constexpr bool fits(const PlanRecord& record) noexcept {
    return record.numbers.size() <= static_plan_capacity && record.types.size() <= static_plan_capacity &&
           record.characters.size() <= static_plan_capacity && record.axes.size() <= static_plan_choices;
}

// too_large says what a plan needs that does not fit.
constexpr std::string too_large(const PlanRecord& record) {
    return "the plan does not fit a StaticPlan: it needs " + decimal(record.numbers.size()) + " numbers, " +
           decimal(record.types.size()) + " types and " + decimal(record.characters.size()) +
           " characters of names, and DICXX_STATIC_PLAN_CAPACITY is " + decimal(static_plan_capacity) +
           " of each (choices of the activation: " + decimal(record.axes.size()) + ", of at most " +
           decimal(static_plan_choices) +
           "). Without static reflection a StaticPlan keeps its tables in itself: define DICXX_STATIC_PLAN_CAPACITY to a "
           "larger number, or plan when the program runs";
}

constexpr PlanTables keep(const PlanRecord& record) {
    PlanTables tables;
    for (std::size_t i = 0; i < record.numbers.size(); ++i) {
        tables.numbers[i] = record.numbers[i];
    }
    for (std::size_t i = 0; i < record.types.size(); ++i) {
        tables.types[i] = record.types[i];
    }
    for (std::size_t i = 0; i < record.characters.size(); ++i) {
        tables.characters[i] = record.characters[i];
    }
    for (std::size_t i = 0; i < record.axes.size(); ++i) {
        tables.axes[i] = record.axes[i];
    }
    return tables;
}

// PlanReader reads tables in the order in which they were written.
class PlanReader {
  public:
    constexpr explicit PlanReader(const PlanTables& tables) noexcept : tables_(tables) {}

    constexpr std::uint64_t number() noexcept { return tables_.numbers[number_at_++]; }
    constexpr std::size_t count() noexcept { return static_cast<std::size_t>(number()); }
    constexpr TypeId type() noexcept { return TypeAccess::restore(tables_.types[type_at_++]); }
    constexpr std::string_view name() noexcept {
        const std::size_t size = count();
        const std::string_view text(tables_.characters.data() + character_at_, size);
        character_at_ += size;
        return text;
    }
    constexpr Key key() {
        const TypeId key_type = type();
        return Key{key_type, Name(name())};
    }
    constexpr std::vector<Key> keys() {
        std::vector<Key> out;
        const std::size_t size = count();
        out.reserve(size);
        for (std::size_t i = 0; i < size; ++i) {
            out.push_back(key());
        }
        return out;
    }
    constexpr const AxisDescriptor* axis(std::size_t at) const noexcept { return tables_.axes[at]; }

  private:
    const PlanTables& tables_;
    std::size_t number_at_ = 0;
    std::size_t type_at_ = 0;
    std::size_t character_at_ = 0;
};

// same_shape reports whether a module that was read now has the shape that was written. It reads
// the whole shape in every case: what follows it in the tables is read after it.
constexpr bool same_shape(PlanReader& kept, const Shape& read) {
    bool same = true;
    const std::size_t numbers = kept.count();
    same = same && numbers == read.numbers.size();
    for (std::size_t i = 0; i < numbers; ++i) {
        const std::uint64_t number = kept.number();
        same = same && i < read.numbers.size() && number == read.numbers[i];
    }
    const std::size_t types = kept.count();
    same = same && types == read.types.size();
    for (std::size_t i = 0; i < types; ++i) {
        const TypeId type = kept.type();
        same = same && i < read.types.size() && type == read.types[i];
    }
    const std::size_t names = kept.count();
    same = same && names == read.names.size();
    for (std::size_t i = 0; i < names; ++i) {
        const std::string_view name = kept.name();
        same = same && i < read.names.size() && name == read.names[i].view();
    }
    return same;
}

// read_bindings joins ordinals with the bindings of a module.
constexpr std::vector<Binding> read_bindings(PlanReader& in, const IndexMap<Binding, BindingIdentityHash>& bindings) {
    std::vector<Binding> out;
    const std::size_t size = in.count();
    out.reserve(size);
    for (std::size_t i = 0; i < size; ++i) {
        out.push_back(bindings[static_cast<std::int32_t>(in.number())]);
    }
    return out;
}

// read_plan reads what write_plan wrote.
constexpr Plan read_plan(PlanReader& in, const Activation& activation, const IndexMap<Binding, BindingIdentityHash>& bindings) {
    std::vector<Step> steps;
    const std::size_t size = in.count();
    steps.reserve(size);
    for (std::size_t i = 0; i < size; ++i) {
        Step step;
        step.key = in.key();
        step.kind = static_cast<StepKind>(in.number());
        if (in.number() != 0) {
            step.binding = bindings[static_cast<std::int32_t>(in.number())];
        }
        step.modifications = read_bindings(in, bindings);
        step.elements = read_bindings(in, bindings);
        step.dependencies = in.keys();
        if (in.number() != 0) {
            step.subplan = read_plan(in, activation, bindings);
        }
        steps.push_back(std::move(step));
    }
    std::vector<Key> roots = in.keys();
    return Plan(activation, std::move(roots), std::move(steps));
}

}  // namespace detail

// StaticPlan is the outcome of plan_static: the plan as data of the program, or the reason why
// there is none.
class StaticPlan {
  public:
    // ok reports whether planning succeeded, and the plan fits the tables.
    constexpr bool ok() const noexcept { return ok_; }
    // message is the rendered planning error, and empty when planning succeeded: the compiler does
    // not make the text of a plan. thaw(module) gives the plan, and its to_string the text, when
    // the program runs. The view is one into this object.
    constexpr std::string_view message() const noexcept { return message_.view(); }

    // thaw joins the plan with a module at run time and gives the Plan that planning that module
    // under the same activation for the same roots gives, without planning. The module must have
    // the shape of the one the plan was made from; dicxx/static_plan.hpp says what that is.
    constexpr std::expected<Plan, std::string> thaw(const Module& module) const {
        if (!ok_) {
            return std::unexpected(detail::text(message()));
        }
        detail::PlanReader in(tables_);
        detail::IndexMap<Binding, detail::BindingIdentityHash> bindings;
        detail::flatten(module, bindings);
        const std::size_t planned_bindings = in.count();
        if (bindings.size() != planned_bindings) {
            return std::unexpected("the plan was made from a module of " + detail::decimal(planned_bindings) +
                                   " bindings, this module has " + detail::decimal(bindings.size()));
        }
        detail::Shape shape;
        detail::describe(module, bindings, shape);
        if (!detail::same_shape(in, shape)) {
            return std::unexpected("the plan was not made from this module: the bindings differ in their keys, conditions, "
                                   "dependencies or results, or in the modules they stand in");
        }
        std::vector<Choice> choices;
        const std::size_t chosen = in.count();
        choices.reserve(chosen);
        for (std::size_t i = 0; i < chosen; ++i) {
            const TypeId axis = in.type();
            choices.push_back(detail::ChoiceAccess::restore(axis, in.axis(i), static_cast<std::int32_t>(in.number())));
        }
        return detail::read_plan(in, Activation(std::move(choices)), bindings);
    }

  private:
    friend consteval StaticPlan plan_static(const Module& module, const Activation& activation, const std::vector<Key>& roots);

    bool ok_ = false;
    detail::StaticText message_;
    detail::PlanTables tables_;
};

// plan_static plans during constant evaluation; dicxx/static_plan.hpp says how it is used.
consteval StaticPlan plan_static(const Module& module, const Activation& activation, const std::vector<Key>& roots) {
    StaticPlan out;
    const auto planned = plan(module, activation, roots);
    if (!planned.has_value()) {
        out.message_ = detail::static_text(planned.error().to_string());
        return out;
    }
    detail::IndexMap<Binding, detail::BindingIdentityHash> ordinals;
    detail::flatten(module, ordinals);
    detail::PlanRecord record;
    // in the order in which thaw reads: the number of bindings, the shape, the activation, the plan
    record.number(ordinals.size());
    detail::Shape shape;
    detail::describe(module, ordinals, shape);
    detail::write_shape(shape, record);
    record.number(activation.choices().size());
    for (const Choice& choice : activation.choices()) {
        record.type(choice.axis());
        record.axes.push_back(detail::ChoiceAccess::descriptor(choice));
        record.number(static_cast<std::uint64_t>(choice.index()));
    }
    detail::write_plan(*planned, ordinals, record);
    if (!detail::fits(record)) {
        out.message_ = detail::static_text(detail::too_large(record));
        return out;
    }
    out.tables_ = detail::keep(record);
    out.ok_ = true;
    return out;
}

}  // namespace dicxx
