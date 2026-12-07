// The corpus of answers of Gore's solver: the text that tools/record-gore/main.go records, read
// into the types of dicxx::solver.
//
// corpus/README.md describes the grammar. The parser accepts nothing else: every line is consumed
// by the rule that expects it, so a line that no rule expects is an error and is not skipped.
#pragma once

#include <array>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "dicxx/solver/problem.hpp"
#include "dicxx/solver/solve.hpp"
#include "dicxx/solver/verify.hpp"

namespace gore {

using dicxx::solver::Index;

// The words of the grammar that are not keywords of a line.
inline constexpr std::string_view corpus_name = "gore-solver";
inline constexpr int format_version = 1;
// absent stands for `none` and for `unset`, and for a list without elements where a list is one token.
inline constexpr std::string_view absent = "-";
inline constexpr char token_separator = ' ';
inline constexpr char line_separator = '\n';
inline constexpr char list_separator = ',';
inline constexpr char point_separator = ':';
inline constexpr std::string_view decimal_digits = "0123456789";
inline constexpr std::string_view hexadecimal_digits = "0123456789abcdef";
inline constexpr std::string_view name_characters = "abcdefghijklmnopqrstuvwxyz0123456789-";
// The numbers of hexadecimal digits of a Git revision and of a SHA-256 digest.
inline constexpr std::size_t revision_digits = 40;
inline constexpr std::size_t digest_digits = 64;

// Name pairs a token of the grammar with the value it stands for.
template <class V> struct Name {
    std::string_view token;
    V value;
};

inline constexpr std::array<Name<dicxx::solver::Kind>, 3> kind_names{{
    {"define", dicxx::solver::Kind::define},
    {"mutate", dicxx::solver::Kind::mutate},
    {"element", dicxx::solver::Kind::element},
}};

inline constexpr std::array<Name<dicxx::solver::Status>, 5> status_names{{
    {"u", dicxx::solver::Status::unreached},
    {"b", dicxx::solver::Status::bound},
    {"i", dicxx::solver::Status::imported},
    {"d", dicxx::solver::Status::delegated},
    {"f", dicxx::solver::Status::failed},
}};

inline constexpr std::array<Name<dicxx::solver::IssueKind>, 6> issue_names{{
    {"missing", dicxx::solver::IssueKind::missing},
    {"conflict", dicxx::solver::IssueKind::conflict},
    {"undetermined-element", dicxx::solver::IssueKind::undetermined_element},
    {"undetermined-mutator", dicxx::solver::IssueKind::undetermined_mutator},
    {"mutator-without-definition", dicxx::solver::IssueKind::mutator_without_definition},
    {"cycle", dicxx::solver::IssueKind::cycle},
}};

inline constexpr std::array<Name<bool>, 2> flag_names{{{"0", false}, {"1", true}}};

// Header is the first lines of a corpus: where it comes from and how much it holds.
struct Header {
    // revision is the commit of Gore whose solver gave the answers.
    std::string revision;
    // recorder is the SHA-256 digest of the program that recorded the corpus.
    std::string recorder;
    std::int64_t problem_seed = 0;
    std::int64_t activation_seed = 0;
    std::int64_t scale_seed = 0;
    std::size_t problems = 0;
    std::size_t solutions = 0;
    std::size_t verdicts = 0;
};

// Solved is an activation with the solution that Gore planned under it.
struct Solved {
    // line is the line of the corpus on which the question stands.
    std::size_t line = 0;
    dicxx::solver::Activation activation;
    dicxx::solver::Solution solution;
};

// Verified is a budget with the verdict that Gore reached within it. The member `all` of the
// verdict holds every finding in the order in which Gore's OnFinding received it.
struct Verified {
    std::size_t line = 0;
    int budget = 0;
    dicxx::solver::Verdict verdict;
};

// Record is a problem with the questions that were asked about it and Gore's answers.
struct Record {
    std::string name;
    std::size_t line = 0;
    // protocol is the text of the problem and of its exclusions as the corpus has it.
    std::string protocol;
    dicxx::solver::Problem problem;
    // excluded is the `excluded` of every verification of the problem.
    std::vector<std::vector<dicxx::solver::Point>> excluded;
    std::vector<Solved> solved;
    std::vector<Verified> verified;
};

// Corpus is a recorded file: its header and its records in the order of the text.
struct Corpus {
    Header header;
    std::vector<Record> records;
};

namespace detail {

// SyntaxError is thrown at a line that the grammar does not allow.
struct SyntaxError {
    std::size_t line;
    std::string what;
};

// Fields are the tokens of one line. They are consumed from the first to the last.
class Fields {
  public:
    Fields(std::size_t line, std::string_view text) : line_(line) {
        std::size_t begin = 0;
        while (true) {
            std::size_t end = text.find(token_separator, begin);
            std::string_view token = text.substr(begin, end == std::string_view::npos ? end : end - begin);
            if (token.empty()) {
                fail("tokens are separated by single spaces and no line is empty");
            }
            tokens_.push_back(token);
            if (end == std::string_view::npos) {
                break;
            }
            begin = end + 1;
        }
    }

    [[noreturn]] void fail(std::string what) const { throw SyntaxError{line_, std::move(what)}; }

    bool more() const { return next_ < tokens_.size(); }

    // at reports that the next token is the given word.
    bool at(std::string_view word) const { return more() && tokens_[next_] == word; }

    std::string_view token() {
        if (!more()) {
            fail("the line ends too early");
        }
        return tokens_[next_++];
    }

    // word consumes a token that must be the given one.
    void word(std::string_view expected) {
        std::string_view found = token();
        if (found != expected) {
            fail(std::format("\"{}\" where \"{}\" is expected", found, expected));
        }
    }

    // end checks that the line has no more tokens.
    void end() const {
        if (more()) {
            fail(std::format("unexpected \"{}\" at the end of the line", tokens_[next_]));
        }
    }

    // number parses a decimal number without a sign and without leading zeros.
    template <std::integral N> N number(std::string_view token) const {
        N value{};
        bool digits = !token.empty() && token.find_first_not_of(decimal_digits) == std::string_view::npos;
        bool canonical = digits && (token.size() == 1 || token.front() != decimal_digits.front());
        if (canonical) {
            std::from_chars_result result = std::from_chars(token.data(), token.data() + token.size(), value);
            canonical = result.ec == std::errc{} && result.ptr == token.data() + token.size();
        }
        if (!canonical) {
            fail(std::format("\"{}\" is not a number", token));
        }
        return value;
    }

    Index num() { return number<Index>(token()); }

    // opt consumes an index or the token of absence.
    Index opt() {
        std::string_view found = token();
        return found == absent ? dicxx::solver::none : number<Index>(found);
    }

    // nums consumes numbers up to the given word, which stays, or up to the end of the line.
    std::vector<Index> nums(std::string_view until) {
        std::vector<Index> out;
        while (more() && !at(until)) {
            out.push_back(num());
        }
        return out;
    }

    // expect checks that the line has at least the given number of tokens left.
    void expect(std::size_t count) const {
        if (tokens_.size() - next_ < count) {
            fail("the line ends too early");
        }
    }

    // opts consumes one index or absence per element.
    std::vector<Index> opts(std::size_t count) {
        expect(count);
        std::vector<Index> out;
        out.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            out.push_back(opt());
        }
        return out;
    }

    // list consumes a list that is one token.
    std::vector<Index> list() {
        std::string_view found = token();
        std::vector<Index> out;
        if (found == absent) {
            return out;
        }
        std::size_t begin = 0;
        while (true) {
            std::size_t end = found.find(list_separator, begin);
            out.push_back(number<Index>(found.substr(begin, end == std::string_view::npos ? end : end - begin)));
            if (end == std::string_view::npos) {
                break;
            }
            begin = end + 1;
        }
        return out;
    }

    // points consumes points up to the given word, which stays, or up to the end of the line.
    std::vector<dicxx::solver::Point> points(std::string_view until) {
        std::vector<dicxx::solver::Point> out;
        while (more() && !at(until)) {
            std::string_view found = token();
            std::size_t separator = found.find(point_separator);
            if (separator == std::string_view::npos) {
                fail(std::format("\"{}\" is not a point", found));
            }
            out.push_back(dicxx::solver::Point{number<Index>(found.substr(0, separator)),
                                               number<Index>(found.substr(separator + 1))});
        }
        return out;
    }

    // value consumes a token that names a value.
    template <class V, std::size_t N> V value(const std::array<Name<V>, N>& names) {
        std::string_view found = token();
        for (const Name<V>& name : names) {
            if (name.token == found) {
                return name.value;
            }
        }
        fail(std::format("unknown token \"{}\"", found));
    }

    // values consumes one named value per element.
    template <class V, std::size_t N> std::vector<V> values(const std::array<Name<V>, N>& names, std::size_t count) {
        expect(count);
        std::vector<V> out;
        out.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            out.push_back(value(names));
        }
        return out;
    }

    // digits consumes a token of the given number of hexadecimal digits in lower case.
    std::string digits(std::size_t count) {
        std::string_view found = token();
        if (found.size() != count || found.find_first_not_of(hexadecimal_digits) != std::string_view::npos) {
            fail(std::format("\"{}\" is not a hexadecimal number of {} digits", found, count));
        }
        return std::string(found);
    }

    // issue consumes an issue. In a finding the word "cube" follows it.
    dicxx::solver::Issue issue() {
        dicxx::solver::Issue out;
        out.kind = value(issue_names);
        word("key");
        out.key = num();
        word("bindings");
        out.bindings = nums("axis");
        word("axis");
        out.axis = opt();
        word("cycle");
        out.cycle = nums("cube");
        return out;
    }

    dicxx::solver::Finding finding(std::size_t axes) {
        dicxx::solver::Finding out;
        out.issue = issue();
        word("cube");
        out.cube = opts(axes);
        word("example");
        out.example = opts(axes);
        word("regions");
        out.regions = number<int>(token());
        end();
        return out;
    }

  private:
    std::size_t line_;
    std::vector<std::string_view> tokens_;
    std::size_t next_ = 0;
};

// Reader reads a corpus line by line.
class Reader {
  public:
    explicit Reader(std::string_view text) : text_(text) {
        if (text.empty() || text.back() != line_separator) {
            throw SyntaxError{0, "the last line is not terminated"};
        }
        std::size_t begin = 0;
        while (begin < text.size()) {
            std::size_t end = text.find(line_separator, begin);
            lines_.push_back(Line{begin, end});
            begin = end + 1;
        }
    }

    // done reports that every line was consumed.
    bool done() const { return next_ == lines_.size(); }

    // at reports that the next line begins with the keyword.
    bool at(std::string_view keyword) const {
        if (done()) {
            return false;
        }
        std::string_view line = text(lines_[next_]);
        return line.substr(0, line.find(token_separator)) == keyword;
    }

    // take consumes the next line, which must begin with the keyword.
    Fields take(std::string_view keyword) {
        if (done()) {
            throw SyntaxError{next_ + 1, std::format("the text ends where a line \"{}\" is expected", keyword)};
        }
        Fields fields(next_ + 1, text(lines_[next_]));
        ++next_;
        fields.word(keyword);
        return fields;
    }

    Header header() {
        Header out;
        Fields f = take("corpus");
        f.word(corpus_name);
        f.word(std::format("{}", format_version));
        f.end();
        f = take("gore");
        out.revision = f.digits(revision_digits);
        f.end();
        f = take("recorder");
        out.recorder = f.digits(digest_digits);
        f.end();
        f = take("seeds");
        f.word("problems");
        out.problem_seed = f.number<std::int64_t>(f.token());
        f.word("activations");
        out.activation_seed = f.number<std::int64_t>(f.token());
        f.word("scale");
        out.scale_seed = f.number<std::int64_t>(f.token());
        f.end();
        f = take("counts");
        f.word("problems");
        out.problems = f.number<std::size_t>(f.token());
        f.word("solutions");
        out.solutions = f.number<std::size_t>(f.token());
        f.word("verdicts");
        out.verdicts = f.number<std::size_t>(f.token());
        f.end();
        return out;
    }

    Record record() {
        Record out;
        const std::size_t first = next_;
        Fields f = take("problem");
        out.line = next_;
        out.name = std::string(f.token());
        if (out.name.find_first_not_of(name_characters) != std::string::npos) {
            f.fail(std::format("\"{}\" is not a name", out.name));
        }
        f.end();
        dicxx::solver::Problem& p = out.problem;

        f = take("axes");
        p.axes = f.nums("");
        f = take("keys");
        p.keys = f.num();
        f.end();
        const std::size_t keys = static_cast<std::size_t>(p.keys);
        const std::size_t axes = p.axes.size();
        f = take("sets");
        p.is_set = f.values(flag_names, keys);
        f.end();
        f = take("provided");
        p.provided = f.values(flag_names, keys);
        f.end();
        f = take("fallback");
        p.fallback = f.opts(keys);
        f.end();
        f = take("roots");
        p.roots = f.nums("");
        while (at("binding")) {
            f = take("binding");
            dicxx::solver::Binding binding;
            binding.key = f.num();
            binding.kind = f.value(kind_names);
            f.word("tags");
            binding.tags = f.points("deps");
            f.word("deps");
            binding.deps = f.nums("");
            p.bindings.push_back(std::move(binding));
        }
        while (at("exclusion")) {
            f = take("exclusion");
            out.excluded.push_back(f.points(""));
            if (out.excluded.back().empty()) {
                f.fail("an exclusion has at least one point");
            }
        }
        out.protocol = std::string(text_.substr(lines_[first].begin, lines_[next_ - 1].end - lines_[first].begin));

        while (at("solve")) {
            Solved solved;
            f = take("solve");
            solved.line = next_;
            solved.activation = f.opts(axes);
            f.end();
            dicxx::solver::Solution& s = solved.solution;
            f = take("status");
            s.status = f.values(status_names, keys);
            f.end();
            f = take("def");
            s.def = f.opts(keys);
            f.end();
            f = take("mutators");
            for (std::size_t k = 0; k < keys; ++k) {
                s.mutators.push_back(f.list());
            }
            f.end();
            f = take("members");
            for (std::size_t k = 0; k < keys; ++k) {
                s.members.push_back(f.list());
            }
            f.end();
            f = take("order");
            s.order = f.nums("");
            f = take("parent");
            s.parent = f.opts(keys);
            f.end();
            f = take("undetermined");
            s.undetermined = f.nums("");
            while (at("issue")) {
                f = take("issue");
                s.issues.push_back(f.issue());
                f.end();
            }
            out.solved.push_back(std::move(solved));
        }
        while (at("verify")) {
            Verified verified;
            f = take("verify");
            verified.line = next_;
            f.word("budget");
            verified.budget = f.number<int>(f.token());
            f.end();
            dicxx::solver::Verdict& v = verified.verdict;
            while (at("finding")) {
                v.findings.push_back(take("finding").finding(axes));
            }
            while (at("on-finding")) {
                v.all.push_back(take("on-finding").finding(axes));
            }
            f = take("reached");
            v.reached = f.values(flag_names, keys);
            f.end();
            f = take("used");
            v.used = f.values(flag_names, p.bindings.size());
            f.end();
            f = take("unused");
            v.unused = f.nums("");
            f = take("incomplete");
            v.incomplete = f.value(flag_names);
            f.end();
            f = take("examined");
            v.examined = f.number<int>(f.token());
            f.end();
            out.verified.push_back(std::move(verified));
        }
        take("end").end();
        return out;
    }

    // line returns the number of the line that was consumed last.
    std::size_t line() const { return next_; }

  private:
    // Line is the range of a line in the text, without its terminator.
    struct Line {
        std::size_t begin;
        std::size_t end;
    };

    std::string_view text(Line line) const { return text_.substr(line.begin, line.end - line.begin); }

    std::string_view text_;
    std::vector<Line> lines_;
    std::size_t next_ = 0;
};

}  // namespace detail

// parse reads a corpus. The error names the line that the grammar does not allow.
inline std::expected<Corpus, std::string> parse(std::string_view text) {
    try {
        detail::Reader reader(text);
        Corpus corpus;
        corpus.header = reader.header();
        std::size_t solutions = 0;
        std::size_t verdicts = 0;
        while (!reader.done()) {
            corpus.records.push_back(reader.record());
            solutions += corpus.records.back().solved.size();
            verdicts += corpus.records.back().verified.size();
        }
        const Header& h = corpus.header;
        if (h.problems != corpus.records.size() || h.solutions != solutions || h.verdicts != verdicts) {
            throw detail::SyntaxError{
                reader.line(),
                std::format("the corpus has {} problems, {} solutions and {} verdicts, its header counts {}, {} and {}",
                            corpus.records.size(), solutions, verdicts, h.problems, h.solutions, h.verdicts)};
        }
        return corpus;
    } catch (const detail::SyntaxError& error) {
        return std::unexpected(std::format("line {}: {}", error.line, error.what));
    }
}

}  // namespace gore
