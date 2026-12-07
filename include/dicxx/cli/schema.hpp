// The declaration of the options that an application or a role accepts, and the description of a
// whole command line for the help.
//
// After cli/schema.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal
// Mind) at revision 742f5dd.
#pragma once

#include <concepts>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/cli/detail/text.hpp"

namespace dicxx::cli {

struct EntrypointArgs;
struct UsageError;

// ArgDef is one declared option.
struct ArgDef {
    // name is the name of the option, short_name an optional second name. Both are given without
    // dashes, and either matches whatever number of dashes the command line has.
    std::string name;
    std::string short_name;
    // doc describes the option in the help.
    std::string doc;
    // takes_value tells an option with a value from a flag; value_doc describes the value.
    bool takes_value = false;
    std::string value_doc;

    // matches tells whether a name from the command line is a name of the option.
    constexpr bool matches(std::string_view given) const {
        return given == name || (!short_name.empty() && given == short_name);
    }

    // to_string renders the names of the option as the help does: "-s, --long", or "-s, -long" for
    // a flag.
    constexpr std::string to_string() const {
        std::string long_form = (takes_value ? "--" : "-") + name;
        if (short_name.empty()) {
            return long_form;
        }
        return "-" + short_name + ", " + long_form;
    }

    constexpr bool operator==(const ArgDef&) const = default;
};

// arg declares an option that takes a value: "--name=value" or "-short value". The short name may
// be empty; value_doc describes the value in the help, as in "<path>" or "{text|json}".
constexpr ArgDef arg(std::string_view name, std::string_view short_name, std::string_view doc,
                     std::string_view value_doc) {
    return ArgDef{detail::text(name), detail::text(short_name), detail::text(doc), true, detail::text(value_doc)};
}

// flag declares an option without a value: "-name" or "-short". The short name may be empty.
constexpr ArgDef flag(std::string_view name, std::string_view short_name, std::string_view doc) {
    return ArgDef{detail::text(name), detail::text(short_name), detail::text(doc), false, std::string()};
}

namespace detail {

// name_defect tells what is wrong with a name of an option, if anything is. `kind` is "long" or
// "short".
constexpr std::optional<std::string> name_defect(std::string_view kind, std::string_view name) {
    constexpr std::string_view forbidden = "= \t\n";
    if (name.starts_with('-')) {
        return "the " + text(kind) + " name " + quote(name) + " of an option must be given without dashes";
    }
    for (char c : name) {
        for (char f : forbidden) {
            if (c == f) {
                return "the " + text(kind) + " name " + quote(name) + " of an option must not contain '=' or a space";
            }
        }
    }
    return std::nullopt;
}

}  // namespace detail

// ParserDef declares the options that an application or a role accepts. The options are declared
// by functions, which the code that reads the parsed arguments calls too:
//
//     constexpr cli::ArgDef listen() { return cli::arg("listen", "l", "address to listen on", "<host:port>"); }
//     constexpr cli::ArgDef verbose() { return cli::flag("verbose", "v", "log every request"); }
//     constexpr cli::ParserDef options() { return cli::options(listen(), verbose()); }
//
//     auto address = args.find_value(listen());
//
// A ParserDef is a value: with returns a new one and leaves its receiver unchanged. The default
// ParserDef declares no options. A mistake in a declaration does not throw: defects reports it.
class ParserDef {
  public:
    constexpr ParserDef() = default;

    // with returns the definition with a further option.
    constexpr ParserDef with(ArgDef option) const {
        ParserDef out = *this;
        if (option.name.empty()) {
            out.defects_.push_back("an option needs a name");
        }
        if (auto defect = detail::name_defect("long", option.name)) {
            out.defects_.push_back(std::move(*defect));
        }
        if (auto defect = detail::name_defect("short", option.short_name)) {
            out.defects_.push_back(std::move(*defect));
        }
        if (!option.short_name.empty() && option.short_name == option.name) {
            out.defects_.push_back("the option " + detail::quote(option.name) + " has the same short and long name");
        }
        for (const ArgDef& other : args_) {
            for (const std::string* name : {&option.name, &option.short_name}) {
                if (!name->empty() && other.matches(*name)) {
                    out.defects_.push_back("the option name " + detail::quote(*name) + " is declared twice");
                }
            }
        }
        out.args_.push_back(std::move(option));
        return out;
    }

    // arg and flag return the definition with a further option; see cli::arg and cli::flag.
    constexpr ParserDef arg(std::string_view name, std::string_view short_name, std::string_view doc,
                            std::string_view value_doc) const {
        return with(cli::arg(name, short_name, doc, value_doc));
    }
    constexpr ParserDef flag(std::string_view name, std::string_view short_name, std::string_view doc) const {
        return with(cli::flag(name, short_name, doc));
    }

    // enumerate returns the declared options in the order of their declaration.
    constexpr const std::vector<ArgDef>& enumerate() const noexcept { return args_; }

    // empty tells whether no option is declared.
    constexpr bool empty() const noexcept { return args_.empty(); }

    // defects reports the mistakes in the declarations: a missing or malformed name, and a name
    // that two options share.
    constexpr const std::vector<std::string>& defects() const noexcept { return defects_; }

    // find returns the declared option with the given name.
    constexpr std::optional<ArgDef> find(std::string_view name) const {
        for (const ArgDef& option : args_) {
            if (option.matches(name)) {
                return option;
            }
        }
        return std::nullopt;
    }

    // check compares parsed arguments with the declared options; see dicxx/cli/check.hpp.
    constexpr std::expected<void, UsageError> check(const EntrypointArgs& args, bool free_args_allowed) const;

  private:
    std::vector<ArgDef> args_;
    std::vector<std::string> defects_;
};

// options returns the definition with the given options, in that order.
template <std::convertible_to<ArgDef>... Options> constexpr ParserDef options(const Options&... declared) {
    ParserDef out;
    ((out = out.with(ArgDef(declared))), ...);
    return out;
}

// GlobalArgsSchema describes the options of the application itself. doc precedes the options in
// the help and notes follow them; either may be empty.
struct GlobalArgsSchema {
    ParserDef parser;
    std::string doc;
    std::string notes;
};

// RoleParserSchema describes the command line of one role.
struct RoleParserSchema {
    // id is the name of the role.
    std::string id;
    ParserDef parser;
    // doc precedes the options in the help and notes follow them; either may be empty.
    std::string doc;
    std::string notes;
    // free_args_allowed tells whether the role accepts free arguments.
    bool free_args_allowed = false;
};

// ParserSchema describes the whole command line of an application, for the help.
struct ParserSchema {
    GlobalArgsSchema global;
    std::vector<RoleParserSchema> descriptors;
};

}  // namespace dicxx::cli
