// The test model of the solver: a small synthetic module with named keys, axes and bindings; its
// translation to a dicxx::solver::Problem; the line protocol of the Scala driver that recorded the
// conformance corpus, with the parser of a recorded corpus; a generator of random models; and a
// notation for hand-written models.
//
// A port of internal/conformance/model.go and internal/conformance/protocol.go of Gore
// (github.com/7mind/gore, MIT licence) at revision 742f5dd, and of the notation that
// internal/solver/solve_test.go begins with. Where the original has a map, a vector sorted by name
// stands in for it. Everything that needs neither a random source nor the table of recorded
// answers is constexpr, so that the same models are planned during constant evaluation.
#pragma once

#include <algorithm>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include "dicxx/solver/problem.hpp"
#include "dicxx/solver/solve.hpp"
#include "dicxx/solver/verify.hpp"
#include "solver/random.hpp"

namespace conformance {

namespace solver = dicxx::solver;

// The functions of Go's package strings that the model uses, for constant evaluation as well.
namespace text {

constexpr bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r'; }

// fields splits a text around runs of white space: strings.Fields.
constexpr std::vector<std::string> fields(std::string_view s) {
    std::vector<std::string> out;
    std::size_t at = 0;
    while (at < s.size()) {
        while (at < s.size() && is_space(s[at])) {
            ++at;
        }
        const std::size_t start = at;
        while (at < s.size() && !is_space(s[at])) {
            ++at;
        }
        if (at > start) {
            out.emplace_back(s.substr(start, at - start));
        }
    }
    return out;
}

// split cuts a text at every separator and keeps the empty parts: strings.Split.
constexpr std::vector<std::string> split(std::string_view s, char separator) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = s.find(separator, start);
        if (end == std::string_view::npos) {
            out.emplace_back(s.substr(start));
            return out;
        }
        out.emplace_back(s.substr(start, end - start));
        start = end + 1;
    }
}

// split_n cuts a text at the first separators into at most `limit` parts, the last of which is
// the rest: strings.SplitN with a positive limit.
constexpr std::vector<std::string> split_n(std::string_view s, char separator, std::size_t limit) {
    if (limit == 0) {
        throw std::invalid_argument("text::split_n needs a positive limit");
    }
    std::vector<std::string> out;
    std::size_t start = 0;
    while (out.size() + 1 < limit) {
        const std::size_t end = s.find(separator, start);
        if (end == std::string_view::npos) {
            break;
        }
        out.emplace_back(s.substr(start, end - start));
        start = end + 1;
    }
    out.emplace_back(s.substr(start));
    return out;
}

// Cut is a text around the first occurrence of a separator.
struct Cut {
    std::string_view before;
    std::string_view after;
    bool found = false;
};

// cut splits a text at the first separator; without one, everything is `before`: strings.Cut.
constexpr Cut cut(std::string_view s, char separator) {
    const std::size_t at = s.find(separator);
    if (at == std::string_view::npos) {
        return Cut{s, std::string_view(), false};
    }
    return Cut{s.substr(0, at), s.substr(at + 1), true};
}

// trim_space drops the white space at both ends: strings.TrimSpace.
constexpr std::string_view trim_space(std::string_view s) {
    while (!s.empty() && is_space(s.front())) {
        s.remove_prefix(1);
    }
    while (!s.empty() && is_space(s.back())) {
        s.remove_suffix(1);
    }
    return s;
}

// trim_prefix drops the prefix if the text begins with it: strings.TrimPrefix.
constexpr std::string_view trim_prefix(std::string_view s, std::string_view prefix) {
    if (s.starts_with(prefix)) {
        s.remove_prefix(prefix.size());
    }
    return s;
}

constexpr std::string join(std::span<const std::string> parts, std::string_view separator) {
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i != 0) {
            out += separator;
        }
        out += parts[i];
    }
    return out;
}

constexpr bool contains(std::span<const std::string> xs, std::string_view x) {
    for (const std::string& y : xs) {
        if (x == y) {
            return true;
        }
    }
    return false;
}

// decimal renders an integer.
template <std::integral T> constexpr std::string decimal(T value) {
    // the longest value is the smallest 64-bit integer: a sign and 19 digits
    constexpr std::size_t longest = 20;
    char buffer[longest];
    const std::to_chars_result result = std::to_chars(buffer, buffer + longest, value);
    if (result.ec != std::errc()) {
        throw std::logic_error("text::decimal: the buffer is too short");
    }
    return std::string(buffer, result.ptr);
}

// lines splits a text as bufio.ScanLines does: at every "\n", without the "\r" before it; a last
// line without a "\n" counts if it is not empty.
constexpr std::vector<std::string_view> lines(std::string_view s) {
    std::vector<std::string_view> out;
    auto without_return = [](std::string_view line) {
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        return line;
    };
    std::size_t start = 0;
    while (start < s.size()) {
        const std::size_t end = s.find('\n', start);
        if (end == std::string_view::npos) {
            out.push_back(without_return(s.substr(start)));
            break;
        }
        out.push_back(without_return(s.substr(start, end - start)));
        start = end + 1;
    }
    return out;
}

}  // namespace text

// position converts an index of the solver to a position in a vector. A negative index violates a
// precondition.
constexpr std::size_t position(solver::Index index) {
    if (index < 0) {
        throw std::out_of_range("an index of the solver is negative where a key, a binding or an axis is needed");
    }
    return static_cast<std::size_t>(index);
}

// Point is one choice on one axis, by name.
struct Point {
    std::string axis;
    std::string value;
    constexpr bool operator==(const Point&) const = default;
};

constexpr std::string to_string(const Point& point) { return point.axis + ":" + point.value; }

// Kind of a model binding.
enum class Kind : std::uint8_t { plain, mutator, set_element };

// Bind is one binding of a model.
struct Bind {
    std::string id;
    Kind kind = Kind::plain;
    // key is the target key; for a set element, the key of the set.
    std::string key;
    std::vector<Point> tags;
    std::vector<std::string> deps;
};

// Axis is an axis of a model with its choices.
struct Axis {
    std::string name;
    std::vector<std::string> choices;
    constexpr bool operator==(const Axis&) const = default;
};

// Activation is a partial assignment of axes, by name: at most one point per axis, sorted by axis.
class Activation {
  public:
    // set gives an axis a value, which replaces the one it had.
    constexpr void set(std::string_view axis, std::string_view value) {
        auto at = points_.begin();
        while (at != points_.end() && at->axis < axis) {
            ++at;
        }
        if (at != points_.end() && at->axis == axis) {
            at->value = std::string(value);
        } else {
            points_.insert(at, Point{std::string(axis), std::string(value)});
        }
    }

    // with returns a copy of the activation with one more choice.
    constexpr Activation with(std::string_view axis, std::string_view value) const {
        Activation out = *this;
        out.set(axis, value);
        return out;
    }

    // find returns the value of an axis, or null for an axis without a choice.
    constexpr const std::string* find(std::string_view axis) const {
        for (const Point& point : points_) {
            if (point.axis == axis) {
                return &point.value;
            }
        }
        return nullptr;
    }

    constexpr const std::vector<Point>& points() const { return points_; }
    constexpr std::size_t size() const { return points_.size(); }

    // to_string renders the activation as the protocol writes it; "-" is the empty one.
    constexpr std::string to_string() const {
        if (points_.empty()) {
            return "-";
        }
        std::vector<std::string> rendered;
        for (const Point& point : points_) {
            rendered.push_back(conformance::to_string(point));
        }
        std::ranges::sort(rendered);
        return text::join(rendered, ",");
    }

    constexpr bool operator==(const Activation&) const = default;

  private:
    std::vector<Point> points_;
};

// Model is a synthetic module with named keys, axes and bindings.
struct Model {
    std::string id;
    // axes maps an axis to its choices and is sorted by the name of the axis. The Scala verifier
    // infers the choices from the tags, so a generated model declares exactly the choices its
    // bindings mention.
    std::vector<Axis> axes;
    std::vector<std::string> sets;
    std::vector<Bind> binds;
    std::vector<std::string> roots;
};

constexpr bool has_axis(const Model& m, std::string_view axis) {
    for (const Axis& a : m.axes) {
        if (a.name == axis) {
            return true;
        }
    }
    return false;
}

// choices returns the choices of an axis; an axis that the model does not have has none.
constexpr std::span<const std::string> choices(const Model& m, std::string_view axis) {
    for (const Axis& a : m.axes) {
        if (a.name == axis) {
            return a.choices;
        }
    }
    return {};
}

// declare_choice adds a choice to an axis unless the axis has it already, and keeps the choices
// sorted. The axis is added to the model when it is new.
constexpr void declare_choice(Model& m, std::string_view axis, std::string_view value) {
    auto at = m.axes.begin();
    while (at != m.axes.end() && at->name < axis) {
        ++at;
    }
    if (at == m.axes.end() || at->name != axis) {
        at = m.axes.insert(at, Axis{std::string(axis), {}});
    }
    if (!text::contains(at->choices, value)) {
        at->choices.emplace_back(value);
        std::ranges::sort(at->choices);
    }
}

// activations enumerates the assignments of the model's axes. With `partial` set, an axis may also
// be left without a choice.
constexpr std::vector<Activation> activations(const Model& m, bool partial) {
    std::vector<Activation> acts{Activation()};
    for (const Axis& axis : m.axes) {
        std::vector<Activation> next;
        for (const Activation& a : acts) {
            if (partial) {
                next.push_back(a);
            }
            for (const std::string& value : axis.choices) {
                next.push_back(a.with(axis.name, value));
            }
        }
        acts = std::move(next);
    }
    return acts;
}

// Translation maps the names of a model to the integers of a solver problem.
struct Translation {
    solver::Compiled compiled;
    // keys maps a key index to its name. Keys are numbered in the order of their first mention:
    // the sets, then every binding with its key before its dependencies, then the roots.
    std::vector<std::string> keys;
    // axes maps an axis index to its name.
    std::vector<std::string> axes;
    // choices maps an axis index and a choice index to the name of the choice.
    std::vector<std::vector<std::string>> choices;

    constexpr const solver::Problem& problem() const { return compiled.problem(); }

    // find_key returns the index of a key, or solver::none.
    constexpr solver::Index find_key(std::string_view name) const { return find(keys, name); }

    // key_index returns the index of a key. A name that the model does not mention violates a
    // precondition.
    constexpr solver::Index key_index(std::string_view name) const {
        const solver::Index key = find_key(name);
        if (key == solver::none) {
            throw std::invalid_argument("the model has no key " + std::string(name));
        }
        return key;
    }

    // find_axis returns the index of an axis, or solver::none.
    constexpr solver::Index find_axis(std::string_view name) const { return find(axes, name); }

    // find_choice returns the index of a choice of an axis, or solver::none.
    constexpr solver::Index find_choice(solver::Index axis, std::string_view value) const {
        return find(choices.at(position(axis)), value);
    }

    // activation converts a named activation to the solver's form.
    constexpr std::expected<solver::Activation, std::string> activation(const Activation& a) const {
        solver::Activation out(axes.size(), solver::unset);
        for (const Point& point : a.points()) {
            const solver::Index axis = find_axis(point.axis);
            if (axis == solver::none) {
                // an axis that no binding mentions cannot influence the plan
                continue;
            }
            const solver::Index choice = find_choice(axis, point.value);
            if (choice == solver::none) {
                return std::unexpected("unknown choice " + to_string(point));
            }
            out[position(axis)] = choice;
        }
        return out;
    }

  private:
    // find returns the last position of a name, as a map that was filled in this order would.
    static constexpr solver::Index find(const std::vector<std::string>& names, std::string_view name) {
        for (std::size_t i = names.size(); i > 0; --i) {
            if (names[i - 1] == name) {
                return static_cast<solver::Index>(i - 1);
            }
        }
        return solver::none;
    }
};

// translate builds the solver problem of a model. Keys that the model only mentions as
// dependencies or roots exist in the problem without bindings.
constexpr std::expected<Translation, std::string> translate(const Model& m) {
    for (std::size_t i = 1; i < m.axes.size(); ++i) {
        if (!(m.axes[i - 1].name < m.axes[i].name)) {
            throw std::logic_error("the axes of model " + m.id + " are not sorted by name");
        }
    }
    Translation t;
    auto key = [&t](std::string_view name) {
        const solver::Index known = t.find_key(name);
        if (known != solver::none) {
            return known;
        }
        t.keys.emplace_back(name);
        return static_cast<solver::Index>(t.keys.size() - 1);
    };
    solver::Problem p;
    for (const Axis& axis : m.axes) {
        t.axes.push_back(axis.name);
        t.choices.push_back(axis.choices);
        p.axes.push_back(static_cast<solver::Index>(axis.choices.size()));
    }
    std::vector<solver::Index> set_keys;
    for (const std::string& s : m.sets) {
        set_keys.push_back(key(s));
    }
    for (const Bind& b : m.binds) {
        solver::Binding sb;
        sb.key = key(b.key);
        switch (b.kind) {
        case Kind::plain:
            sb.kind = solver::Kind::define;
            break;
        case Kind::mutator:
            sb.kind = solver::Kind::mutate;
            break;
        case Kind::set_element:
            sb.kind = solver::Kind::element;
            break;
        default:
            throw std::logic_error("binding " + b.id + " has an unknown kind");
        }
        for (const Point& tag : b.tags) {
            const solver::Index axis = t.find_axis(tag.axis);
            if (axis == solver::none) {
                return std::unexpected("binding " + b.id + ": unknown axis " + tag.axis);
            }
            const solver::Index choice = t.find_choice(axis, tag.value);
            if (choice == solver::none) {
                return std::unexpected("binding " + b.id + ": unknown choice " + to_string(tag));
            }
            sb.tags.push_back(solver::Point{axis, choice});
        }
        for (const std::string& d : b.deps) {
            sb.deps.push_back(key(d));
        }
        p.bindings.push_back(std::move(sb));
    }
    for (const std::string& r : m.roots) {
        p.roots.push_back(key(r));
    }
    p.keys = static_cast<solver::Index>(t.keys.size());
    p.is_set.assign(t.keys.size(), false);
    for (solver::Index k : set_keys) {
        p.is_set[position(k)] = true;
    }
    p.provided.assign(t.keys.size(), false);
    p.fallback.assign(t.keys.size(), solver::none);
    std::expected<solver::Compiled, std::string> compiled = solver::compile(std::move(p));
    if (!compiled) {
        return std::unexpected(std::move(compiled.error()));
    }
    t.compiled = std::move(*compiled);
    return t;
}

// ---- the line protocol ----
//
// The line protocol understood by the Scala driver oracle/oracle.scala of Gore. Tokens are
// separated by one space and "-" is the empty list.
//
//     MODEL <id>
//     SET <key>
//     BIND <id> <key> <tags> <deps>
//     MUT <id> <key> <tags> <deps>
//     SETEL <id> <impl> <setkey> <tags> <deps>
//     ROOTS <keys>
//     ACT <id> <points>
//     VERIFY <id> <excluded conjunctions>
//     END
//
// and its answers, one line per ACT and VERIFY:
//
//     PLAN <model> <act> OK calls=<key>=<id>+<id>;... sets=<key>=[<id>+<id>];... imports=<key>,...
//     PLAN <model> <act> ERR <error classes>
//     VER <model> <verify> OK | FAIL <issue>@<key>;...
namespace protocol_words {

inline constexpr std::string_view model = "MODEL";
inline constexpr std::string_view set = "SET";
inline constexpr std::string_view bind = "BIND";
inline constexpr std::string_view mutator = "MUT";
inline constexpr std::string_view set_element = "SETEL";
inline constexpr std::string_view roots = "ROOTS";
inline constexpr std::string_view activation = "ACT";
inline constexpr std::string_view verify = "VERIFY";
inline constexpr std::string_view end = "END";
inline constexpr std::string_view plan = "PLAN";
inline constexpr std::string_view verdict = "VER";
inline constexpr std::string_view empty_list = "-";
inline constexpr std::string_view comment = "#";
inline constexpr std::string_view section = "== ";
inline constexpr std::string_view input_section = "INPUT";
inline constexpr std::string_view output_section = "OUTPUT";
// refused is the whole answer of a planner that did not plan; a recorded refusal goes on with the
// classes of the errors.
inline constexpr std::string_view refused = "ERR";
// planned begins the answer of a planner that planned.
inline constexpr std::string_view planned = "OK ";

// The number of tokens of every line that the parser reads: the word and what follows it.
namespace tokens {

inline constexpr std::size_t model = 2;
inline constexpr std::size_t set = 2;
// BIND and MUT have an identifier, a key, tags and dependencies.
inline constexpr std::size_t bind = 5;
// SETEL has an implementation as well.
inline constexpr std::size_t set_element = 6;
inline constexpr std::size_t roots = 2;
inline constexpr std::size_t activation = 3;
inline constexpr std::size_t verify = 3;
inline constexpr std::size_t end = 1;
// PLAN has a model, an activation, and an answer with spaces of its own.
inline constexpr std::size_t plan = 4;

}  // namespace tokens

}  // namespace protocol_words

constexpr std::string tags_string(const std::vector<Point>& tags) {
    if (tags.empty()) {
        return std::string(protocol_words::empty_list);
    }
    std::vector<std::string> rendered;
    for (const Point& tag : tags) {
        rendered.push_back(to_string(tag));
    }
    std::ranges::sort(rendered);
    return text::join(rendered, ",");
}

constexpr std::string list_string(const std::vector<std::string>& xs) {
    if (xs.empty()) {
        return std::string(protocol_words::empty_list);
    }
    return text::join(xs, ",");
}

// Exclusions are the forbidden conjunctions of one VERIFY request.
using Exclusions = std::vector<std::vector<Point>>;

// protocol renders the model and the requests about it.
constexpr std::string protocol(const Model& m, const std::vector<Activation>& acts,
                               const std::vector<Exclusions>& verify) {
    namespace w = protocol_words;
    std::string out;
    auto line = [&out](std::initializer_list<std::string_view> tokens) {
        bool first = true;
        for (std::string_view token : tokens) {
            if (!first) {
                out += ' ';
            }
            first = false;
            out += token;
        }
        out += '\n';
    };
    line({w::model, m.id});
    for (const std::string& s : m.sets) {
        line({w::set, s});
    }
    for (const Bind& b : m.binds) {
        switch (b.kind) {
        case Kind::plain:
            line({w::bind, b.id, b.key, tags_string(b.tags), list_string(b.deps)});
            break;
        case Kind::mutator:
            line({w::mutator, b.id, b.key, tags_string(b.tags), list_string(b.deps)});
            break;
        case Kind::set_element:
            // every element has an implementation of its own
            line({w::set_element, b.id, b.id, b.key, tags_string(b.tags), list_string(b.deps)});
            break;
        default:
            throw std::logic_error("binding " + b.id + " has an unknown kind");
        }
    }
    line({w::roots, list_string(m.roots)});
    for (std::size_t i = 0; i < acts.size(); ++i) {
        line({w::activation, "a" + text::decimal(i), acts[i].to_string()});
    }
    for (std::size_t i = 0; i < verify.size(); ++i) {
        std::vector<std::string> conjunctions;
        for (const std::vector<Point>& conjunction : verify[i]) {
            std::vector<std::string> rendered;
            for (const Point& point : conjunction) {
                rendered.push_back(to_string(point));
            }
            std::ranges::sort(rendered);
            conjunctions.push_back(text::join(rendered, "+"));
        }
        line({w::verify, "v" + text::decimal(i), list_string(conjunctions)});
    }
    line({w::end});
    return out;
}

// Case is one recorded answer of the upstream planner.
struct Case {
    // model is the position of the model in Corpus::models.
    std::size_t model = 0;
    std::string act_id;
    Activation activation;
    // upstream is "ERR" or the "OK calls=... sets=... imports=..." line.
    std::string upstream;
};

// Corpus is a recorded run of the oracle.
struct Corpus {
    std::vector<std::string> header;
    std::vector<Model> models;
    std::vector<Case> cases;
};

constexpr std::vector<std::string> parse_list(std::string_view s) {
    if (s == protocol_words::empty_list) {
        return {};
    }
    return text::split(s, ',');
}

constexpr std::expected<std::vector<Point>, std::string> parse_points(std::string_view s) {
    std::vector<Point> out;
    for (const std::string& p : parse_list(s)) {
        const text::Cut c = text::cut(p, ':');
        if (!c.found) {
            return std::unexpected("bad point \"" + p + "\"");
        }
        out.push_back(Point{std::string(c.before), std::string(c.after)});
    }
    return out;
}

// parse_corpus reads a corpus: comment lines, then "== INPUT" with the protocol text, then
// "== OUTPUT" with the oracle's answers.
inline std::expected<Corpus, std::string> parse_corpus(std::string_view source) {
    namespace w = protocol_words;
    Corpus c;
    struct Pending {
        std::size_t model;
        std::string id;
        Activation act;
    };
    std::vector<Pending> order;
    std::unordered_map<std::string, std::string> answers;
    constexpr std::size_t no_model = static_cast<std::size_t>(-1);
    std::size_t cur = no_model;
    std::string section;
    std::size_t n = 0;
    for (std::string_view line : text::lines(source)) {
        ++n;
        auto fail = [n](const std::string& why) {
            return std::unexpected("corpus line " + text::decimal(n) + ": " + why);
        };
        auto quoted = [line] { return "\"" + std::string(line) + "\""; };
        if (line.empty()) {
            continue;
        }
        if (line.starts_with(w::comment)) {
            c.header.emplace_back(text::trim_space(text::trim_prefix(line, w::comment)));
            continue;
        }
        if (line.starts_with(w::section)) {
            section = text::trim_prefix(line, w::section);
            continue;
        }
        const std::vector<std::string> f = text::split(line, ' ');
        if (section == w::input_section) {
            if (f[0] == w::model && f.size() == w::tokens::model) {
                c.models.push_back(Model{f[1], {}, {}, {}, {}});
                cur = c.models.size() - 1;
            } else if (cur == no_model) {
                return fail(f[0] + " outside a model");
            } else if (f[0] == w::set && f.size() == w::tokens::set) {
                c.models[cur].sets.push_back(f[1]);
            } else if (((f[0] == w::bind || f[0] == w::mutator) && f.size() == w::tokens::bind) ||
                       (f[0] == w::set_element && f.size() == w::tokens::set_element)) {
                Bind b{f[1], Kind::plain, f[2], {}, {}};
                std::size_t rest = 3;
                if (f[0] == w::mutator) {
                    b.kind = Kind::mutator;
                } else if (f[0] == w::set_element) {
                    if (f[2] != f[1]) {
                        return fail("element " + f[1] + " shares the implementation " + f[2] +
                                    ": not representable here");
                    }
                    b.kind = Kind::set_element;
                    b.key = f[3];
                    rest = 4;
                }
                std::expected<std::vector<Point>, std::string> tags = parse_points(f[rest]);
                if (!tags) {
                    return fail(tags.error());
                }
                b.tags = std::move(*tags);
                b.deps = parse_list(f[rest + 1]);
                for (const Point& tag : b.tags) {
                    declare_choice(c.models[cur], tag.axis, tag.value);
                }
                c.models[cur].binds.push_back(std::move(b));
            } else if (f[0] == w::roots && f.size() == w::tokens::roots) {
                c.models[cur].roots = parse_list(f[1]);
            } else if (f[0] == w::activation && f.size() == w::tokens::activation) {
                std::expected<std::vector<Point>, std::string> points = parse_points(f[2]);
                if (!points) {
                    return fail(points.error());
                }
                Activation a;
                for (const Point& point : *points) {
                    a.set(point.axis, point.value);
                }
                order.push_back(Pending{cur, f[1], std::move(a)});
            } else if (f[0] == w::verify && f.size() == w::tokens::verify) {
                // answers of the upstream verifier are not conformance targets
            } else if (f[0] == w::end && f.size() == w::tokens::end) {
                cur = no_model;
            } else {
                return fail("unexpected input line " + quoted());
            }
        } else if (section == w::output_section) {
            if (f[0] == w::plan) {
                const std::vector<std::string> parts = text::split_n(line, ' ', w::tokens::plan);
                if (parts.size() != w::tokens::plan) {
                    return fail("unexpected answer " + quoted());
                }
                std::string answer = parts[3];
                if (answer.starts_with(w::refused)) {
                    answer = w::refused;
                } else if (!answer.starts_with(w::planned)) {
                    return fail("the oracle neither planned nor refused: " + quoted());
                }
                answers[parts[1] + " " + parts[2]] = std::move(answer);
            } else if (f[0] == w::verdict) {
                // not a conformance target either
            } else {
                return fail("unexpected answer " + quoted());
            }
        } else {
            return fail("line outside a section: " + quoted());
        }
    }
    for (Pending& p : order) {
        const std::string& model_id = c.models[p.model].id;
        const auto answer = answers.find(model_id + " " + p.id);
        if (answer == answers.end()) {
            return std::unexpected("no answer for model " + model_id + " activation " + p.id);
        }
        c.cases.push_back(Case{p.model, std::move(p.id), std::move(p.act), answer->second});
    }
    return c;
}

// upstream_view renders a solution the way the oracle prints an upstream plan, so the two can be
// compared as strings.
//
// Upstream turns a reached key without a binding into an import and still returns a plan; here
// that is a missing-binding issue. Every other issue corresponds to an upstream error.
constexpr std::string upstream_view(const Model& m, const Translation& t, const solver::Solution& sol) {
    std::vector<bool> missing(t.keys.size(), false);
    for (const solver::Issue& issue : sol.issues) {
        if (issue.kind != solver::IssueKind::missing) {
            return std::string(protocol_words::refused);
        }
        missing.at(position(issue.key)) = true;
    }
    std::vector<std::string> calls;
    std::vector<std::string> sets;
    std::vector<std::string> imports;
    std::vector<std::string> names = t.keys;
    std::ranges::sort(names);
    for (const std::string& name : names) {
        const std::size_t k = position(t.key_index(name));
        if (missing[k]) {
            imports.push_back(name);
        } else if (sol.status.at(k) != solver::Status::bound) {
            // neither planned nor imported: upstream does not mention the key
        } else if (t.problem().is_set.at(k)) {
            std::vector<std::string> ids;
            for (solver::Index e : sol.members.at(k)) {
                ids.push_back(m.binds.at(position(e)).id);
            }
            std::ranges::sort(ids);
            sets.push_back(name + "=[" + text::join(ids, "+") + "]");
        } else {
            std::vector<std::string> ids{m.binds.at(position(sol.def.at(k))).id};
            for (solver::Index mutator : sol.mutators.at(k)) {
                ids.push_back(m.binds.at(position(mutator)).id);
            }
            std::ranges::sort(ids);
            calls.push_back(name + "=" + text::join(ids, "+"));
        }
    }
    std::ranges::sort(sets);
    return std::string(protocol_words::planned) + "calls=" + text::join(calls, ";") + " sets=" + text::join(sets, ";") +
           " imports=" + text::join(imports, ",");
}

// upstream_module_wide_failure reports whether upstream refuses to plan because of a set element
// or a mutator anywhere in the module whose axis has no choice. Upstream makes that check before it
// knows what the roots reach; this port makes it for reached keys only.
constexpr bool upstream_module_wide_failure(const Model& m, const Translation& t, const solver::Activation& act) {
    for (std::size_t i = 0; i < m.binds.size(); ++i) {
        if (m.binds[i].kind == Kind::plain) {
            continue;
        }
        if (solver::eval(t.problem().bindings.at(i).tags, act).state == solver::State::undetermined) {
            return true;
        }
    }
    return false;
}

// ---- random models ----

// GenOptions shapes random models.
struct GenOptions {
    bool sets;
    bool mutators;
    // max_keys and max_axes bound the size.
    int max_keys;
    int max_axes;
};

// The bounds of a model when a test does not ask for larger ones.
inline constexpr int default_max_keys = 6;
inline constexpr int default_max_axes = 3;

// The numbers that shape a random model.
namespace generated {

// An axis has two choices and, in half of the cases, a third one.
inline constexpr int least_choices = 2;
inline constexpr int choice_rounds = 2;
// A model has at least two keys.
inline constexpr int least_keys = 2;
inline constexpr double set_probability = 0.25;
inline constexpr double dependency_probability = 0.35;
inline constexpr double mutated_key_probability = 0.25;
inline constexpr double second_root_probability = 0.3;
// The probability of a tag per axis, by the kind of the binding.
inline constexpr double element_tag_probability = 0.35;
inline constexpr double definition_tag_probability = 0.45;
inline constexpr double mutator_tag_probability = 0.3;
// The bounds of the draws that end the loops over the bindings of a key.
inline constexpr int element_rounds = 4;
inline constexpr int alternative_rounds = 3;
inline constexpr int mutator_rounds = 2;
inline constexpr int definition_rounds = 5;

}  // namespace generated

// generate builds a random acyclic model.
//
// Two shapes that upstream accepts are left out on purpose, because Gore and this port define them
// differently: set elements that share one implementation, and mutators of a key that may have no
// definition. Every mutated key has an untagged definition.
//
// A loop whose condition draws a number draws it anew before every round, as the original does:
// the number of rounds is not uniform.
inline Model generate(sampling::Source& r, std::string id, const GenOptions& o) {
    namespace g = generated;
    using text::decimal;
    const int axes = 1 + r.intn(o.max_axes);
    std::vector<std::string> axis_names;
    std::vector<std::vector<std::string>> pool;
    for (int i = 0; i < axes; ++i) {
        axis_names.push_back("x" + decimal(i));
        pool.emplace_back();
        for (int j = 0; j < g::least_choices + r.intn(g::choice_rounds); ++j) {
            pool.back().push_back("v" + decimal(j));
        }
    }
    auto rand_tags = [&](double probability) {
        std::vector<Point> tags;
        for (std::size_t axis = 0; axis < axis_names.size(); ++axis) {
            if (r.float64() < probability) {
                const std::vector<std::string>& values = pool[axis];
                const int value = r.intn(static_cast<int>(values.size()));
                tags.push_back(Point{axis_names[axis], values[static_cast<std::size_t>(value)]});
            }
        }
        return tags;
    };
    const int keys = g::least_keys + r.intn(o.max_keys - 1);
    Model m;
    m.id = std::move(id);
    int sequence = 0;
    auto next_id = [&sequence](std::string_view prefix) {
        ++sequence;
        return std::string(prefix) + decimal(sequence);
    };
    std::vector<bool> is_set(static_cast<std::size_t>(keys), false);
    auto name = [&is_set](int i) { return (is_set[static_cast<std::size_t>(i)] ? "s" : "k") + decimal(i); };
    for (int i = 0; i < keys; ++i) {
        is_set[static_cast<std::size_t>(i)] = o.sets && r.float64() < g::set_probability;
    }
    auto rand_deps = [&](int i) {
        std::vector<std::string> deps;
        for (int j = i + 1; j < keys; ++j) {
            if (r.float64() < g::dependency_probability) {
                deps.push_back(name(j));
            }
        }
        return deps;
    };
    // the identifier is taken first, then the tags are drawn, then the dependencies
    auto bind = [&](std::string_view prefix, Kind kind, int i, double tag_probability) {
        Bind b;
        b.id = next_id(prefix);
        b.kind = kind;
        b.key = name(i);
        b.tags = rand_tags(tag_probability);
        b.deps = rand_deps(i);
        m.binds.push_back(std::move(b));
    };
    for (int i = 0; i < keys; ++i) {
        if (is_set[static_cast<std::size_t>(i)]) {
            m.sets.push_back(name(i));
            for (int e = 0; e < r.intn(g::element_rounds); ++e) {
                bind("e", Kind::set_element, i, g::element_tag_probability);
            }
        } else if (o.mutators && r.float64() < g::mutated_key_probability) {
            Bind untagged;
            untagged.id = next_id("b");
            untagged.kind = Kind::plain;
            untagged.key = name(i);
            untagged.deps = rand_deps(i);
            m.binds.push_back(std::move(untagged));
            // tagged alternatives beside the default
            for (int q = 0; q < r.intn(g::alternative_rounds); ++q) {
                bind("b", Kind::plain, i, g::definition_tag_probability);
            }
            for (int q = 0; q < 1 + r.intn(g::mutator_rounds); ++q) {
                bind("m", Kind::mutator, i, g::mutator_tag_probability);
            }
        } else {
            for (int q = 0; q < r.intn(g::definition_rounds); ++q) {
                bind("b", Kind::plain, i, g::definition_tag_probability);
            }
        }
    }
    m.roots = {name(0)};
    if (keys > g::least_keys && r.float64() < g::second_root_probability) {
        m.roots.push_back(name(1));
    }
    for (const Bind& b : m.binds) {
        for (const Point& tag : b.tags) {
            declare_choice(m, tag.axis, tag.value);
        }
    }
    return m;
}

}  // namespace conformance

// A small notation for hand-written models: the functions that internal/solver/solve_test.go of
// Gore begins with.
namespace notation {

namespace solver = dicxx::solver;

// pts reads points written as "axis:value" and separated by white space.
constexpr std::vector<conformance::Point> pts(std::string_view s) {
    std::vector<conformance::Point> out;
    for (const std::string& p : conformance::text::fields(s)) {
        const conformance::text::Cut c = conformance::text::cut(p, ':');
        if (!c.found) {
            throw std::invalid_argument("a point is written axis:value, not " + p);
        }
        out.push_back(conformance::Point{std::string(c.before), std::string(c.after)});
    }
    return out;
}

constexpr conformance::Activation act(std::string_view s) {
    conformance::Activation a;
    for (const conformance::Point& p : pts(s)) {
        a.set(p.axis, p.value);
    }
    return a;
}

template <std::convertible_to<std::string_view>... Deps>
constexpr conformance::Bind def(std::string_view id, std::string_view key, std::string_view tags, const Deps&... deps) {
    return conformance::Bind{std::string(id), conformance::Kind::plain, std::string(key), pts(tags),
                             {std::string(std::string_view(deps))...}};
}

template <std::convertible_to<std::string_view>... Deps>
constexpr conformance::Bind mut(std::string_view id, std::string_view key, std::string_view tags, const Deps&... deps) {
    return conformance::Bind{std::string(id), conformance::Kind::mutator, std::string(key), pts(tags),
                             {std::string(std::string_view(deps))...}};
}

template <std::convertible_to<std::string_view>... Deps>
constexpr conformance::Bind elem(std::string_view id, std::string_view set, std::string_view tags,
                                 const Deps&... deps) {
    return conformance::Bind{std::string(id), conformance::Kind::set_element, std::string(set), pts(tags),
                             {std::string(std::string_view(deps))...}};
}

// model builds a model whose axes have exactly the choices its bindings mention.
constexpr conformance::Model model(std::string_view roots, std::string_view sets,
                                   std::vector<conformance::Bind> binds) {
    conformance::Model m;
    m.id = "m";
    m.roots = conformance::text::fields(roots);
    m.sets = conformance::text::fields(sets);
    m.binds = std::move(binds);
    for (const conformance::Bind& b : m.binds) {
        for (const conformance::Point& tag : b.tags) {
            conformance::declare_choice(m, tag.axis, tag.value);
        }
    }
    return m;
}

// declare adds choices that no binding mentions.
template <std::convertible_to<std::string_view>... Values>
constexpr conformance::Model& declare(conformance::Model& m, std::string_view axis, const Values&... values) {
    (conformance::declare_choice(m, axis, std::string_view(values)), ...);
    return m;
}

// Planned is a model as the solver sees it, and its plan under one activation.
struct Planned {
    conformance::Translation translation;
    solver::Solution solution;
};

// plan translates a model and plans it under a named activation: the function `solve` of the
// original. A choice that the activation names and no binding mentions is still a choice of the
// axis: it is declared in the model first.
constexpr std::expected<Planned, std::string> plan(conformance::Model& m, const conformance::Activation& a) {
    std::expected<conformance::Translation, std::string> tr = conformance::translate(m);
    if (!tr) {
        return std::unexpected(std::move(tr.error()));
    }
    for (const conformance::Point& point : a.points()) {
        if (conformance::has_axis(m, point.axis) &&
            !conformance::text::contains(conformance::choices(m, point.axis), point.value)) {
            declare(m, point.axis, point.value);
            tr = conformance::translate(m);
            if (!tr) {
                return std::unexpected(std::move(tr.error()));
            }
        }
    }
    std::expected<solver::Activation, std::string> sa = tr->activation(a);
    if (!sa) {
        return std::unexpected(std::move(sa.error()));
    }
    std::expected<solver::Solution, std::string> sol = solver::solve(tr->compiled, *sa);
    if (!sol) {
        return std::unexpected(std::move(sol.error()));
    }
    return Planned{std::move(*tr), std::move(*sol)};
}

// failed is what `render` shows for a plan that upstream would refuse.
inline constexpr std::string_view failed = "FAIL";

// render prints a solution compactly: "FAIL", or the selections "key=id", the sets "set=[a+b]" and
// the unbound keys "import:key", sorted.
constexpr std::string render(const conformance::Model& m, const conformance::Translation& tr,
                             const solver::Solution& sol) {
    namespace w = conformance::protocol_words;
    const std::string view = conformance::upstream_view(m, tr, sol);
    if (view == w::refused) {
        return std::string(failed);
    }
    std::vector<std::string> parts;
    for (const std::string& section : conformance::text::fields(conformance::text::trim_prefix(view, w::planned))) {
        const conformance::text::Cut c = conformance::text::cut(section, '=');
        if (c.after.empty()) {
            continue;
        }
        const bool imports = c.before == "imports";
        for (const std::string& item : conformance::text::split(c.after, imports ? ',' : ';')) {
            parts.push_back(imports ? "import:" + item : item);
        }
    }
    std::ranges::sort(parts);
    return conformance::text::join(parts, " ");
}

// kinds lists the kinds of the issues of a solution.
constexpr std::string kinds(const solver::Solution& sol) {
    std::vector<std::string> names;
    for (const solver::Issue& issue : sol.issues) {
        names.emplace_back(solver::to_string(issue.kind));
    }
    return conformance::text::join(names, "; ");
}

// conjunction converts points of the notation to the solver's form, for an exclusion. An axis or a
// choice that the model does not have violates a precondition.
constexpr std::vector<solver::Point> conjunction(const conformance::Translation& tr, std::string_view points) {
    std::vector<solver::Point> out;
    for (const conformance::Point& point : pts(points)) {
        const solver::Index axis = tr.find_axis(point.axis);
        if (axis == solver::none) {
            throw std::invalid_argument("the model has no axis " + point.axis);
        }
        const solver::Index choice = tr.find_choice(axis, point.value);
        if (choice == solver::none) {
            throw std::invalid_argument("the axis " + point.axis + " has no choice " + point.value);
        }
        out.push_back(solver::Point{axis, choice});
    }
    return out;
}

// unused_ids lists the identifiers of the bindings that a verdict calls unused, sorted.
constexpr std::string unused_ids(const conformance::Model& m, const solver::Verdict& v) {
    std::vector<std::string> ids;
    for (solver::Index b : v.unused) {
        ids.push_back(m.binds.at(conformance::position(b)).id);
    }
    std::ranges::sort(ids);
    return conformance::text::join(ids, " ");
}

}  // namespace notation
