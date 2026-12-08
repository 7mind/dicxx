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
//
// Where an annotation cannot be written (with a compiler without static reflection) or is not
// wanted, the enumeration says the same with a function that is declared beside it, see
// AxisDeclaration:
//
//     constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo").choice(Repo::dummy, "fake"); }
//
// Without static reflection the enumerators are those that are found among the values from
// DICXX_ENUMERATOR_MIN to DICXX_ENUMERATOR_MAX (detail/reflect_classic.hpp), and the choices stand
// in the order of their values, not of their declaration.
#pragma once

#include "dicxx/version.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#if DICXX_REFLECTION
#include <meta>
#endif
#include <optional>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "dicxx/annotations.hpp"
#include "dicxx/detail/reflect.hpp"
#include "dicxx/detail/text.hpp"
#include "dicxx/position.hpp"
#include "dicxx/type_id.hpp"

namespace dicxx {

namespace detail {

// AxisDeclarationEntry is what an AxisDeclaration says about one enumerator.
template <class E> struct AxisDeclarationEntry {
    E value;
    // name is the name of the choice, when named says that it was given one.
    const char* name;
    bool named;
    // choice is false for an enumerator that is no choice.
    bool choice;
};

}  // namespace detail

// AxisDeclaration<E> is what an enumeration says about itself as an axis without annotations:
// another name for the axis, other names for choices, and the enumerators that are no choices.
// The library finds it as the result of a function dicxx_axis that takes the enumeration and is
// declared in its namespace, before the enumeration is first used as an axis:
//
//     enum class Repo { prod, dummy, count };
//
//     constexpr auto dicxx_axis(Repo) {
//         return dicxx::AxisDeclaration<Repo>().named("repo").choice(Repo::dummy, "fake").no_choice(Repo::count);
//     }
//
// It is read by both frontends, and comes before what annotations say. A text that is given to
// it must be in static storage: a literal. Every member function returns a new declaration.
template <class E, std::size_t Entries = 0> class AxisDeclaration {
    static_assert(std::is_enum_v<E>, "dicxx: an axis is an enumeration");

  public:
    // Entry is what the declaration says about one enumerator.
    using Entry = detail::AxisDeclarationEntry<E>;

    // The position of the declaration stands in for that of the enumeration where the latter is
    // not known: without static reflection.
    constexpr AxisDeclaration(std::source_location where = std::source_location::current()) noexcept
        requires(Entries == 0)
        : declared_(where) {}

    // named gives the axis a name that is not the identifier of the enumeration. The name must
    // not be empty, as that of dicxx::named.
    constexpr AxisDeclaration named(const char* axis_name) const noexcept {
        AxisDeclaration out = *this;
        out.name_ = axis_name;
        out.named_ = true;
        return out;
    }

    // choice gives the choice of an enumerator a name that is not its identifier, and not empty.
    constexpr AxisDeclaration<E, Entries + 1> choice(E value, const char* choice_name) const noexcept {
        return with(Entry{value, choice_name, true, true});
    }

    // no_choice keeps an enumerator out of the choices of the axis, as dicxx::no_choice does.
    constexpr AxisDeclaration<E, Entries + 1> no_choice(E value) const noexcept {
        return with(Entry{value, "", false, false});
    }

    // has_name says whether the axis was given a name, and name is that name.
    constexpr bool has_name() const noexcept { return named_; }
    constexpr const char* name() const noexcept { return name_; }
    constexpr const std::array<Entry, Entries>& entries() const noexcept { return entries_; }
    constexpr const Position& declared() const noexcept { return declared_; }

  private:
    template <class, std::size_t> friend class AxisDeclaration;

    constexpr AxisDeclaration(const char* axis_name, bool named, const std::array<Entry, Entries>& entries,
                              const Position& declared) noexcept
        : name_(axis_name), named_(named), entries_(entries), declared_(declared) {}

    constexpr AxisDeclaration<E, Entries + 1> with(const Entry& entry) const noexcept {
        std::array<Entry, Entries + 1> entries{};
        for (std::size_t i = 0; i < Entries; ++i) {
            entries[i] = entries_[i];
        }
        entries[Entries] = entry;
        return AxisDeclaration<E, Entries + 1>(name_, named_, entries, declared_);
    }

    const char* name_ = "";
    bool named_ = false;
    std::array<Entry, Entries> entries_{};
    Position declared_;
};

namespace detail {

// AxisDescriptor is the one static object that describes an enumeration as an axis.
struct AxisDescriptor {
    const char* name;
    // the names of the choices in the order of the enumerators
    std::span<const char* const> choices;
    // where the enumeration is declared
    Position declared;
};

// declares_axis holds for an enumeration with a function dicxx_axis, see AxisDeclaration.
template <class E>
concept declares_axis = requires { dicxx_axis(E{}); };

template <class E>
    requires declares_axis<E>
inline constexpr auto axis_declaration = dicxx_axis(E{});

// DeclaredEnumerator is what the AxisDeclaration of an enumeration says about one of its values.
struct DeclaredEnumerator {
    // the name of the choice, when named says that it was given one
    const char* name = "";
    bool named = false;
    bool choice = true;
};

template <class E> constexpr DeclaredEnumerator declared_enumerator([[maybe_unused]] E value) noexcept {
    DeclaredEnumerator out;
    if constexpr (declares_axis<E>) {
        for (const auto& entry : axis_declaration<E>.entries()) {
            if (entry.value == value) {
                out.choice = out.choice && entry.choice;
                if (entry.named) {
                    out.name = entry.name;
                    out.named = true;
                }
            }
        }
    }
    return out;
}

// declaration_names reports whether the names that the AxisDeclaration of an enumeration gives,
// if it has one, are not empty.
template <class E> consteval bool declaration_names() {
    if constexpr (declares_axis<E>) {
        if (axis_declaration<E>.has_name() && axis_declaration<E>.name()[0] == '\0') {
            return false;
        }
        for (const auto& entry : axis_declaration<E>.entries()) {
            if (entry.named && entry.name[0] == '\0') {
                return false;
            }
        }
    }
    return true;
}

// declaration_fits reports whether the AxisDeclaration of an enumeration, if it has one, speaks
// of its enumerators only.
template <class E> consteval bool declaration_fits() {
    if constexpr (declares_axis<E>) {
        for (const auto& entry : axis_declaration<E>.entries()) {
            bool found = false;
            for (E value : enumerators<E>.values) {
                found = found || value == entry.value;
            }
            if (!found) {
                return false;
            }
        }
    }
    return true;
}

#if DICXX_REFLECTION

consteval const char* declared_name(std::meta::info entity) {
    const char* annotated = name_annotation(entity);
    return annotated[0] != '\0' ? annotated : std::define_static_string(std::meta::identifier_of(entity));
}

// is_choice reports whether an enumerator is a choice of its axis: every one is, unless it is
// annotated with dicxx::no_choice.
consteval bool is_choice(std::meta::info enumerator) {
    return std::meta::annotations_of_with_type(enumerator, ^^::dicxx::no_choice_t).empty();
}

// What the AxisDeclaration of an enumeration says comes before its annotations.
template <class E> consteval bool is_choice_of(std::meta::info enumerator) {
    return declared_enumerator(std::meta::extract<E>(enumerator)).choice && is_choice(enumerator);
}

template <class E> consteval const char* choice_name_of(std::meta::info enumerator) {
    const DeclaredEnumerator declared = declared_enumerator(std::meta::extract<E>(enumerator));
    return declared.named ? std::define_static_string(std::string_view(declared.name)) : declared_name(enumerator);
}

template <class E> consteval const char* axis_name_of() {
    if constexpr (declares_axis<E>) {
        if (axis_declaration<E>.has_name()) {
            return std::define_static_string(std::string_view(axis_declaration<E>.name()));
        }
    }
    return declared_name(^^E);
}

template <class E> consteval AxisDescriptor describe_axis() {
    std::vector<const char*> choices;
    for (std::meta::info enumerator : std::meta::enumerators_of(^^E)) {
        if (is_choice_of<E>(enumerator)) {
            choices.push_back(choice_name_of<E>(enumerator));
        }
    }
    // the place as plain data: see Position for why no std::source_location is kept here
    const std::source_location where = std::meta::source_location_of(^^E);
    return AxisDescriptor{axis_name_of<E>(), std::define_static_array(choices),
                          Position(std::define_static_string(std::string_view(where.file_name())), where.line(), where.column())};
}

#else

// Without static reflection the enumerators are those of detail::enumerators, the name of the
// axis is the last part of the printed name of the enumeration, and the place of its declaration
// is not known: that of its AxisDeclaration stands in when it has one.

template <class E, bool Choices> consteval std::size_t count_values() {
    std::size_t count = 0;
    for (E value : enumerators<E>.values) {
        count += declared_enumerator(value).choice == Choices ? 1 : 0;
    }
    return count;
}

// The tables that follow have their number of entries as an argument of their own: it follows
// what the compiler prints for the values of the enumeration, and nothing has a size that a
// translation unit decides for the others (see detail/printed.hpp).
template <class E, bool Choices, std::size_t N> consteval std::array<E, N> select_values() {
    std::array<E, N> values{};
    std::size_t at = 0;
    for (E value : enumerators<E>.values) {
        if (declared_enumerator(value).choice == Choices) {
            values[at++] = value;
        }
    }
    return values;
}
template <class E, bool Choices, std::size_t N>
inline constexpr std::array<E, N> selected_values = select_values<E, Choices, N>();

template <class E, std::size_t N> consteval std::array<const char*, N> name_choices() {
    std::array<const char*, N> names{};
    std::size_t at = 0;
    for (std::size_t i = 0; i < enumerators<E>.values.size(); ++i) {
        const DeclaredEnumerator declared = declared_enumerator(enumerators<E>.values[i]);
        if (declared.choice) {
            names[at++] = declared.named ? declared.name : enumerators<E>.names[i];
        }
    }
    return names;
}
template <class E, std::size_t N> inline constexpr std::array<const char*, N> axis_choice_names = name_choices<E, N>();

template <class E> consteval AxisDescriptor describe_axis() {
    const char* name = type_identifier<E>();
    Position declared;
    if constexpr (declares_axis<E>) {
        if (axis_declaration<E>.has_name()) {
            name = axis_declaration<E>.name();
        }
        declared = axis_declaration<E>.declared();
    }
    return AxisDescriptor{name, std::span<const char* const>(axis_choice_names<E, count_values<E, true>()>), declared};
}

// enumerator_values lists the values of the enumerators that are choices, or of those that are
// not.
template <class E> consteval std::span<const E> enumerator_values(bool choices) {
    return choices ? std::span<const E>(selected_values<E, true, count_values<E, true>()>)
                   : std::span<const E>(selected_values<E, false, count_values<E, false>()>);
}

#endif

template <class E> inline constexpr AxisDescriptor axis_descriptor = describe_axis<E>();

// no_axis_descriptor stands in where there is no axis, so that a pointer to a descriptor is never
// null and never has to be compared (see TypeId for why it must not be).
inline constexpr AxisDescriptor no_axis_descriptor{"", {}, {}};

struct ChoiceAccess;

#if DICXX_REFLECTION
// enumerator_values lists the values of the enumerators that are choices, or of those that are
// not.
template <class E> consteval std::span<const E> enumerator_values(bool choices) {
    std::vector<E> values;
    for (std::meta::info enumerator : std::meta::enumerators_of(^^E)) {
        if (is_choice_of<E>(enumerator) == choices) {
            values.push_back(std::meta::extract<E>(enumerator));
        }
    }
    return std::define_static_array(values);
}
#endif

template <class E> inline constexpr std::span<const E> axis_values = enumerator_values<E>(true);
template <class E> inline constexpr std::span<const E> excluded_values = enumerator_values<E>(false);

// usable_axis reports whether the enumerators of E can serve as choices: at least one is a choice,
// and the choices have different values and different names.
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
    // excluded_choice is the index of an enumerator that dicxx::no_choice keeps out of the axis.
    static constexpr std::int32_t excluded_choice = -2;

    constexpr Choice() noexcept = default;

    // An enumerator converts to its choice, so that tagged(Repo::prod) and Activation{Repo::prod}
    // read as they should.
    template <axis E> constexpr Choice(E value) noexcept : axis_(type_id<E>()), descriptor_(&detail::axis_descriptor<E>) {
        static_assert(detail::declaration_names<E>(),
                      "dicxx: a name that the AxisDeclaration of an enumeration gives (dicxx_axis) must not be empty");
        static_assert(detail::usable_axis<E>(),
                      "dicxx: an enumeration that serves as an axis needs at least one enumerator that is a choice, "
                      "and its choices need different values and different names");
        static_assert(detail::plain_names<E>(),
                      "dicxx: the name of an axis and the names of its choices must not contain ':', ',' or "
                      "whitespace: choices are printed as \"axis:choice, axis:choice\"");
#if DICXX_REFLECTION
        static_assert(detail::declaration_fits<E>(),
                      "dicxx: the AxisDeclaration of an enumeration (dicxx_axis) must speak of its enumerators only");
#else
        static_assert(detail::declaration_fits<E>(),
                      "dicxx: the AxisDeclaration of an enumeration (dicxx_axis) must speak of its enumerators only; "
                      "without static reflection those are the ones with a value from DICXX_ENUMERATOR_MIN to "
                      "DICXX_ENUMERATOR_MAX");
#endif
        const std::span<const E> values = detail::axis_values<E>;
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (values[i] == value) {
                index_ = static_cast<std::int32_t>(i);
            }
        }
        if (index_ == not_a_choice && std::ranges::contains(detail::excluded_values<E>, value)) {
            index_ = excluded_choice;
        }
    }

    // axis returns the identity of the axis: the enumeration.
    constexpr TypeId axis() const noexcept { return axis_; }
    // index is the position of the choice among the choices of its axis, or not_a_choice.
    constexpr std::int32_t index() const noexcept { return index_; }
    constexpr bool valid() const noexcept { return static_cast<bool>(axis_) && index_ >= 0; }

    constexpr std::string_view axis_name() const noexcept { return std::string_view(descriptor_->name); }
    // axis_origin is where the enumeration of the axis is declared: what a report about the axis
    // itself points at.
    constexpr const Position& axis_origin() const noexcept { return descriptor_->declared; }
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

// empty_activation_text is what an activation without a choice prints as, and reads back from.
inline constexpr std::string_view empty_activation_text = "(empty)";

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
            defects.push_back((c.index() == Choice::excluded_choice ? std::string("an enumerator that is marked dicxx::no_choice")
                                                                    : std::string("a value that is not an enumerator")) +
                              " was given as a choice of the axis \"" + text(c.axis_name()) + "\"");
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

// Axis<E> names an enumeration as an axis, for code that would rather say so than rely on the
// conversion of an enumerator to its choice:
//
//     inline constexpr dicxx::Axis<Repo> repo;
//
//     make<Repository>().tagged(repo.is(Repo::prod)).from<Postgres>()
//
// repo.is(Repo::prod) and Repo::prod are the same choice.
template <axis E> struct Axis {
    constexpr Choice is(E value) const noexcept { return Choice(value); }

    constexpr std::string_view name() const noexcept { return std::string_view(detail::axis_descriptor<E>.name); }
    // choice_names lists the names of the choices in the order of the enumerators.
    constexpr std::span<const char* const> choice_names() const noexcept { return detail::axis_descriptor<E>.choices; }
    // choices lists the choices in the order of the enumerators.
    constexpr std::vector<Choice> choices() const {
        std::vector<Choice> out;
        for (E value : detail::axis_values<E>) {
            out.push_back(Choice(value));
        }
        return out;
    }
    // parse returns the choice with the given name, if the axis has one.
    constexpr std::optional<Choice> parse(std::string_view choice_name) const {
        const std::span<const E> values = detail::axis_values<E>;
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (std::string_view(choice_names()[i]) == choice_name) {
                return Choice(values[i]);
            }
        }
        return std::nullopt;
    }
};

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
    constexpr std::string to_string() const {
        return choices_.empty() ? detail::text(detail::empty_activation_text) : detail::describe_choices(choices_);
    }

    constexpr bool operator==(const Activation&) const = default;

  private:
    std::vector<Choice> choices_;
};

namespace detail {

// AxisReader reads the choices of one axis by name, without knowing its enumeration.
struct AxisReader {
    TypeId type;
    std::string_view name;
    std::span<const char* const> choices;
    std::optional<Choice> (*parse)(std::string_view choice_name);
};

template <axis E> constexpr AxisReader reader_of() {
    return AxisReader{type_id<E>(), Axis<E>().name(), Axis<E>().choice_names(),
                      [](std::string_view choice_name) { return Axis<E>().parse(choice_name); }};
}

// trimmed removes the blanks and commas around a text: what separates the items of an activation.
constexpr std::string_view trimmed(std::string_view input) {
    while (!input.empty() && separates(input.front()) && input.front() != ':') {
        input.remove_prefix(1);
    }
    while (!input.empty() && separates(input.back()) && input.back() != ':') {
        input.remove_suffix(1);
    }
    return input;
}

constexpr std::string quoted(std::string_view word) { return "\"" + text(word) + "\""; }

// read_activation reads "axis:choice, axis:choice" over the given axes.
constexpr std::expected<Activation, std::string> read_activation(std::string_view input, const std::vector<AxisReader>& axes) {
    // two axes of one name could not be told apart in the text
    for (std::size_t i = 0; i < axes.size(); ++i) {
        for (std::size_t j = i + 1; j < axes.size(); ++j) {
            if (axes[i].name == axes[j].name && axes[i].type != axes[j].type) {
                return std::unexpected("the axis name " + quoted(axes[i].name) + " is used by two enumerations: " +
                                       text(axes[i].type.name()) + " and " + text(axes[j].type.name()));
            }
        }
    }
    // what the empty activation prints as
    if (trimmed(input) == empty_activation_text) {
        return Activation();
    }
    std::vector<Choice> choices;
    std::size_t at = 0;
    while (at < input.size()) {
        // an item ends at a comma or at whitespace
        if (separates(input[at]) && input[at] != ':') {
            ++at;
            continue;
        }
        std::size_t end = at;
        while (end < input.size() && (!separates(input[end]) || input[end] == ':')) {
            ++end;
        }
        const std::string_view item = input.substr(at, end - at);
        at = end;
        const std::size_t colon = std::ranges::find(item, ':') - item.begin();
        const std::string_view axis_name = item.substr(0, colon);
        const std::string_view choice_name = colon < item.size() ? item.substr(colon + 1) : std::string_view();
        if (axis_name.empty() || choice_name.empty() || std::ranges::contains(choice_name, ':')) {
            return std::unexpected(quoted(item) + " is not of the form axis:choice");
        }
        const auto axis = std::ranges::find_if(axes, [&](const AxisReader& reader) { return reader.name == axis_name; });
        if (axis == axes.end()) {
            std::vector<std::string> known;
            for (const AxisReader& reader : axes) {
                known.push_back(text(reader.name));
            }
            return std::unexpected("unknown axis " + quoted(axis_name) + " in " + quoted(item) + ": the axes are " + join(known, ", "));
        }
        const std::optional<Choice> choice = axis->parse(choice_name);
        if (!choice.has_value()) {
            std::vector<std::string> known;
            for (const char* name : axis->choices) {
                known.push_back(text(std::string_view(name)));
            }
            return std::unexpected("unknown choice " + quoted(choice_name) + " of the axis " + quoted(axis_name) +
                                   ": its choices are " + join(known, ", "));
        }
        choices.push_back(*choice);
    }
    std::vector<std::string> defects = check_choices(choices);
    if (!defects.empty()) {
        return std::unexpected(std::move(defects.front()));
    }
    return Activation(unique_choices(choices));
}

}  // namespace detail

// parse_activation reads an activation from text of the form in which activations are printed,
// "axis:choice, axis:choice", over the axes that are named as template arguments. Items are
// separated by commas or blanks. This is how a program takes its activation from its command line
// or its environment:
//
//     auto activation = dicxx::parse_activation<Repo, World>(argv[1]);
//
// The error says what could not be read and what could have been.
template <axis... Es> constexpr std::expected<Activation, std::string> parse_activation(std::string_view input) {
    return detail::read_activation(input, {detail::reader_of<Es>()...});
}

}  // namespace dicxx
