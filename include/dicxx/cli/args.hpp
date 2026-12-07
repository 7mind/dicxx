// A parsed command line: the arguments of the application and those of each role.
//
// After cli/args.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal Mind)
// at revision 742f5dd.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "dicxx/cli/schema.hpp"

namespace dicxx::cli {

// RawFlag is an option without a value. name is what followed the dashes: both "-v" and "--v" give
// the name "v".
struct RawFlag {
    std::string name;

    constexpr bool operator==(const RawFlag&) const = default;
};

// RawValue is an option with a value.
struct RawValue {
    std::string name;
    std::string value;

    constexpr bool operator==(const RawValue&) const = default;
};

// EntrypointArgs are the arguments of the application or of one role.
struct EntrypointArgs {
    // raw are the arguments as they were given.
    std::vector<std::string> raw;
    // flags are the options without a value, in order; a flag given twice is listed twice.
    std::vector<RawFlag> flags;
    // values are the options with a value, in order.
    std::vector<RawValue> values;
    // free_args are the arguments that are not options.
    std::vector<std::string> free_args;

    // find_value returns the first value of the option.
    constexpr std::optional<RawValue> find_value(const ArgDef& parameter) const {
        for (const RawValue& v : values) {
            if (parameter.matches(v.name)) {
                return v;
            }
        }
        return std::nullopt;
    }

    // find_values returns every value of the option, in order.
    constexpr std::vector<RawValue> find_values(const ArgDef& parameter) const {
        std::vector<RawValue> out;
        for (const RawValue& v : values) {
            if (parameter.matches(v.name)) {
                out.push_back(v);
            }
        }
        return out;
    }

    // has_flag tells whether the option was given as a flag.
    constexpr bool has_flag(const ArgDef& parameter) const {
        for (const RawFlag& f : flags) {
            if (parameter.matches(f.name)) {
                return true;
            }
        }
        return false;
    }

    constexpr bool operator==(const EntrypointArgs&) const = default;
};

// RoleArgs are the arguments of one role.
struct RoleArgs {
    // role is the name of the role, without the colon.
    std::string role;
    EntrypointArgs role_parameters;

    constexpr bool operator==(const RoleArgs&) const = default;
};

// RoleAppArgs is a parsed command line: the arguments of the application and those of each role,
// in the order of the command line.
struct RoleAppArgs {
    EntrypointArgs global_parameters;
    std::vector<RoleArgs> roles;

    constexpr bool operator==(const RoleAppArgs&) const = default;
};

}  // namespace dicxx::cli
