// The recorded answers of the upstream command-line parser: the reader of the corpus, and the
// canonical form in which an answer is compared.
//
// After internal/conformance/clicorpus/clicorpus.go of Gore (github.com/7mind/gore, MIT licence,
// Copyright (c) 2026 Septimal Mind) at revision 742f5dd. corpus/README.md describes the file.
#pragma once

#include <expected>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/cli/cli.hpp"

namespace clicorpus {

// encode writes a text as the corpus has it: in hexadecimal, and "." for the empty text.
inline std::string encode(std::string_view text) {
    constexpr std::string_view digits = "0123456789abcdef";
    constexpr int bits_of_a_digit = 4;
    constexpr unsigned char low_digit = 0x0F;
    if (text.empty()) {
        return ".";
    }
    std::string out;
    for (char c : text) {
        const unsigned char byte = static_cast<unsigned char>(c);
        out += digits[byte >> bits_of_a_digit];
        out += digits[byte & low_digit];
    }
    return out;
}

inline std::expected<std::string, std::string> decode(std::string_view encoded) {
    constexpr int bits_of_a_digit = 4;
    constexpr int ten = 10;
    if (encoded == ".") {
        return std::string();
    }
    if (encoded.empty() || encoded.size() % 2 != 0) {
        return std::unexpected("not a text in hexadecimal: \"" + std::string(encoded) + "\"");
    }
    auto digit = [](char c) -> int {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + ten;
        }
        return -1;
    };
    std::string out;
    for (std::size_t i = 0; i < encoded.size(); i += 2) {
        const int high = digit(encoded[i]);
        const int low = digit(encoded[i + 1]);
        if (high < 0 || low < 0) {
            return std::unexpected("not a text in hexadecimal: \"" + std::string(encoded) + "\"");
        }
        out += static_cast<char>((high << bits_of_a_digit) | low);
    }
    return out;
}

// list joins encoded items with commas; "-" stands for no items.
inline std::string list(const std::vector<std::string>& items) {
    if (items.empty()) {
        return "-";
    }
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i) {
        out += (i == 0 ? "" : ",") + items[i];
    }
    return out;
}

inline std::string entrypoint(const dicxx::cli::EntrypointArgs& args) {
    std::vector<std::string> raw;
    std::vector<std::string> flags;
    std::vector<std::string> values;
    std::vector<std::string> free;
    for (const std::string& argument : args.raw) {
        raw.push_back(encode(argument));
    }
    for (const dicxx::cli::RawFlag& flag : args.flags) {
        flags.push_back(encode(flag.name));
    }
    for (const dicxx::cli::RawValue& value : args.values) {
        values.push_back(encode(value.name) + ":" + encode(value.value));
    }
    for (const std::string& argument : args.free_args) {
        free.push_back(encode(argument));
    }
    return "r=" + list(raw) + ";f=" + list(flags) + ";v=" + list(values) + ";a=" + list(free);
}

// canon renders parsed arguments the way the driver of the corpus renders an upstream answer.
inline std::string canon(const dicxx::cli::RoleAppArgs& parsed) {
    std::string out = "OK " + entrypoint(parsed.global_parameters);
    for (const dicxx::cli::RoleArgs& role : parsed.roles) {
        out += " | " + encode(role.role) + " " + entrypoint(role.role_parameters);
    }
    return out;
}

// canon renders the outcome of cli::parse: the arguments, or the duplicated roles.
inline std::string canon(const std::expected<dicxx::cli::RoleAppArgs, dicxx::cli::DuplicatedRolesError>& outcome) {
    if (outcome.has_value()) {
        return canon(*outcome);
    }
    std::vector<std::string> roles;
    for (const std::string& role : outcome.error().roles) {
        roles.push_back(encode(role));
    }
    return "ERR " + list(roles);
}

// Case is one recorded answer of the upstream parser.
struct Case {
    std::vector<std::string> args;
    // upstream is the canonical form of the answer.
    std::string upstream;
};

// Corpus is a recorded run of the driver.
struct Corpus {
    std::vector<std::string> header;
    std::vector<Case> cases;
    // docs pairs the name of a help schema with the text that upstream renders for it.
    std::vector<std::pair<std::string, std::string>> docs;

    const std::string* doc(std::string_view name) const {
        for (const auto& [known, text] : docs) {
            if (known == name) {
                return &text;
            }
        }
        return nullptr;
    }
};

// load reads a corpus: comment lines, then one "P <args> => <answer>" or "D <name> <text>" per
// line. A line of any other form is refused.
inline std::expected<Corpus, std::string> load(const std::string& path) {
    constexpr std::string_view comment = "# ";
    constexpr std::string_view parse_line = "P ";
    constexpr std::string_view doc_line = "D ";
    constexpr std::string_view answer_mark = " => ";
    std::ifstream file(path);
    if (!file) {
        return std::unexpected("cannot open " + path);
    }
    Corpus corpus;
    std::string line;
    for (int number = 1; std::getline(file, line); ++number) {
        const std::string_view view(line);
        auto fail = [&](const std::string& why) {
            return std::unexpected("line " + std::to_string(number) + ": " + why);
        };
        if (view.starts_with(comment)) {
            corpus.header.emplace_back(view.substr(comment.size()));
        } else if (view.starts_with(parse_line)) {
            const std::string_view rest = view.substr(parse_line.size());
            const std::size_t mark = rest.find(answer_mark);
            if (mark == std::string_view::npos) {
                return fail("no answer in \"" + line + "\"");
            }
            Case recorded;
            recorded.upstream = std::string(rest.substr(mark + answer_mark.size()));
            std::string_view encoded = rest.substr(0, mark);
            while (encoded != "-") {
                const std::size_t comma = encoded.find(',');
                auto argument = decode(encoded.substr(0, comma));
                if (!argument.has_value()) {
                    return fail(argument.error());
                }
                recorded.args.push_back(std::move(*argument));
                if (comma == std::string_view::npos) {
                    break;
                }
                encoded.remove_prefix(comma + 1);
            }
            corpus.cases.push_back(std::move(recorded));
        } else if (view.starts_with(doc_line)) {
            const std::string_view rest = view.substr(doc_line.size());
            const std::size_t space = rest.find(' ');
            if (space == std::string_view::npos) {
                return fail("no text in \"" + line + "\"");
            }
            auto text = decode(rest.substr(space + 1));
            if (!text.has_value()) {
                return fail(text.error());
            }
            corpus.docs.emplace_back(std::string(rest.substr(0, space)), std::move(*text));
        } else {
            return fail("unexpected line \"" + line + "\"");
        }
    }
    return corpus;
}

}  // namespace clicorpus
