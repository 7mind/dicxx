// A reader of JSON that is as large as the tests of the log need it: it tells whether a line is one
// JSON object, and which members the object has.
#pragma once

#include <cstddef>
#include <expected>
#include <set>
#include <string>
#include <string_view>

namespace json {

// Reader walks a text. Every function consumes one construct or reports where the text is not
// JSON.
class Reader {
  public:
    explicit Reader(std::string_view text) : text_(text) {}

    std::expected<std::set<std::string>, std::string> object() {
        std::set<std::string> members;
        if (!take('{')) {
            return refuse("an object begins with {");
        }
        if (take('}')) {
            return members;
        }
        do {
            auto name = string();
            if (!name.has_value()) {
                return std::unexpected(name.error());
            }
            if (!take(':')) {
                return refuse("a member needs a colon");
            }
            if (auto read = value(); !read.has_value()) {
                return std::unexpected(read.error());
            }
            members.insert(std::move(*name));
        } while (take(','));
        if (!take('}')) {
            return refuse("an object ends with }");
        }
        return members;
    }

    bool at_end() const { return at_ == text_.size(); }

  private:
    bool take(char c) {
        if (at_ < text_.size() && text_[at_] == c) {
            ++at_;
            return true;
        }
        return false;
    }

    std::unexpected<std::string> refuse(std::string_view why) const {
        return std::unexpected(std::string(why) + " (at " + std::to_string(at_) + ")");
    }

    std::expected<std::string, std::string> string() {
        constexpr unsigned char first_printable = 0x20;
        constexpr std::size_t hexadecimal_digits = 4;
        if (!take('"')) {
            return refuse("a text begins with a quote");
        }
        std::string out;
        while (at_ < text_.size() && text_[at_] != '"') {
            if (static_cast<unsigned char>(text_[at_]) < first_printable) {
                return refuse("a control character inside a text");
            }
            if (text_[at_] == '\\') {
                ++at_;
                if (at_ == text_.size()) {
                    return refuse("an escape without its character");
                }
                if (text_[at_] == 'u') {
                    at_ += hexadecimal_digits;
                } else if (std::string_view("\"\\/bfnrt").find(text_[at_]) == std::string_view::npos) {
                    return refuse("an unknown escape");
                }
            }
            out += text_[at_++];
        }
        if (!take('"')) {
            return refuse("a text ends with a quote");
        }
        return out;
    }

    std::expected<void, std::string> value() {
        if (at_ < text_.size() && text_[at_] == '"') {
            auto read = string();
            if (!read.has_value()) {
                return std::unexpected(read.error());
            }
            return {};
        }
        if (at_ < text_.size() && text_[at_] == '{') {
            auto read = object();
            if (!read.has_value()) {
                return std::unexpected(read.error());
            }
            return {};
        }
        if (take('[')) {
            if (take(']')) {
                return {};
            }
            do {
                if (auto read = value(); !read.has_value()) {
                    return read;
                }
            } while (take(','));
            if (!take(']')) {
                return refuse("a list ends with ]");
            }
            return {};
        }
        for (std::string_view word : {"true", "false", "null"}) {
            if (text_.substr(at_).starts_with(word)) {
                at_ += word.size();
                return {};
            }
        }
        const std::size_t start = at_;
        take('-');
        while (at_ < text_.size() && text_[at_] >= '0' && text_[at_] <= '9') {
            ++at_;
        }
        if (at_ == start || text_[at_ - 1] == '-') {
            return refuse("a value was expected");
        }
        return {};
    }

    std::string_view text_;
    std::size_t at_ = 0;
};

// parse_object reads a text that is one JSON object and returns the names of its members.
inline std::expected<std::set<std::string>, std::string> parse_object(std::string_view text) {
    Reader reader(text);
    auto members = reader.object();
    if (members.has_value() && !reader.at_end()) {
        return std::unexpected("text after the object");
    }
    return members;
}

}  // namespace json
