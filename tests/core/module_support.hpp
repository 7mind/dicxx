// What the tests of definitions and of planning share: readers of texts, of bindings and of
// definition errors, and a way to run a provider outside a locator.
//
// The helpers follow those of module_test.go and functoid_test.go of Gore (github.com/7mind/gore,
// MIT licence) at revision 742f5dd.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <memory>
#include <new>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "dicxx/dicxx.hpp"
#include "support/testing.hpp"

namespace support {

// ---- texts ----

constexpr bool contains(std::string_view text, std::string_view fragment) {
    return text.find(fragment) != std::string_view::npos;
}

// occurrences counts the places at which the fragment starts in the text.
constexpr std::size_t occurrences(std::string_view text, std::string_view fragment) {
    std::size_t count = 0;
    for (std::size_t at = text.find(fragment); at != std::string_view::npos; at = text.find(fragment, at + 1)) {
        ++count;
    }
    return count;
}

template <class Range> constexpr std::string joined(const Range& parts, std::string_view separator) {
    std::string out;
    bool first = true;
    for (const auto& part : parts) {
        if (!first) {
            out += separator;
        }
        first = false;
        out += std::string_view(part);
    }
    return out;
}

// next_line returns the number of the line after the one it is called on.
constexpr std::uint_least32_t next_line(std::source_location here = std::source_location::current()) {
    return here.line() + 1;
}

// ---- checks that report the line of their caller ----

inline void expect(bool ok, std::string_view what, std::source_location where) { ::testing::check(ok, what, where); }

inline void require(bool ok, std::string_view what, std::source_location where) {
    if (!::testing::check(ok, what, where)) {
        throw ::testing::Abort{};
    }
}

// ---- bindings ----

constexpr std::string keys_string(const std::vector<dicxx::Key>& keys, std::string_view separator) {
    std::vector<std::string> parts;
    for (const dicxx::Key& key : keys) {
        parts.push_back(key.to_string());
    }
    return joined(parts, separator);
}

// tag_string renders the condition of a binding as "axis:choice, axis:choice", sorted.
constexpr std::string tag_string(const dicxx::Binding& binding) {
    std::vector<std::string> parts;
    for (const dicxx::Choice& choice : binding.tags()) {
        parts.push_back(choice.to_string());
    }
    std::ranges::sort(parts);
    return joined(parts, ", ");
}

// choice_names lists the choices of the axis of a choice as "first|second".
constexpr std::string choice_names(const dicxx::Choice& choice) {
    std::vector<std::string> names;
    for (const char* name : choice.choice_names()) {
        names.emplace_back(std::string_view(name));
    }
    return joined(names, "|");
}

// only returns the single binding of a definition.
template <dicxx::definition D>
dicxx::Binding only(const D& definition, std::source_location where = std::source_location::current()) {
    const dicxx::Module module = dicxx::module(definition);
    require(module.size() == 1, std::format("one binding expected, got {}:\n{}", module.size(), module.to_string()), where);
    return module.bindings()[0];
}

// ---- definition errors ----

constexpr std::string describe(const std::vector<dicxx::DefinitionError>& errors) {
    std::vector<std::string> lines;
    for (const dicxx::DefinitionError& error : errors) {
        lines.push_back(error.to_string());
    }
    return joined(lines, "\n");
}

// want_definition_error checks that the definition is faulty and that its errors mention the
// fragment.
template <dicxx::definition D>
void want_definition_error(std::string_view what, const D& definition, std::string_view fragment,
                           std::source_location where = std::source_location::current()) {
    const std::string errors = describe(dicxx::module(definition).validate());
    if (errors.empty()) {
        expect(false, std::format("{}: accepted", what), where);
        return;
    }
    expect(contains(errors, fragment), std::format("{}: the errors do not mention \"{}\":\n{}", what, fragment, errors), where);
}

template <dicxx::definition D>
void want_valid(std::string_view what, const D& definition, std::source_location where = std::source_location::current()) {
    const std::string errors = describe(dicxx::module(definition).validate());
    expect(errors.empty(), std::format("{}: {}", what, errors), where);
}

// ---- providers ----

// Produced is one run of a provider outside a locator. It owns what the run constructed: the
// stored form of the produced type X, which is an X, or a pointer for a reference. The components
// are the addresses of the arguments, one per parameter of the provider.
template <class X> class Produced {
  public:
    using Stored = std::conditional_t<std::is_lvalue_reference_v<X>, std::add_pointer_t<std::remove_reference_t<X>>, X>;

    Produced(const dicxx::Provider& provider, std::initializer_list<void*> components,
             std::source_location where = std::source_location::current()) {
        require(provider.result() == dicxx::type_id<X>(),
                std::format("the provider produces {}", provider.result().name()), where);
        require(provider.params().size() == components.size(),
                std::format("the provider has {} parameters", provider.params().size()), where);
        std::vector<void*> arguments(components);
        ok_ = provider.invoke(dicxx::Invocation{arguments.data(), &failure_}, storage_);
    }
    Produced(const Produced&) = delete;
    Produced& operator=(const Produced&) = delete;
    ~Produced() {
        if (ok_) {
            std::destroy_at(&value());
        }
    }

    bool ok() const { return ok_; }
    const dicxx::Failure& failure() const { return failure_; }
    Stored& value() { return *std::launder(reinterpret_cast<Stored*>(storage_)); }

  private:
    alignas(Stored) unsigned char storage_[sizeof(Stored)];
    bool ok_ = false;
    dicxx::Failure failure_;
};

// run_in_place runs a provider that produces nothing, such as a modification that changes its
// component in place.
inline bool run_in_place(const dicxx::Provider& provider, std::initializer_list<void*> components,
                         std::source_location where = std::source_location::current()) {
    require(provider.result() == dicxx::type_id<void>(), std::format("the provider produces {}", provider.result().name()),
            where);
    require(provider.params().size() == components.size(),
            std::format("the provider has {} parameters", provider.params().size()), where);
    std::vector<void*> arguments(components);
    dicxx::Failure failure;
    return provider.invoke(dicxx::Invocation{arguments.data(), &failure}, nullptr);
}

}  // namespace support
