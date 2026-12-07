// Axes, choices and activations.
//
// An axis is a dimension in which the assemblies of an application differ, such as the kind of
// repository (production or dummy) or the outside world (real or mocked). In C++ an axis is an
// enumeration and its choices are the enumerators:
//
//     enum class Repo { prod, dummy };
//
//     make<Repository>().tagged(Repo::prod).from<Postgres>()
//     Activation{Repo::prod}
//
// The list of choices is closed by the language, and the verifier relies on it: a choice that no
// binding mentions is still a configuration. The axis and its choices are named by their
// identifiers; dicxx::named on the enumeration or on an enumerator gives another name:
//
//     enum class [[=dicxx::named("repo")]] Repo { prod, dummy [[=dicxx::named("fake")]] };
//
// Choices are printed as "axis:choice, axis:choice", so such a name must not contain a colon, a
// comma or whitespace; an enumeration with such a name does not compile as an axis. Two
// enumerations with one axis name cannot be told apart in what is printed: using both is a
// definition error, reported at the declaration of the second.
#pragma once

#include <algorithm>
#include <cstdint>
#include <meta>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "dicxx/annotations.hpp"
#include "dicxx/detail/reflect.hpp"
#include "dicxx/detail/text.hpp"
#include "dicxx/type_id.hpp"

namespace dicxx {

namespace detail {

// AxisDescriptor is the one static object that describes an enumeration as an axis.
struct AxisDescriptor {
    const char* name;
    // the names of the choices in the order of the enumerators
    std::span<const char* const> choices;
    // where the enumeration is declared
    std::source_location declared;
};

consteval const char* declared_name(std::meta::info entity) {
    const char* annotated = name_annotation(entity);
    return annotated[0] != '\0' ? annotated : std::define_static_string(std::meta::identifier_of(entity));
}

template <class E> consteval AxisDescriptor describe_axis() {
    std::vector<const char*> choices;
    for (std::meta::info enumerator : std::meta::enumerators_of(^^E)) {
        choices.push_back(declared_name(enumerator));
    }
    return AxisDescriptor{declared_name(^^E), std::define_static_array(choices), std::meta::source_location_of(^^E)};
}

template <class E> inline constexpr AxisDescriptor axis_descriptor = describe_axis<E>();

// no_axis_descriptor stands in where there is no axis, so that a pointer to a descriptor is never
// null and never has to be compared (see TypeId for why it must not be).
inline constexpr AxisDescriptor no_axis_descriptor{"", {}, {}};

struct ChoiceAccess;

template <class E> consteval std::span<const E> enumerator_values() {
    std::vector<E> values;
    for (std::meta::info enumerator : std::meta::enumerators_of(^^E)) {
        values.push_back(std::meta::extract<E>(enumerator));
    }
    return std::define_static_array(values);
}

template <class E> inline constexpr std::span<const E> axis_values = enumerator_values<E>();

// usable_axis reports whether the enumerators of E can serve as choices: there is at least one,
// their values differ, and so do their names.
template <class E> consteval bool usable_axis() {
    const std::span<const E> values = axis_values<E>;
    const AxisDescriptor& descriptor = axis_descriptor<E>;
    if (values.empty()) {
        return false;
    }
    for (std::size_t i = 0; i < values.size(); ++i) {
        for (std::size_t j = i + 1; j < values.size(); ++j) {
            if (values[i] == values[j] || std::string_view(descriptor.choices[i]) == std::string_view(descriptor.choices[j])) {
                return false;
            }
        }
    }
    return true;
}

// separates reports whether a character separates axes and choices in what is printed and read,
// "axis:choice, axis:choice": a colon, a comma, or whitespace.
constexpr bool separates(char c) {
    return c == ':' || c == ',' || c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r';
}

// plain_names reports whether the names of E as an axis can be told apart in what is printed:
// neither the name of the axis nor the name of a choice has a character that separates. An
// identifier never has one; a name that dicxx::named gives can.
template <class E> consteval bool plain_names() {
    const AxisDescriptor& descriptor = axis_descriptor<E>;
    const auto plain = [](std::string_view name) { return std::ranges::none_of(name, separates); };
    return plain(descriptor.name) && std::ranges::all_of(descriptor.choices, plain);
}

}  // namespace detail

// axis is satisfied by the types that can be axes: enumerations.
template <class E>
concept axis = std::is_enum_v<E> && !std::is_const_v<E> && !std::is_volatile_v<E>;

// Choice is one choice on one axis. Its default value is not a choice.
class Choice {
  public:
    // not_a_choice is the index of a value that is not an enumerator of its axis.
    static constexpr std::int32_t not_a_choice = -1;

    constexpr Choice() noexcept = default;

    // An enumerator converts to its choice, so that tagged(Repo::prod) and Activation{Repo::prod}
    // read as they should.
    template <axis E> constexpr Choice(E value) noexcept : axis_(type_id<E>()), descriptor_(&detail::axis_descriptor<E>) {
        static_assert(detail::usable_axis<E>(),
                      "dicxx: an enumeration that serves as an axis needs at least one enumerator, and its "
                      "enumerators need different values and different names");
        static_assert(detail::plain_names<E>(),
                      "dicxx: the name of an axis and the names of its choices must not contain ':', ',' or "
                      "whitespace: choices are printed as \"axis:choice, axis:choice\"");
        const std::span<const E> values = detail::axis_values<E>;
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (values[i] == value) {
                index_ = static_cast<std::int32_t>(i);
            }
        }
    }

    // axis returns the identity of the axis: the enumeration.
    constexpr TypeId axis() const noexcept { return axis_; }
    // index is the position of the choice among the choices of its axis, or not_a_choice.
    constexpr std::int32_t index() const noexcept { return index_; }
    constexpr bool valid() const noexcept { return static_cast<bool>(axis_) && index_ != not_a_choice; }

    constexpr std::string_view axis_name() const noexcept { return std::string_view(descriptor_->name); }
    // axis_origin is where the enumeration of the axis is declared: what a report about the axis
    // itself points at.
    constexpr const std::source_location& axis_origin() const noexcept { return descriptor_->declared; }
    // choice_names lists the names of all choices of the axis, in the order of the enumerators.
    constexpr std::span<const char* const> choice_names() const noexcept { return descriptor_->choices; }
    constexpr std::string_view name() const noexcept {
        return valid() ? std::string_view(descriptor_->choices[static_cast<std::size_t>(index_)]) : std::string_view("?");
    }

    // to_string renders the choice as "axis:choice".
    constexpr std::string to_string() const {
        std::string out = detail::text(axis_name());
        out += ':';
        out += detail::text(name());
        return out;
    }

    // with_index returns another choice of the same axis. An index that the axis has no choice for
    // gives what a value that is not an enumerator gives: no choice, which is reported where it is
    // used.
    constexpr Choice with_index(std::int32_t index) const noexcept {
        Choice out = *this;
        const bool inside = index >= 0 && static_cast<std::size_t>(index) < descriptor_->choices.size();
        out.index_ = inside ? index : not_a_choice;
        return out;
    }

    friend constexpr bool operator==(const Choice& a, const Choice& b) noexcept {
        return a.axis_ == b.axis_ && a.index_ == b.index_;
    }

  private:
    friend struct detail::ChoiceAccess;

    TypeId axis_;
    const detail::AxisDescriptor* descriptor_ = &detail::no_axis_descriptor;
    std::int32_t index_ = not_a_choice;
};

namespace detail {

// ChoiceAccess converts between a Choice and its parts, for tables that are computed during
// constant evaluation and read at run time.
struct ChoiceAccess {
    static constexpr const AxisDescriptor* descriptor(const Choice& choice) noexcept { return choice.descriptor_; }
    static constexpr Choice restore(TypeId axis, const AxisDescriptor* descriptor, std::int32_t index) noexcept {
        Choice out;
        out.axis_ = axis;
        out.descriptor_ = descriptor;
        out.index_ = index;
        return out;
    }
};

}  // namespace detail

namespace detail {

// describe_choices renders a conjunction of choices as "axis:choice, axis:choice", sorted.
constexpr std::string describe_choices(const std::vector<Choice>& choices) {
    std::vector<std::string> parts;
    parts.reserve(choices.size());
    for (const Choice& c : choices) {
        parts.push_back(c.to_string());
    }
    std::ranges::sort(parts);
    return join(parts, ", ");
}

// check_choices reports what is wrong with a conjunction of choices: a value that is not an
// enumerator, or two different choices of one axis.
constexpr std::vector<std::string> check_choices(const std::vector<Choice>& choices) {
    std::vector<std::string> defects;
    for (std::size_t i = 0; i < choices.size(); ++i) {
        const Choice& c = choices[i];
        if (!c.axis()) {
            defects.push_back("the default Choice is not a choice of any axis");
            continue;
        }
        if (!c.valid()) {
            defects.push_back("a value that is not an enumerator was given as a choice of the axis \"" + text(c.axis_name()) + "\"");
            continue;
        }
        // against the choice that the axis had so far: the latest one before this
        for (std::size_t j = i; j-- > 0;) {
            if (choices[j].axis() != c.axis() || !choices[j].valid()) {
                continue;
            }
            if (choices[j].index() != c.index()) {
                defects.push_back("two choices of the axis \"" + text(c.axis_name()) + "\": \"" + text(choices[j].name()) +
                                  "\" and \"" + text(c.name()) + "\"");
            }
            break;
        }
    }
    return defects;
}

// unique_choices copies choices without exact repetitions, keeping the order.
constexpr std::vector<Choice> unique_choices(const std::vector<Choice>& choices) {
    std::vector<Choice> out;
    for (const Choice& c : choices) {
        if (std::ranges::find(out, c) == out.end()) {
            out.push_back(c);
        }
    }
    return out;
}

}  // namespace detail

// Activation selects choices on some or all axes. An axis without a choice stays open: planning
// under such a partial activation succeeds as long as no decision depends on the open axis, see
// docs/activation-semantics.md.
//
// Two different choices of one axis are a contradiction, which is reported when the activation is
// used.
class Activation {
  public:
    constexpr Activation() = default;
    constexpr Activation(std::initializer_list<Choice> choices) : choices_(choices) {}
    constexpr explicit Activation(std::vector<Choice> choices) : choices_(std::move(choices)) {}

    // with returns the activation with a further choice; the choice of an axis that already has
    // one replaces it.
    constexpr Activation with(Choice choice) const {
        std::vector<Choice> out;
        for (const Choice& c : choices_) {
            if (c.axis() != choice.axis()) {
                out.push_back(c);
            }
        }
        out.push_back(choice);
        return Activation(std::move(out));
    }

    constexpr const std::vector<Choice>& choices() const noexcept { return choices_; }

    // to_string renders the activation as "axis:choice, axis:choice", or "(empty)".
    constexpr std::string to_string() const { return choices_.empty() ? std::string("(empty)") : detail::describe_choices(choices_); }

    constexpr bool operator==(const Activation&) const = default;

  private:
    std::vector<Choice> choices_;
};

}  // namespace dicxx
