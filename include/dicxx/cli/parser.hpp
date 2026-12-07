// The parser of the command line of a role application.
//
// After cli/parser.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal
// Mind) at revision 742f5dd, which is a port of the parser of the distage role launcher and gives
// the same results.
#pragma once

#include <algorithm>
#include <concepts>
#include <expected>
#include <initializer_list>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/cli/args.hpp"
#include "dicxx/cli/detail/text.hpp"

namespace dicxx::cli {

// DuplicatedRolesError reports roles that are named more than once on a command line.
struct DuplicatedRolesError {
    // roles are the names in question, sorted.
    std::vector<std::string> roles;
    // parsed is the command line as it was parsed all the same.
    RoleAppArgs parsed;

    constexpr std::string to_string() const { return "duplicated roles: " + detail::join(roles, ", "); }
};

// example describes the format of a command line, for messages about a malformed one.
inline constexpr std::string_view example = R"(General commandline format:

  [OPTION...] [ROLE...]

    OPTION is one of the following:

      --flag-name
      --value-name=value
      -flag
      -shortname value

    ROLE is :role-name [OPTION...] [--] [<role-argument>...]

Example:

  -with-flag --option=value :my-role
  -with-flag --option=value :my-role --role-config=myconfig.json :other-role
  -with-flag --option=value :first-role --role-config=myconfig.json -- --role-option=value role args here \
    :convert -- input.txt output.jpg

Try ':help' to get application specific help)";

namespace detail {

// Modality is one role of a command line with the arguments that follow its name.
struct Modality {
    std::string id;
    std::vector<std::string> args;
};

// role_id recognises the argument that starts a role.
constexpr std::optional<std::string_view> role_id(std::string_view argument) {
    if (argument.size() > 1 && argument[0] == ':') {
        return argument.substr(1);
    }
    return std::nullopt;
}

enum class ArgKind { free, flag, value, separator };

struct Classified {
    ArgKind kind;
    std::string_view name;
    std::string_view value;
};

// classify tells what one argument is by its shape alone.
constexpr Classified classify(std::string_view argument) {
    constexpr std::string_view long_prefix = "--";
    if (argument.starts_with(long_prefix)) {
        if (argument.size() == long_prefix.size()) {
            return Classified{ArgKind::separator, {}, {}};
        }
        const std::string_view name = argument.substr(long_prefix.size());
        const std::size_t equals = static_cast<std::size_t>(std::ranges::find(name, '=') - name.begin());
        if (equals < name.size()) {
            return Classified{ArgKind::value, name.substr(0, equals), name.substr(equals + 1)};
        }
        return Classified{ArgKind::flag, name, {}};
    }
    if (argument.starts_with('-')) {
        return Classified{ArgKind::flag, argument.substr(1), {}};
    }
    return Classified{ArgKind::free, {}, argument};
}

// parse_sub_args parses the arguments of the application or of one role.
constexpr EntrypointArgs parse_sub_args(std::vector<std::string> arguments) {
    EntrypointArgs out;
    // open is a flag that the next argument may turn into a value
    std::optional<RawFlag> open;
    // after "--" nothing is an option
    bool options_ended = false;
    auto close_flag = [&] {
        if (open.has_value()) {
            out.flags.push_back(std::move(*open));
            open.reset();
        }
    };
    for (const std::string& argument : arguments) {
        if (options_ended) {
            out.free_args.push_back(argument);
            continue;
        }
        const Classified classified = classify(argument);
        switch (classified.kind) {
        case ArgKind::free:
            if (open.has_value()) {
                out.values.push_back(RawValue{std::move(open->name), text(classified.value)});
                open.reset();
            } else {
                out.free_args.push_back(text(classified.value));
            }
            break;
        case ArgKind::value:
            close_flag();
            out.values.push_back(RawValue{text(classified.name), text(classified.value)});
            break;
        case ArgKind::flag:
            close_flag();
            open = RawFlag{text(classified.name)};
            break;
        case ArgKind::separator:
            close_flag();
            options_ended = true;
            break;
        }
    }
    close_flag();
    out.raw = std::move(arguments);
    return out;
}

constexpr std::expected<RoleAppArgs, DuplicatedRolesError> parse_arguments(const std::vector<std::string>& arguments) {
    // the command line is cut at the arguments that start a role
    std::vector<std::string> primary;
    std::vector<Modality> modalities;
    for (const std::string& argument : arguments) {
        if (const std::optional<std::string_view> id = role_id(argument)) {
            modalities.push_back(Modality{text(*id), {}});
        } else if (modalities.empty()) {
            primary.push_back(argument);
        } else {
            modalities.back().args.push_back(argument);
        }
    }
    RoleAppArgs out;
    out.global_parameters = parse_sub_args(std::move(primary));
    std::vector<std::string> seen;
    std::vector<std::string> duplicated;
    for (Modality& modality : modalities) {
        if (std::ranges::find(seen, modality.id) == seen.end()) {
            seen.push_back(modality.id);
        } else if (std::ranges::find(duplicated, modality.id) == duplicated.end()) {
            duplicated.push_back(modality.id);
        }
        out.roles.push_back(RoleArgs{std::move(modality.id), parse_sub_args(std::move(modality.args))});
    }
    if (!duplicated.empty()) {
        std::ranges::sort(duplicated);
        return std::unexpected(DuplicatedRolesError{std::move(duplicated), std::move(out)});
    }
    return out;
}

}  // namespace detail

// parse splits a command line (without the name of the program) into the arguments of the
// application and of each role. The rules are few, and they are applied without knowing which
// options exist:
//
//   - An argument that starts with a colon and is longer than the colon starts a role, wherever it
//     stands, also after "--".
//   - "--name=value" is a value. "--name" and "-name" are flags.
//   - A flag followed by an argument that does not start with a dash becomes a value: "-name
//     value". This holds for "--name value" too, and it means that a flag cannot be followed
//     directly by a free argument.
//   - "--" ends the options of a role: what follows, up to the next role, are free arguments.
//   - Anything else is a free argument.
//
// What precedes the first role belongs to the application. A role may be named once: the only
// error is a DuplicatedRolesError, and it carries the parsed arguments.
template <std::ranges::input_range Arguments>
    requires std::convertible_to<std::ranges::range_reference_t<Arguments>, std::string_view>
constexpr std::expected<RoleAppArgs, DuplicatedRolesError> parse(Arguments&& arguments) {
    std::vector<std::string> copied;
    for (auto&& argument : arguments) {
        copied.push_back(detail::text(std::string_view(argument)));
    }
    return detail::parse_arguments(copied);
}

constexpr std::expected<RoleAppArgs, DuplicatedRolesError> parse(std::initializer_list<std::string_view> arguments) {
    return parse<const std::initializer_list<std::string_view>&>(arguments);
}

}  // namespace dicxx::cli
