// The check of a role application: can every role be assembled under every activation?
//
// After roles/check.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal
// Mind) at revision 742f5dd.
#pragma once

#include <algorithm>
#include <concepts>
#include <expected>
#include <meta>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "dicxx/dicxx.hpp"
#include "dicxx/roles/activation.hpp"
#include "dicxx/roles/info.hpp"
#include "dicxx/roles/launcher.hpp"
#include "dicxx/roles/role.hpp"

namespace dicxx::roles {

// CheckConfig says what App::check verifies. The default means every role under every activation.
struct CheckConfig {
    // roles selects the roles to check:
    //
    //     "*" or ""            all roles
    //     "role1 role2"        these roles
    //     "* -role1 -role2"    all roles but these
    std::string roles = {};
    // exclude_activations names combinations of choices that the application does not support and
    // that are therefore not checked. Combinations are separated by "|", the choices of one
    // combination by blanks:
    //
    //     "repo:dummy"                           nothing with the dummy repository
    //     "repo:dummy | scene:managed"           nor anything with the managed scene
    //     "repo:dummy mode:test | scene:managed" the dummy repository only together with mode:test
    std::string exclude_activations = {};
    // options are further options of the verification: keys that the surroundings provide,
    // combinations excluded as choices and not as text, the budgets, allow_unused. Roots that are
    // given here are verified together with the roles.
    Verification options = {};
};

namespace detail {

// fields splits a text at blanks.
constexpr std::vector<std::string_view> fields(std::string_view text) {
    constexpr std::string_view blanks = " \t\n\v\f\r";
    std::vector<std::string_view> out;
    std::size_t at = 0;
    while (at < text.size()) {
        if (std::ranges::find(blanks, text[at]) != blanks.end()) {
            ++at;
            continue;
        }
        std::size_t end = at;
        while (end < text.size() && std::ranges::find(blanks, text[end]) == blanks.end()) {
            ++end;
        }
        out.push_back(text.substr(at, end - at));
        at = end;
    }
    return out;
}

constexpr std::string invalid_selection(std::string_view selection) {
    return "invalid role selection " + quote(selection) +
           "; the syntax is \"*\" for all roles, \"role1 role2\" for some, \"* -role1 -role2\" for all but some";
}

// select_roles applies a role selection to the roles of the application.
constexpr std::expected<std::vector<Role>, std::string> select_roles(std::string_view selection,
                                                                     const std::vector<Role>& available) {
    constexpr std::string_view all = "*";
    std::vector<std::string_view> tokens = fields(selection);
    if (tokens.empty()) {
        tokens.push_back(all);
    }
    auto known = [&](std::string_view id) {
        return std::ranges::any_of(available, [&](const Role& role) { return role.descriptor().id == id; });
    };
    std::vector<std::string_view> named;
    std::vector<std::string> unknown;
    auto name = [&](std::string_view id) {
        const bool seen = std::ranges::find(named, id) != named.end();
        if (!known(id) && !seen) {
            unknown.push_back(text(id));
        }
        if (!seen) {
            named.push_back(id);
        }
    };
    const bool excluding = tokens.front() == all;
    if (excluding) {
        for (std::size_t i = 1; i < tokens.size(); ++i) {
            if (!tokens[i].starts_with('-') || tokens[i].size() == 1) {
                return std::unexpected(invalid_selection(selection));
            }
            name(tokens[i].substr(1));
        }
    } else {
        for (std::string_view token : tokens) {
            if (token.starts_with('-') || token == all) {
                return std::unexpected(invalid_selection(selection));
            }
            name(token.starts_with(':') ? token.substr(1) : token);
        }
    }
    if (!unknown.empty()) {
        return std::unexpected("unknown roles in the selection " + quote(selection) + ": " + join(unknown, ", ") +
                               "\n\n" + role_list(available));
    }
    std::vector<Role> out;
    for (const Role& role : available) {
        const bool is_named = std::ranges::find(named, std::string_view(role.descriptor().id)) != named.end();
        if (is_named != excluding) {
            out.push_back(role);
        }
    }
    if (out.empty()) {
        return std::unexpected("the selection " + quote(selection) + " leaves no role to check\n\n" +
                               role_list(available));
    }
    return out;
}

// trimmed removes the blanks at both ends of a text.
constexpr std::string_view trimmed(std::string_view text) {
    const std::vector<std::string_view> words = fields(text);
    if (words.empty()) {
        return {};
    }
    const std::size_t first = static_cast<std::size_t>(words.front().data() - text.data());
    const std::size_t last = static_cast<std::size_t>(words.back().data() - text.data()) + words.back().size();
    return text.substr(first, last - first);
}

// parse_exclusions reads combinations of choices: "axis:choice axis:choice | axis:choice".
constexpr std::expected<std::vector<std::vector<Choice>>, std::string>
parse_exclusions(std::string_view exclusions, const std::vector<Choice>& axes) {
    std::vector<std::vector<Choice>> out;
    std::size_t at = 0;
    while (at <= exclusions.size()) {
        std::size_t end = at;
        while (end < exclusions.size() && exclusions[end] != '|') {
            ++end;
        }
        const std::string_view part = exclusions.substr(at, end - at);
        at = end + 1;
        std::vector<std::string> points;
        for (std::string_view point : fields(part)) {
            points.push_back(text(point));
        }
        if (points.empty()) {
            continue;
        }
        auto choices = parse_choices(points, axes);
        if (!choices.has_value()) {
            return std::unexpected("the excluded activation " + quote(trimmed(part)) + ": " + choices.error());
        }
        out.push_back(std::move(*choices));
    }
    return out;
}

}  // namespace detail

// check verifies, without constructing anything, that the roles of the application can be
// assembled under every activation: every combination of choices on its axes, except those that
// the configuration excludes. It is meant for a test, and for a static_assert; see check_static.
//
//     const dicxx::Report report = shop().check(roles::CheckConfig{});
//     CHECK(report.ok());
//
// What is verified is the union of the selected roles: their keys are the roots of one
// verification of the module that a launch plans, which is what the launcher provides, overridden
// by the module of the application. See dicxx::verify for what the report says. A launch that
// names some of the selected roles plans a part of what was verified, so a report that is ok says
// that every such launch, under every permitted activation that has a choice on every axis, gets
// its plan. docs/roles.md says what the check does not cover.
//
// A selection or an exclusion that cannot be understood, and mistakes in the declaration of roles
// or options, make a report that did not run: they are in its invalid_options.
//
// The default activation and the required roles of the application play no part: every activation
// is checked, for the roles that the configuration selects.
constexpr Report App::check(const CheckConfig& config) const {
    auto invalid = [](std::vector<std::string> reasons) {
        Report report;
        report.invalid_options = std::move(reasons);
        return report;
    };
    const detail::Discovered discovered = detail::discover(roles);
    if (!discovered.mistakes.empty()) {
        return invalid(discovered.mistakes);
    }
    const cli::ParserDef merged = detail::merged_options(options);
    if (!merged.defects().empty()) {
        return invalid(
            {"the options of the application are declared wrongly: " + detail::join(merged.defects(), "\n")});
    }
    const auto selected = detail::select_roles(config.roles, discovered.available);
    if (!selected.has_value()) {
        return invalid({selected.error()});
    }
    const auto exclusions = detail::parse_exclusions(config.exclude_activations, module.axes());
    if (!exclusions.has_value()) {
        return invalid({exclusions.error()});
    }

    // what a launch would plan, with nothing behind what the launcher provides
    const Module assembled = detail::launcher_module(detail::Parts{}, discovered.declared, module);
    // The roles of the application come before the bundled ones: a failure is reported with the
    // path from the first root that reaches it, and a path that starts at the role says more than
    // one that leads through the set of all roles.
    Verification verification;
    for (const bool bundled : {false, true}) {
        for (const Role& role : *selected) {
            if (role.bundled() == bundled) {
                verification = verification.root(role.key());
            }
        }
    }
    for (const std::vector<Choice>& excluded : *exclusions) {
        verification = verification.exclude(excluded);
    }
    for (const Key& root : config.options.root_keys()) {
        verification = verification.root(root);
    }
    for (const std::vector<Choice>& excluded : config.options.exclusions()) {
        verification = verification.exclude(excluded);
    }
    for (const Key& provided : config.options.provided_keys()) {
        verification = verification.provided(provided);
    }
    if (config.options.budget_given()) {
        verification = verification.budget(config.options.budget_pairs());
    }
    if (config.options.search_budget_given()) {
        verification = verification.search_budget(config.options.search_budget_steps());
    }
    if (config.options.unused_allowed()) {
        verification = verification.allow_unused();
    }
    return verify(assembled, verification);
}

// check_static runs App::check during constant evaluation. It is given the application, or the
// constexpr function that builds it, and is meant for a static_assert:
//
//     constexpr dicxx::StaticReport wiring = roles::check_static(shop, roles::CheckConfig{});
//     static_assert(wiring.ok, wiring.message);
//
// The program does not compile unless every selected role can be assembled under every permitted
// activation, and the compiler prints the report: the role's missing dependency, the path to it
// and a counterexample.
consteval StaticReport check_static(const App& app, const CheckConfig& config) {
    const Report report = app.check(config);
    const std::string message = report.to_string();
    return StaticReport{report.ok(), std::string_view(std::define_static_string(message), message.size())};
}

template <std::invocable MakeApp>
    requires std::convertible_to<std::invoke_result_t<MakeApp>, App>
consteval StaticReport check_static(MakeApp make_app, const CheckConfig& config) {
    return check_static(App(make_app()), config);
}

}  // namespace dicxx::roles
