// The logger of the launcher: one line per event, as text or as JSON.
//
// After roles/logger.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal
// Mind) at revision 742f5dd, where the logger is log/slog of the Go standard library. The lines
// have the form of that logger; this one is as small as the launcher needs it.
#pragma once

#include <chrono>
#include <concepts>
#include <cstdint>
#include <expected>
#include <format>
#include <initializer_list>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "dicxx/cli/detail/text.hpp"
#include "dicxx/detail/whole_write.hpp"

namespace dicxx::roles {

// write_whole writes a text to a stream as a whole and hands it on at once: what several threads
// write to one stream in this way does not mix, and a reader at the other end of a pipe sees it.
// The launcher writes its log and what the roles print with it.
//
// With the standard library of GCC it is the statement "std::osyncstream(stream) << text <<
// std::flush;", so there the text does not mix with what is written through a std::osyncstream
// either. With the standard library of LLVM the library does the same itself, with locks of its
// own: what is to stay whole beside it is written with this function.
inline void write_whole(std::ostream& stream, std::string_view text) { dicxx::detail::write_whole(stream, text); }

// Level is the weight of a log record. A logger writes the records of its level and above.
enum class Level : std::uint8_t { trace, debug, info, warn, error, critical };

// Format is the form of a log line.
enum class Format : std::uint8_t { text, json };

namespace detail {

struct LevelName {
    Level level;
    // name is what the command line says, label what a log line says
    std::string_view name;
    std::string_view label;
};

inline constexpr LevelName level_names[] = {
    {Level::trace, "trace", "TRACE"}, {Level::debug, "debug", "DEBUG"}, {Level::info, "info", "INFO"},
    {Level::warn, "warn", "WARN"},    {Level::error, "error", "ERROR"}, {Level::critical, "critical", "CRITICAL"},
};

// same_word compares two words without regard to the case of ASCII letters.
constexpr bool same_word(std::string_view a, std::string_view b) {
    constexpr char case_distance = 'a' - 'A';
    auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + case_distance) : c; };
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (lower(a[i]) != lower(b[i])) {
            return false;
        }
    }
    return true;
}

}  // namespace detail

// to_string returns the level as a log line shows it: "INFO".
constexpr std::string_view to_string(Level level) {
    for (const detail::LevelName& known : detail::level_names) {
        if (known.level == level) {
            return known.label;
        }
    }
    return "UNKNOWN";
}

// parse_level reads a level as the option -ll gives it, in any case.
constexpr std::expected<Level, std::string> parse_level(std::string_view word) {
    std::vector<std::string> names;
    for (const detail::LevelName& known : detail::level_names) {
        if (detail::same_word(word, known.name)) {
            return known.level;
        }
        names.push_back(cli::detail::text(known.name));
    }
    return std::unexpected("unknown log level " + cli::detail::quote(word) +
                           " (levels: " + cli::detail::join(names, ", ") + ")");
}

// parse_format reads a format as the option -lf gives it, in any case.
constexpr std::expected<Format, std::string> parse_format(std::string_view word) {
    if (detail::same_word(word, "text")) {
        return Format::text;
    }
    if (detail::same_word(word, "json")) {
        return Format::json;
    }
    return std::unexpected("unknown log format " + cli::detail::quote(word) + " (formats: text, json)");
}

// Attribute is a named value of a log record: a text, a number or a list of texts.
struct Attribute {
    std::string_view key;
    std::variant<std::string, std::int64_t, std::vector<std::string>> value;

    Attribute(std::string_view name, std::string_view text) : key(name), value(std::string(text)) {}
    Attribute(std::string_view name, const char* text) : key(name), value(std::string(text)) {}
    Attribute(std::string_view name, const std::string& text) : key(name), value(text) {}
    template <std::integral Number>
    Attribute(std::string_view name, Number number) : key(name), value(static_cast<std::int64_t>(number)) {}
    Attribute(std::string_view name, std::vector<std::string> texts) : key(name), value(std::move(texts)) {}
};

namespace detail {

// needs_quotes tells whether a value of a text line has to be quoted to stay one value: an empty
// one, and one with a blank, an equals sign, a quote or a control character.
inline bool needs_quotes(std::string_view value) {
    constexpr unsigned char first_printable = 0x20;
    if (value.empty()) {
        return true;
    }
    for (char c : value) {
        if (static_cast<unsigned char>(c) < first_printable || c == ' ' || c == '=' || c == '"') {
            return true;
        }
    }
    return false;
}

inline std::string text_value(std::string_view value) {
    return needs_quotes(value) ? cli::detail::quote(value) : std::string(value);
}

// json_text renders a text as a JSON string.
inline std::string json_text(std::string_view value) {
    constexpr unsigned char first_printable = 0x20;
    std::string out = "\"";
    for (char c : value) {
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (static_cast<unsigned char>(c) < first_printable) {
                out += std::format("\\u{:04x}", static_cast<unsigned>(static_cast<unsigned char>(c)));
            } else {
                out += c;
            }
        }
    }
    out += '"';
    return out;
}

struct TextValue {
    std::string operator()(const std::string& text) const { return text_value(text); }
    std::string operator()(std::int64_t number) const { return std::to_string(number); }
    std::string operator()(const std::vector<std::string>& texts) const {
        return text_value("[" + cli::detail::join(texts, " ") + "]");
    }
};

struct JsonValue {
    std::string operator()(const std::string& text) const { return json_text(text); }
    std::string operator()(std::int64_t number) const { return std::to_string(number); }
    std::string operator()(const std::vector<std::string>& texts) const {
        std::string out = "[";
        for (std::size_t i = 0; i < texts.size(); ++i) {
            out += (i == 0 ? "" : ",") + json_text(texts[i]);
        }
        return out + "]";
    }
};

}  // namespace detail

// Logger writes one line per record to a stream, as text or as JSON:
//
//     time=2026-12-07T19:34:04.259Z level=INFO msg="Task finished" task=seed
//     {"time":"2026-12-07T19:34:04.259Z","level":"INFO","msg":"Task finished","task":"seed"}
//
// The time is in UTC. In a text line a value is quoted when it has to be: when it is empty or has
// a blank, an equals sign, a quote or a control character.
//
// The launcher logs with it and makes it available as a component, with the level and the format
// that the options -ll and -lf of the command line select. A Logger is a small value that refers
// to its stream; copies write to the same stream. A record is written as a whole, with
// write_whole, so several threads may log at once.
class Logger {
  public:
    Logger(std::ostream& out, Level level, Format format) noexcept : out_(&out), level_(level), format_(format) {}

    // enabled tells whether records of a level are written.
    bool enabled(Level level) const noexcept { return level >= level_; }
    Level level() const noexcept { return level_; }
    Format format() const noexcept { return format_; }
    // stream is where the log goes. A component that writes there itself does so line by line
    // with write_whole, as the logger does, so that the lines do not mix.
    std::ostream& stream() const noexcept { return *out_; }

    // log writes a record, if its level is enabled.
    void log(Level level, std::string_view message, std::initializer_list<Attribute> attributes) const {
        if (!enabled(level)) {
            return;
        }
        const auto now = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
        const std::string time = std::format("{:%FT%T}Z", now);
        std::string line;
        if (format_ == Format::json) {
            line = "{\"time\":" + detail::json_text(time) + ",\"level\":" + detail::json_text(to_string(level)) +
                   ",\"msg\":" + detail::json_text(message);
            for (const Attribute& attribute : attributes) {
                line += "," + detail::json_text(attribute.key) + ":" + std::visit(detail::JsonValue{}, attribute.value);
            }
            line += "}";
        } else {
            line = "time=" + time + " level=" + std::string(to_string(level)) + " msg=" + detail::text_value(message);
            for (const Attribute& attribute : attributes) {
                line += " " + std::string(attribute.key) + "=" + std::visit(detail::TextValue{}, attribute.value);
            }
        }
        line += '\n';
        write_whole(*out_, line);
    }

    void trace(std::string_view message, std::initializer_list<Attribute> attributes = {}) const {
        log(Level::trace, message, attributes);
    }
    void debug(std::string_view message, std::initializer_list<Attribute> attributes = {}) const {
        log(Level::debug, message, attributes);
    }
    void info(std::string_view message, std::initializer_list<Attribute> attributes = {}) const {
        log(Level::info, message, attributes);
    }
    void warn(std::string_view message, std::initializer_list<Attribute> attributes = {}) const {
        log(Level::warn, message, attributes);
    }
    void error(std::string_view message, std::initializer_list<Attribute> attributes = {}) const {
        log(Level::error, message, attributes);
    }
    void critical(std::string_view message, std::initializer_list<Attribute> attributes = {}) const {
        log(Level::critical, message, attributes);
    }

  private:
    std::ostream* out_;
    Level level_;
    Format format_;
};

}  // namespace dicxx::roles
