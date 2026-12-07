// The choices of a command line: "-u axis:choice" read by name, over the axes of an application.
//
// After roles/activation.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026
// Septimal Mind) at revision 742f5dd.
#pragma once

#include <algorithm>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "dicxx/dicxx.hpp"
#include "dicxx/roles/info.hpp"

namespace dicxx::roles::detail {

// parse_choices turns texts of the form "axis:choice" into choices of the given axes. An axis is
// given by one of its choices, as Module::axes gives it: the names are read without knowing the
// enumeration. A choice that is given twice is one choice; two choices of one axis are refused.
constexpr std::expected<std::vector<Choice>, std::string> parse_choices(const std::vector<std::string>& values,
                                                                        const std::vector<Choice>& axes) {
    // the distinct choices given on an axis, in order
    struct Chosen {
        std::string axis;
        std::vector<std::string> choices;
    };
    std::vector<Choice> out;
    std::vector<Chosen> chosen;
    for (const std::string& value : values) {
        const std::string_view item = value;
        const std::size_t colon = static_cast<std::size_t>(std::ranges::find(item, ':') - item.begin());
        const std::string_view axis_name = item.substr(0, colon);
        const std::string_view choice_name = colon < item.size() ? item.substr(colon + 1) : std::string_view();
        if (colon == item.size() || axis_name.empty() || choice_name.empty()) {
            return std::unexpected("invalid axis choice " + quote(item) +
                                   ": the syntax is axisName:axisChoice, as in repo:prod");
        }
        const auto axis =
            std::ranges::find_if(axes, [&](const Choice& known) { return known.axis_name() == axis_name; });
        if (axis == axes.end()) {
            if (axes.empty()) {
                return std::unexpected("unknown axis " + quote(axis_name) + ": the application has no axes");
            }
            return std::unexpected("unknown axis " + quote(axis_name) + "; the application has " + format_axes(axes));
        }
        std::int32_t index = Choice::not_a_choice;
        for (std::size_t i = 0; i < axis->choice_names().size(); ++i) {
            if (std::string_view(axis->choice_names()[i]) == choice_name) {
                index = static_cast<std::int32_t>(i);
            }
        }
        if (index == Choice::not_a_choice) {
            return std::unexpected("unknown choice " + quote(choice_name) + " of the axis " + quote(axis_name) +
                                   " (choices: " + join(axis->choice_names(), ", ") + ")");
        }
        auto on_axis = std::ranges::find_if(chosen, [&](const Chosen& known) { return known.axis == axis_name; });
        if (on_axis == chosen.end()) {
            chosen.push_back(Chosen{text(axis_name), {}});
            on_axis = chosen.end() - 1;
        }
        if (std::ranges::find(on_axis->choices, choice_name) == on_axis->choices.end()) {
            on_axis->choices.push_back(text(choice_name));
            out.push_back(axis->with_index(index));
        }
    }
    std::vector<std::string> conflicts;
    for (const Chosen& on_axis : chosen) {
        if (on_axis.choices.size() > 1) {
            conflicts.push_back(on_axis.axis + ": " + join(on_axis.choices, ", "));
        }
    }
    if (!conflicts.empty()) {
        return std::unexpected("conflicting choices, one choice can be activated on each axis: " +
                               join(conflicts, "; "));
    }
    return out;
}

// unset_axes returns the axes on which the activation has no choice.
constexpr std::vector<Choice> unset_axes(const std::vector<Choice>& axes, const Activation& activation) {
    std::vector<Choice> out;
    for (const Choice& axis : axes) {
        const bool set = std::ranges::any_of(activation.choices(),
                                             [&](const Choice& choice) { return choice.axis() == axis.axis(); });
        if (!set) {
            out.push_back(axis);
        }
    }
    return out;
}

}  // namespace dicxx::roles::detail
