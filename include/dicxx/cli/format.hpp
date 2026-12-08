// The help text of a role application.
//
// After cli/format.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal
// Mind) at revision 742f5dd. The text is that of the distage role launcher, byte for byte.
#pragma once

#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "dicxx/cli/detail/text.hpp"
#include "dicxx/cli/schema.hpp"

namespace dicxx::cli {

namespace detail {

// ANSI escape sequences, as scala.Console has them.
inline constexpr std::string_view ansi_reset = "\x1b[0m";
inline constexpr std::string_view ansi_bold = "\x1b[1m";
inline constexpr std::string_view ansi_green = "\x1b[32m";
inline constexpr std::string_view ansi_yellow = "\x1b[33m";
inline constexpr std::string_view ansi_magenta = "\x1b[35m";

// The indentation of the options and of the descriptions in the help.
inline constexpr std::size_t option_shift = 2;
inline constexpr std::size_t global_doc_shift = 0;
inline constexpr std::size_t role_doc_shift = 2;
inline constexpr std::size_t option_list_shift = 2;

constexpr std::string paint(std::string_view value, bool colors, std::initializer_list<std::string_view> codes) {
    if (!colors) {
        return text(value);
    }
    std::string out;
    for (std::string_view code : codes) {
        out += text(code);
    }
    out += text(value);
    out += text(ansi_reset);
    return out;
}

// shift indents every line, empty ones too.
constexpr std::string shift(std::string_view value, std::size_t delta) {
    // The blanks are appended, and the text is not constructed from them as std::string(delta, ' '):
    // with the standard library of GCC 13, Clang cannot evaluate that constructor during constant
    // evaluation (probes/constant_string_of_characters.cpp).
    std::string pad;
    pad.append(delta, ' ');
    std::string out = pad;
    for (char c : value) {
        out += c;
        if (c == '\n') {
            out += pad;
        }
    }
    return out;
}

// trim removes what java.lang.String.trim removes: characters up to U+0020 at both ends.
constexpr std::string_view trim(std::string_view value) {
    constexpr unsigned char last_blank = ' ';
    while (!value.empty() && static_cast<unsigned char>(value.front()) <= last_blank) {
        value.remove_prefix(1);
    }
    while (!value.empty() && static_cast<unsigned char>(value.back()) <= last_blank) {
        value.remove_suffix(1);
    }
    return value;
}

constexpr std::string format_info(bool short_form, const ArgDef& option, bool colors) {
    const std::string& name = short_form ? option.short_name : option.name;
    const std::string_view prefix = (!short_form && option.takes_value) ? "--" : "-";
    const std::string base = paint(text(prefix) + name, colors, {ansi_yellow});
    if (!option.takes_value) {
        return base;
    }
    return base + (short_form ? " " : "=") + option.value_doc;
}

constexpr std::string format_arg(const ArgDef& option, bool colors) {
    std::string usage = format_info(false, option, colors);
    if (!option.short_name.empty()) {
        usage = format_info(true, option, colors) + ", " + usage;
    }
    return usage + "\n    " + option.doc;
}

constexpr std::string format_parser(const ParserDef& parser, std::string_view doc, std::string_view notes,
                                    std::size_t options_shift, std::size_t doc_shift, bool colors) {
    std::vector<std::string> parts;
    if (!doc.empty()) {
        parts.push_back(shift(trim(doc), doc_shift));
    }
    if (!parser.empty()) {
        std::vector<std::string> options;
        for (const ArgDef& option : parser.enumerate()) {
            options.push_back(format_arg(option, colors));
        }
        const std::string listed = "Options:\n\n" + shift(join(options, "\n\n"), option_list_shift) + "\n";
        parts.push_back(shift(trim(listed), options_shift));
    }
    if (!notes.empty()) {
        parts.push_back(shift(trim(notes), doc_shift));
    }
    return join(parts, "\n\n");
}

constexpr std::string format_role_help(const RoleParserSchema& role, bool colors) {
    std::string out = paint(":" + role.id, colors, {ansi_green, ansi_bold});
    if (!role.parser.empty()) {
        out += paint(" [options]", colors, {ansi_yellow});
    }
    if (role.free_args_allowed) {
        out += paint(" <args>", colors, {ansi_magenta});
    }
    out += "\n";
    const std::string doc = format_parser(role.parser, role.doc, role.notes, option_shift, role_doc_shift, colors);
    if (!doc.empty()) {
        out += "\n" + doc + "\n";
    }
    return out;
}

}  // namespace detail

// make_docs renders the help of an application: the options of the application, then one section
// per role in the given order. With colors, names are highlighted with ANSI escape sequences.
//
// The text is that of the distage role launcher, byte for byte, which includes lines that consist
// of indentation only.
constexpr std::string make_docs(const ParserSchema& schema, bool colors) {
    std::string out;
    const GlobalArgsSchema& global = schema.global;
    const std::string main = detail::format_parser(global.parser, global.doc, global.notes, detail::option_shift,
                                                   detail::global_doc_shift, colors);
    if (!main.empty()) {
        out += main + "\n\n";
    }
    std::vector<std::string> roles;
    for (const RoleParserSchema& role : schema.descriptors) {
        roles.push_back(detail::format_role_help(role, colors));
    }
    out += detail::join(roles, "\n");
    return out;
}

}  // namespace dicxx::cli
