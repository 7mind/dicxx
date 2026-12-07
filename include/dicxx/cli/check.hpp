// The check of parsed arguments against the declared options.
//
// After cli/check.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal Mind)
// at revision 742f5dd.
#pragma once

#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "dicxx/cli/args.hpp"
#include "dicxx/cli/detail/text.hpp"
#include "dicxx/cli/schema.hpp"

namespace dicxx::cli {

// UsageError reports arguments that a ParserDef does not allow.
struct UsageError {
    // problems are the findings: about flags, then about values, then about free arguments.
    std::vector<std::string> problems;

    // to_string renders the findings, one per line.
    constexpr std::string to_string() const { return detail::join(problems, "\n"); }
};

// check compares parsed arguments with the declared options. It reports options that are not
// declared, an option that needs a value and has none, a flag that was given a value, and free
// arguments where none are accepted.
//
// parse cannot know that an option is a flag: "-verbose input.txt" reads as the option "verbose"
// with the value "input.txt". check reports that as a flag that was given a value; a free argument
// after a flag is written after "--".
constexpr std::expected<void, UsageError> ParserDef::check(const EntrypointArgs& args, bool free_args_allowed) const {
    std::vector<std::string> problems;
    for (const RawFlag& f : args.flags) {
        const std::optional<ArgDef> declared = find(f.name);
        if (!declared.has_value()) {
            problems.push_back("unknown option " + detail::quote(f.name));
        } else if (declared->takes_value) {
            problems.push_back("the option " + declared->to_string() + " needs a value");
        }
    }
    for (const RawValue& v : args.values) {
        const std::optional<ArgDef> declared = find(v.name);
        if (!declared.has_value()) {
            problems.push_back("unknown option " + detail::quote(v.name));
        } else if (!declared->takes_value) {
            problems.push_back("the flag " + declared->to_string() + " takes no value, but was given " +
                               detail::quote(v.value) + "; write free arguments after \"--\"");
        }
    }
    if (!args.free_args.empty() && !free_args_allowed) {
        problems.push_back("unexpected arguments: " + detail::join(args.free_args, " "));
    }
    if (problems.empty()) {
        return {};
    }
    return std::unexpected(UsageError{std::move(problems)});
}

}  // namespace dicxx::cli
