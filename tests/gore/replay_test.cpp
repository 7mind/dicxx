// The answers of Gore's solver, recorded by tools/record-gore, are replayed against
// dicxx::solver: every recorded field of every solution and of every verdict must be what dicxx
// computes for the same problem and the same question.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gore/corpus.hpp"
#include "gore/sha256.hpp"

namespace {

using dicxx::solver::Activation;
using dicxx::solver::Finding;
using dicxx::solver::Index;
using dicxx::solver::Issue;
using dicxx::solver::IssueKind;
using dicxx::solver::Solution;
using dicxx::solver::Status;
using dicxx::solver::Verdict;
using dicxx::solver::VerifyOptions;

// gore_revision is the revision of Gore that include/dicxx/solver transcribes.
constexpr std::string_view gore_revision = "742f5ddd085f180423e81632705de8c88a2724f4";
// max_reported_mismatches bounds the problems whose mismatch a report prints; all of them are counted.
constexpr std::size_t max_reported_mismatches = 5;
// max_protocol_lines bounds the lines of a problem that a report prints. No random problem of the
// corpus is longer.
constexpr std::size_t max_protocol_lines = 40;
// max_shown_characters bounds a sequence that a report prints as a whole. A longer one is narrowed
// down to its first differing element, and a longer line of a problem is cut.
constexpr std::size_t max_shown_characters = 160;
// large_problem_keys is the size from which a problem is announced before it is replayed.
constexpr std::size_t large_problem_keys = 1000;

// ---- values in the notation of the corpus ----

template <class V, std::size_t N> std::string named(const std::array<gore::Name<V>, N>& names, V value) {
    for (const gore::Name<V>& name : names) {
        if (name.value == value) {
            return std::string(name.token);
        }
    }
    return std::format("<{}>", static_cast<int>(value));
}

std::string token(Index value) {
    return value == dicxx::solver::none ? std::string(gore::absent) : std::format("{}", value);
}
std::string token(bool value) { return named(gore::flag_names, value); }
std::string token(std::size_t value) { return std::format("{}", value); }
std::string token(Status value) { return named(gore::status_names, value); }
std::string token(IssueKind value) { return named(gore::issue_names, value); }

// token renders a list that is one token.
std::string token(const std::vector<Index>& list) {
    if (list.empty()) {
        return std::string(gore::absent);
    }
    std::string out;
    for (Index element : list) {
        if (!out.empty()) {
            out += gore::list_separator;
        }
        out += token(element);
    }
    return out;
}

// tokens renders a sequence, one token per element.
template <class T> std::string tokens(const std::vector<T>& sequence) {
    std::string out;
    for (std::size_t i = 0; i < sequence.size(); ++i) {
        if (i != 0) {
            out += gore::token_separator;
        }
        out += token(sequence[i]);
    }
    return out;
}

// ---- the comparison ----

// Difference is the first field in which an answer of dicxx is not the recorded answer of Gore.
struct Difference {
    std::string field;
    std::string gore;
    std::string dicxx;
};

// unnamed_member is the field of a difference that only the comparison of the whole answer shows.
constexpr std::string_view unnamed_member = "a member that the comparison does not name";
// The texts that a report prints for a value that was not rendered and for a sequence without elements.
constexpr std::string_view not_shown = "(not shown)";
constexpr std::string_view empty_sequence = "(empty)";

// Comparison compares an answer field by field and keeps the first difference. The name of a field
// is a text, or a function that builds the text when it is needed.
class Comparison {
  public:
    // scalar compares a field that is one token.
    template <class T, class Name> void scalar(const T& gore, const T& dicxx, const Name& name) {
        if (!difference_ && !(gore == dicxx)) {
            difference_ = Difference{text(name), token(gore), token(dicxx)};
        }
    }

    // sequence compares a field that is a sequence of tokens. A sequence that is too long to be
    // shown is narrowed down to its first differing element.
    template <class T, class Name>
    void sequence(const std::vector<T>& gore, const std::vector<T>& dicxx, const Name& name) {
        if (difference_ || gore == dicxx) {
            return;
        }
        std::string recorded = tokens(gore);
        std::string computed = tokens(dicxx);
        if (recorded.size() <= max_shown_characters && computed.size() <= max_shown_characters) {
            difference_ = Difference{text(name), std::move(recorded), std::move(computed)};
            return;
        }
        const std::size_t common = std::min(gore.size(), dicxx.size());
        for (std::size_t i = 0; i < common; ++i) {
            if (!(gore[i] == dicxx[i])) {
                difference_ = Difference{std::format("{}[{}]", text(name), i), token(gore[i]), token(dicxx[i])};
                return;
            }
        }
        difference_ = Difference{std::format("the number of {}", text(name)), token(gore.size()), token(dicxx.size())};
    }

    template <class Name> void issue(const Issue& gore, const Issue& dicxx, const Name& name) {
        scalar(gore.kind, dicxx.kind, [&] { return text(name) + ".kind"; });
        scalar(gore.key, dicxx.key, [&] { return text(name) + ".key"; });
        sequence(gore.bindings, dicxx.bindings, [&] { return text(name) + ".bindings"; });
        scalar(gore.axis, dicxx.axis, [&] { return text(name) + ".axis"; });
        sequence(gore.cycle, dicxx.cycle, [&] { return text(name) + ".cycle"; });
    }

    template <class Name> void finding(const Finding& gore, const Finding& dicxx, const Name& name) {
        issue(gore.issue, dicxx.issue, [&] { return text(name) + ".issue"; });
        sequence(gore.cube, dicxx.cube, [&] { return text(name) + ".cube"; });
        sequence(gore.example, dicxx.example, [&] { return text(name) + ".example"; });
        scalar(gore.regions, dicxx.regions, [&] { return text(name) + ".regions"; });
    }

    void issues(const std::vector<Issue>& gore, const std::vector<Issue>& dicxx, std::string_view name) {
        const std::size_t common = std::min(gore.size(), dicxx.size());
        for (std::size_t i = 0; i < common; ++i) {
            issue(gore[i], dicxx[i], [&] { return std::format("{}[{}]", name, i); });
        }
        scalar(gore.size(), dicxx.size(), [&] { return std::format("the number of {}", name); });
    }

    void findings(const std::vector<Finding>& gore, const std::vector<Finding>& dicxx, std::string_view name) {
        const std::size_t common = std::min(gore.size(), dicxx.size());
        for (std::size_t i = 0; i < common; ++i) {
            finding(gore[i], dicxx[i], [&] { return std::format("{}[{}]", name, i); });
        }
        scalar(gore.size(), dicxx.size(), [&] { return std::format("the number of {}", name); });
    }

    // whole takes the outcome of comparing the answers as wholes. It finds a member that was added
    // to the answer and not to the comparison.
    void whole(bool equal) {
        if (!difference_ && !equal) {
            difference_ = Difference{std::string(unnamed_member), std::string(not_shown), std::string(not_shown)};
        }
    }

    std::optional<Difference> difference() && { return std::move(difference_); }

  private:
    template <class Name> static std::string text(const Name& name) {
        if constexpr (std::invocable<const Name&>) {
            return name();
        } else {
            return std::string(name);
        }
    }

    std::optional<Difference> difference_;
};

// difference returns the first field in which a solution of dicxx is not that of Gore.
std::optional<Difference> difference(const Solution& gore, const Solution& dicxx) {
    Comparison c;
    c.sequence(gore.status, dicxx.status, "status");
    c.sequence(gore.def, dicxx.def, "def");
    c.sequence(gore.mutators, dicxx.mutators, "mutators");
    c.sequence(gore.members, dicxx.members, "members");
    c.sequence(gore.order, dicxx.order, "order");
    c.sequence(gore.parent, dicxx.parent, "parent");
    c.sequence(gore.undetermined, dicxx.undetermined, "undetermined");
    c.issues(gore.issues, dicxx.issues, "issues");
    c.whole(gore == dicxx);
    return std::move(c).difference();
}

// difference returns the first field in which a verdict of dicxx is not that of Gore. The member
// `all` is compared with what Gore's OnFinding received.
std::optional<Difference> difference(const Verdict& gore, const Verdict& dicxx) {
    Comparison c;
    c.findings(gore.findings, dicxx.findings, "findings");
    c.findings(gore.all, dicxx.all, "all");
    c.sequence(gore.reached, dicxx.reached, "reached");
    c.sequence(gore.used, dicxx.used, "used");
    c.sequence(gore.unused, dicxx.unused, "unused");
    c.scalar(gore.incomplete, dicxx.incomplete, "incomplete");
    c.scalar(gore.search_exhausted, dicxx.search_exhausted, "search_exhausted");
    c.scalar(gore.vacuous, dicxx.vacuous, "vacuous");
    c.scalar(gore.examined, dicxx.examined, "examined");
    c.whole(gore == dicxx);
    return std::move(c).difference();
}

// nothing_is_permitted reports whether the exclusions forbid every complete activation of the
// problem, by trying all of them.
//
// Verdict::vacuous is not Gore's, whose verification passes when nothing is left to verify, so the
// corpus has no answer for it: this enumeration is what the replay holds dicxx to.
bool nothing_is_permitted(const dicxx::solver::Problem& problem, const std::vector<std::vector<dicxx::solver::Point>>& excluded) {
    using dicxx::solver::Index;
    std::vector<Index> activation(problem.axes.size(), 0);
    for (;;) {
        const bool forbidden = std::ranges::any_of(excluded, [&](const std::vector<dicxx::solver::Point>& conjunction) {
            return std::ranges::all_of(conjunction, [&](const dicxx::solver::Point& point) {
                return activation[static_cast<std::size_t>(point.axis)] == point.choice;
            });
        });
        if (!forbidden) {
            return false;
        }
        // the next activation, as a number with one digit per axis
        std::size_t axis = 0;
        while (axis < activation.size() && ++activation[axis] == problem.axes[axis]) {
            activation[axis++] = 0;
        }
        if (axis == activation.size()) {
            return true;
        }
    }
}

// ---- the corpus ----

std::optional<std::string> read_file(const char* path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = in ? static_cast<std::streamoff>(in.tellg()) : -1;
    if (size < 0) {
        return std::nullopt;
    }
    std::string out(static_cast<std::size_t>(size), '\0');
    in.seekg(0);
    in.read(out.data(), static_cast<std::streamsize>(out.size()));
    if (!in) {
        return std::nullopt;
    }
    return out;
}

// corpus returns the recorded corpus; the case that asks for it ends if there is none.
const gore::Corpus& corpus() {
    static const std::expected<gore::Corpus, std::string> loaded = []() -> std::expected<gore::Corpus, std::string> {
        std::optional<std::string> text = read_file(DICXX_GORE_CORPUS);
        if (!text) {
            return std::unexpected(std::string("the file cannot be read"));
        }
        return gore::parse(*text);
    }();
    if (!loaded) {
        std::fprintf(stderr, "    %s: %s\n", DICXX_GORE_CORPUS, loaded.error().c_str());
    }
    REQUIRE(loaded.has_value());
    return *loaded;
}

// Mismatch is a question that dicxx does not answer as Gore did.
struct Mismatch {
    const gore::Record* record;
    // line is the line of the corpus on which the question stands.
    std::size_t line;
    std::string question;
    Difference difference;
};

// print reports a mismatch with the text of its problem.
void print(const Mismatch& mismatch) {
    const gore::Record& record = *mismatch.record;
    std::fprintf(stderr, "    problem %s, question \"%s\" (line %zu of the corpus): %s differs\n", record.name.c_str(),
                 mismatch.question.c_str(), mismatch.line, mismatch.difference.field.c_str());
    auto or_empty = [](const std::string& value) { return value.empty() ? std::string(empty_sequence) : value; };
    std::fprintf(stderr, "        Gore:  %s\n        dicxx: %s\n", or_empty(mismatch.difference.gore).c_str(),
                 or_empty(mismatch.difference.dicxx).c_str());
    std::string_view protocol = record.protocol;
    for (std::size_t printed = 0; !protocol.empty(); ++printed) {
        if (printed == max_protocol_lines) {
            std::fprintf(stderr, "        ... and %td more lines, from line %zu of the corpus\n",
                         1 + std::count(protocol.begin(), protocol.end(), gore::line_separator), record.line + printed);
            break;
        }
        std::size_t end = protocol.find(gore::line_separator);
        std::string_view line = protocol.substr(0, end);
        const int length = static_cast<int>(std::min(line.size(), max_shown_characters));
        if (line.size() > max_shown_characters) {
            std::fprintf(stderr, "        %.*s ... (%zu characters)\n", length, line.data(), line.size());
        } else {
            std::fprintf(stderr, "        %.*s\n", length, line.data());
        }
        protocol = end == std::string_view::npos ? std::string_view{} : protocol.substr(end + 1);
    }
}

}  // namespace

// The recorder in the tree is the program that recorded the corpus. When this fails, the recorder
// was changed afterwards: record again with tools/record-gore/record.sh.
TEST(the_recorder_is_the_one_that_recorded_the_corpus) {
    std::optional<std::string> recorder = read_file(DICXX_GORE_RECORDER);
    if (!recorder) {
        std::fprintf(stderr, "    %s: the file cannot be read\n", DICXX_GORE_RECORDER);
    }
    REQUIRE(recorder.has_value());
    CHECK_EQ(gore::sha256_hex(*recorder), corpus().header.recorder);
    CHECK_EQ(corpus().header.revision, gore_revision);
}

// A text with every kind of line of the grammar. Its answers are not those of a solver: the text
// is parsed and never replayed.
constexpr std::string_view grammar_sample = R"(corpus gore-solver 1
gore 742f5ddd085f180423e81632705de8c88a2724f4
recorder 0000000000000000000000000000000000000000000000000000000000000000
seeds problems 1 activations 2 scale 3
counts problems 1 solutions 1 verdicts 1
problem sample-0
axes 2 3
keys 3
sets 0 0 1
provided 0 1 0
fallback - 0 -
roots 0 2
binding 0 define tags 0:1 1:2 deps 1 2
binding 0 mutate tags deps
binding 2 element tags 1:0 deps
exclusion 0:0 1:1
solve - 2
status b i f
def 0 - -
mutators 1 - -
members - - 2,3
order 1 0
parent - 0 0
undetermined 0
issue undetermined-element key 2 bindings 2 axis 1 cycle
verify budget 7
finding cycle key 0 bindings axis - cycle 0 1 cube 1 - example 1 0 regions 2
on-finding cycle key 0 bindings axis - cycle 0 1 cube 1 - example 1 0 regions 0
reached 1 1 0
used 1 0 0
unused 1 2
incomplete 1
examined 7
end
)";

TEST(the_parser_reads_every_kind_of_line) {
    std::expected<gore::Corpus, std::string> parsed = gore::parse(grammar_sample);
    if (!parsed) {
        std::fprintf(stderr, "    %s\n", parsed.error().c_str());
    }
    REQUIRE(parsed.has_value());
    const gore::Header& header = parsed->header;
    CHECK_EQ(header.revision, gore_revision);
    CHECK_EQ(header.recorder, std::string(gore::digest_digits, '0'));
    CHECK_EQ(header.problem_seed, 1);
    CHECK_EQ(header.activation_seed, 2);
    CHECK_EQ(header.scale_seed, 3);
    REQUIRE_EQ(parsed->records.size(), 1u);

    const gore::Record& record = parsed->records[0];
    CHECK_EQ(record.name, "sample-0");
    CHECK_EQ(record.line, 6u);
    CHECK(record.protocol.starts_with("problem sample-0\naxes 2 3\n"));
    CHECK(record.protocol.ends_with("\nexclusion 0:0 1:1"));
    const dicxx::solver::Problem& problem = record.problem;
    CHECK(problem.axes == std::vector<Index>({2, 3}));
    CHECK_EQ(problem.keys, 3);
    CHECK(problem.is_set == std::vector<bool>({false, false, true}));
    CHECK(problem.provided == std::vector<bool>({false, true, false}));
    CHECK(problem.fallback == std::vector<Index>({dicxx::solver::none, 0, dicxx::solver::none}));
    CHECK(problem.roots == std::vector<Index>({0, 2}));
    REQUIRE_EQ(problem.bindings.size(), 3u);
    CHECK_EQ(problem.bindings[0].key, 0);
    CHECK(problem.bindings[0].kind == dicxx::solver::Kind::define);
    CHECK(problem.bindings[0].tags == std::vector<dicxx::solver::Point>({{0, 1}, {1, 2}}));
    CHECK(problem.bindings[0].deps == std::vector<Index>({1, 2}));
    CHECK(problem.bindings[1].kind == dicxx::solver::Kind::mutate);
    CHECK(problem.bindings[1].tags.empty());
    CHECK(problem.bindings[1].deps.empty());
    CHECK_EQ(problem.bindings[2].key, 2);
    CHECK(problem.bindings[2].kind == dicxx::solver::Kind::element);
    CHECK(record.excluded == std::vector<std::vector<dicxx::solver::Point>>({{{0, 0}, {1, 1}}}));

    REQUIRE_EQ(record.solved.size(), 1u);
    CHECK_EQ(record.solved[0].line, 17u);
    CHECK(record.solved[0].activation == Activation({dicxx::solver::unset, 2}));
    Solution solution;
    solution.status = {Status::bound, Status::imported, Status::failed};
    solution.def = {0, dicxx::solver::none, dicxx::solver::none};
    solution.mutators = {{1}, {}, {}};
    solution.members = {{}, {}, {2, 3}};
    solution.order = {1, 0};
    solution.parent = {dicxx::solver::none, 0, 0};
    solution.undetermined = {0};
    solution.issues = {Issue{IssueKind::undetermined_element, 2, {2}, 1, {}}};
    CHECK(record.solved[0].solution == solution);

    REQUIRE_EQ(record.verified.size(), 1u);
    CHECK_EQ(record.verified[0].line, 26u);
    CHECK_EQ(record.verified[0].budget, 7);
    Verdict verdict;
    const Issue cycle{IssueKind::cycle, 0, {}, dicxx::solver::none, {0, 1}};
    verdict.findings = {Finding{cycle, {1, dicxx::solver::unset}, {1, 0}, 2}};
    verdict.all = {Finding{cycle, {1, dicxx::solver::unset}, {1, 0}, 0}};
    verdict.reached = {true, true, false};
    verdict.used = {true, false, false};
    verdict.unused = {1, 2};
    verdict.incomplete = true;
    verdict.examined = 7;
    CHECK(record.verified[0].verdict == verdict);
}

// A text that is not of the grammar is refused: nothing is skipped and nothing is guessed.
TEST(the_parser_refuses_what_the_grammar_does_not_allow) {
    struct Edit {
        std::string_view what;
        std::string_view from;
        std::string_view to;
    };
    const std::vector<Edit> edits = {
        {"a line that no rule expects, inside a problem", "roots 0 2\n", "roots 0 2\nnote\n"},
        {"a line that no rule expects, between the answers", "verify budget 7\n", "comment\nverify budget 7\n"},
        {"a line that no rule expects, after the header", "problem sample-0\n", "note\nproblem sample-0\n"},
        {"a line that no rule expects, at the end", "examined 7\nend\n", "examined 7\nend\nend\n"},
        {"an empty line", "roots 0 2\n", "roots 0 2\n\n"},
        {"two spaces", "keys 3\n", "keys  3\n"},
        {"a space at the end of a line", "keys 3\n", "keys 3 \n"},
        {"a last line that is not terminated", "examined 7\nend\n", "examined 7\nend"},
        {"a text that ends inside a problem", "examined 7\nend\n", "examined 7\n"},
        {"a missing line", "members - - 2,3\n", ""},
        {"lines in another order", "order 1 0\nparent - 0 0\n", "parent - 0 0\norder 1 0\n"},
        {"another version of the format", "corpus gore-solver 1\n", "corpus gore-solver 2\n"},
        {"a revision that is too short", "gore 742f5ddd085f180423e81632705de8c88a2724f4\n", "gore 742f5dd\n"},
        {"a count that the text does not have", "solutions 1 verdicts 1\n", "solutions 1 verdicts 2\n"},
        {"a number with a leading zero", "keys 3\n", "keys 03\n"},
        {"a negative number", "roots 0 2\n", "roots 0 -2\n"},
        {"a number that is too large", "roots 0 2\n", "roots 0 99999999999\n"},
        {"a token that is not a number", "order 1 0\n", "order 1 x\n"},
        {"too few tokens for the keys", "sets 0 0 1\n", "sets 0 0\n"},
        {"too many tokens for the keys", "sets 0 0 1\n", "sets 0 0 1 0\n"},
        {"too few tokens for the axes", "solve - 2\n", "solve -\n"},
        {"too many tokens for the bindings", "used 1 0 0\n", "used 1 0 0 0\n"},
        {"an unknown status", "status b i f\n", "status b i x\n"},
        {"an unknown kind of binding", "binding 0 mutate tags deps\n", "binding 0 mutates tags deps\n"},
        {"an unknown kind of issue", "issue undetermined-element key", "issue undetermined key"},
        {"a flag that is not 0 or 1", "incomplete 1\n", "incomplete 2\n"},
        {"a point without a choice", "tags 0:1 1:2 deps", "tags 0:1 1 deps"},
        {"a list with an empty element", "members - - 2,3\n", "members - - 2,,3\n"},
        {"a missing word", "axis 1 cycle\n", "axis 1\n"},
        {"a cube that is too long", "cube 1 - example 1 0 regions 2\n", "cube 1 - 0 example 1 0 regions 2\n"},
        {"a token after the end of a finding", "regions 2\n", "regions 2 3\n"},
        {"a token after the end of an issue", "axis 1 cycle\n", "axis 1 cycle cube\n"},
        {"an exclusion without a point", "exclusion 0:0 1:1\n", "exclusion\n"},
        {"a name with other characters", "problem sample-0\n", "problem Sample_0\n"},
    };
    REQUIRE(gore::parse(grammar_sample).has_value());
    for (const Edit& edit : edits) {
        std::string text(grammar_sample);
        std::size_t at = text.find(edit.from);
        // the edit must apply, and at one place only, or it shows nothing
        bool applies = at != std::string::npos && text.find(edit.from, at + 1) == std::string::npos;
        if (applies) {
            text.replace(at, edit.from.size(), edit.to);
        }
        if (!applies || gore::parse(text).has_value()) {
            std::fprintf(stderr, "    not refused: %.*s\n", static_cast<int>(edit.what.size()), edit.what.data());
        }
        CHECK(applies);
        CHECK(!gore::parse(text).has_value());
    }
    CHECK(!gore::parse("").has_value());
}

// The negative control of the comparison: a change in any one field of an answer is a difference,
// and the difference names that field.
TEST(the_comparison_names_every_field) {
    Solution solution;
    solution.status = {Status::bound, Status::failed};
    solution.def = {0, dicxx::solver::none};
    solution.mutators = {{1}, {}};
    solution.members = {{}, {2}};
    solution.order = {0};
    solution.parent = {dicxx::solver::none, 0};
    solution.undetermined = {0};
    solution.issues = {Issue{IssueKind::conflict, 1, {3, 4}, 0, {1, 0}}};
    CHECK(!difference(solution, solution).has_value());

    struct SolutionChange {
        std::string_view field;
        void (*apply)(Solution&);
    };
    const std::vector<SolutionChange> solution_changes = {
        {"status", [](Solution& s) { s.status[1] = Status::delegated; }},
        {"def", [](Solution& s) { s.def[1] = 5; }},
        {"mutators", [](Solution& s) { s.mutators[1] = {1}; }},
        {"members", [](Solution& s) { s.members[1].push_back(3); }},
        {"order", [](Solution& s) { s.order.push_back(1); }},
        {"parent", [](Solution& s) { s.parent[0] = 1; }},
        {"undetermined", [](Solution& s) { s.undetermined.clear(); }},
        {"issues[0].kind", [](Solution& s) { s.issues[0].kind = IssueKind::missing; }},
        {"issues[0].key", [](Solution& s) { s.issues[0].key = 0; }},
        {"issues[0].bindings", [](Solution& s) { s.issues[0].bindings = {4, 3}; }},
        {"issues[0].axis", [](Solution& s) { s.issues[0].axis = dicxx::solver::none; }},
        {"issues[0].cycle", [](Solution& s) { s.issues[0].cycle = {0, 1}; }},
        {"the number of issues", [](Solution& s) { s.issues.push_back(s.issues[0]); }},
    };
    for (const SolutionChange& change : solution_changes) {
        Solution changed = solution;
        change.apply(changed);
        // in both directions: neither answer is privileged
        for (const std::optional<Difference>& found : {difference(solution, changed), difference(changed, solution)}) {
            REQUIRE(found.has_value());
            CHECK_EQ(found->field, change.field);
            CHECK(found->gore != found->dicxx);
        }
    }

    Verdict verdict;
    const Issue cycle{IssueKind::cycle, 0, {}, dicxx::solver::none, {0, 1}};
    const Issue conflict{IssueKind::conflict, 1, {3, 4}, dicxx::solver::none, {}};
    verdict.findings = {Finding{cycle, {1, dicxx::solver::unset}, {1, 0}, 2}, Finding{conflict, {0, 1}, {0, 1}, 1}};
    verdict.all = {verdict.findings[0], verdict.findings[1], verdict.findings[0]};
    verdict.reached = {true, true};
    verdict.used = {true, false, false, true, true};
    verdict.unused = {1, 2};
    verdict.incomplete = false;
    verdict.examined = 9;
    CHECK(!difference(verdict, verdict).has_value());

    struct VerdictChange {
        std::string_view field;
        void (*apply)(Verdict&);
    };
    const std::vector<VerdictChange> verdict_changes = {
        {"findings[1].issue.kind", [](Verdict& v) { v.findings[1].issue.kind = IssueKind::missing; }},
        {"findings[1].issue.key", [](Verdict& v) { v.findings[1].issue.key = 0; }},
        {"findings[1].issue.bindings", [](Verdict& v) { v.findings[1].issue.bindings = {3}; }},
        {"findings[1].issue.axis", [](Verdict& v) { v.findings[1].issue.axis = 0; }},
        {"findings[0].issue.cycle", [](Verdict& v) { v.findings[0].issue.cycle = {1, 0}; }},
        {"findings[0].cube", [](Verdict& v) { v.findings[0].cube[1] = 0; }},
        {"findings[0].example", [](Verdict& v) { v.findings[0].example[1] = 1; }},
        {"findings[1].regions", [](Verdict& v) { ++v.findings[1].regions; }},
        {"the number of findings", [](Verdict& v) { v.findings.pop_back(); }},
        {"findings[0].issue.kind", [](Verdict& v) { std::swap(v.findings[0], v.findings[1]); }},
        {"all[2].issue.key", [](Verdict& v) { v.all[2].issue.key = 1; }},
        {"all[2].cube", [](Verdict& v) { v.all[2].cube[0] = 0; }},
        {"all[2].example", [](Verdict& v) { v.all[2].example[0] = 0; }},
        {"all[2].regions", [](Verdict& v) { v.all[2].regions = 0; }},
        {"the number of all", [](Verdict& v) { v.all.pop_back(); }},
        {"all[0].issue.kind", [](Verdict& v) { std::swap(v.all[0], v.all[1]); }},
        {"reached", [](Verdict& v) { v.reached[1] = false; }},
        {"used", [](Verdict& v) { v.used[4] = false; }},
        {"unused", [](Verdict& v) { v.unused = {2}; }},
        {"incomplete", [](Verdict& v) { v.incomplete = true; }},
        {"search_exhausted", [](Verdict& v) { v.search_exhausted = true; }},
        {"vacuous", [](Verdict& v) { v.vacuous = true; }},
        {"examined", [](Verdict& v) { ++v.examined; }},
    };
    for (const VerdictChange& change : verdict_changes) {
        Verdict changed = verdict;
        change.apply(changed);
        for (const std::optional<Difference>& found : {difference(verdict, changed), difference(changed, verdict)}) {
            REQUIRE(found.has_value());
            CHECK_EQ(found->field, change.field);
            CHECK(found->gore != found->dicxx);
        }
    }

    // a sequence that is too long to be shown is narrowed down to its first differing element
    Verdict large = verdict;
    large.reached.assign(max_shown_characters, true);
    Verdict flipped = large;
    flipped.reached[max_shown_characters / 2] = false;
    std::optional<Difference> narrowed = difference(large, flipped);
    REQUIRE(narrowed.has_value());
    CHECK_EQ(narrowed->field, std::format("reached[{}]", max_shown_characters / 2));
    CHECK_EQ(narrowed->gore, "1");
    CHECK_EQ(narrowed->dicxx, "0");
    Verdict shortened = large;
    shortened.reached.pop_back();
    std::optional<Difference> counted = difference(large, shortened);
    REQUIRE(counted.has_value());
    CHECK_EQ(counted->field, "the number of reached");
}

// Every question of the corpus is asked of dicxx::solver, and every field of its answer is
// compared with what Gore answered.
TEST(dicxx_answers_as_gore_did) {
    const gore::Corpus& recorded = corpus();
    std::vector<Mismatch> mismatches;
    std::size_t solutions = 0;
    std::size_t verdicts = 0;
    // what the corpus is recorded for: without these the replay has lost its subject
    std::size_t with_exclusions = 0;
    std::size_t imported = 0;
    std::size_t delegated = 0;
    std::size_t cycles_planned = 0;
    std::size_t cycles_found = 0;
    std::size_t incomplete = 0;
    std::size_t vacuous = 0;

    // report prints the first mismatch of every problem that was not reported yet, the smallest
    // problems first: they are the easiest to reduce.
    std::size_t reported = 0;
    std::size_t differing_problems = 0;
    auto report = [&] {
        std::vector<const Mismatch*> first_of_problem;
        for (; reported < mismatches.size(); ++reported) {
            if (first_of_problem.empty() || first_of_problem.back()->record != mismatches[reported].record) {
                first_of_problem.push_back(&mismatches[reported]);
            }
        }
        differing_problems += first_of_problem.size();
        std::stable_sort(first_of_problem.begin(), first_of_problem.end(), [](const Mismatch* a, const Mismatch* b) {
            return a->record->protocol.size() < b->record->protocol.size();
        });
        for (std::size_t i = 0; i < first_of_problem.size() && i < max_reported_mismatches; ++i) {
            print(*first_of_problem[i]);
        }
    };

    for (const gore::Record& record : recorded.records) {
        if (static_cast<std::size_t>(record.problem.keys) >= large_problem_keys) {
            // a solver that has lost the bounds of its search may not come back from a large
            // problem: what is known so far is said before
            report();
            std::fprintf(stderr, "    problem %s: %zu answers differ so far\n", record.name.c_str(), mismatches.size());
        }
        with_exclusions += record.excluded.empty() ? 0 : 1;
        std::expected<dicxx::solver::Compiled, std::string> compiled = dicxx::solver::compile(record.problem);
        if (!compiled) {
            Difference refused{"the problem", "compiles", compiled.error()};
            mismatches.push_back(Mismatch{&record, record.line, "compile", std::move(refused)});
            continue;
        }
        for (const gore::Solved& solved : record.solved) {
            ++solutions;
            for (Status status : solved.solution.status) {
                imported += status == Status::imported ? 1 : 0;
                delegated += status == Status::delegated ? 1 : 0;
            }
            for (const Issue& issue : solved.solution.issues) {
                cycles_planned += issue.kind == IssueKind::cycle ? 1 : 0;
            }
            std::string question = "solve " + tokens(solved.activation);
            std::expected<Solution, std::string> solution = dicxx::solver::solve(*compiled, solved.activation);
            if (!solution) {
                Difference refused{"the solution", "exists", solution.error()};
                mismatches.push_back(Mismatch{&record, solved.line, std::move(question), std::move(refused)});
            } else if (std::optional<Difference> found = difference(solved.solution, *solution)) {
                mismatches.push_back(Mismatch{&record, solved.line, std::move(question), std::move(*found)});
            }
        }
        for (const gore::Verified& verified : record.verified) {
            ++verdicts;
            incomplete += verified.verdict.incomplete ? 1 : 0;
            for (const Finding& finding : verified.verdict.findings) {
                cycles_found += finding.issue.kind == IssueKind::cycle ? 1 : 0;
            }
            std::string question = std::format("verify budget {}", verified.budget);
            VerifyOptions options;
            options.excluded = record.excluded;
            options.budget = verified.budget;
            options.keep_all_findings = true;
            std::expected<Verdict, std::string> verdict = dicxx::solver::verify(*compiled, options);
            // what Gore answered, and what it does not answer
            Verdict expected = verified.verdict;
            expected.vacuous = nothing_is_permitted(record.problem, record.excluded);
            vacuous += expected.vacuous ? 1 : 0;
            if (!verdict) {
                Difference refused{"the verdict", "exists", verdict.error()};
                mismatches.push_back(Mismatch{&record, verified.line, std::move(question), std::move(refused)});
            } else if (std::optional<Difference> found = difference(expected, *verdict)) {
                mismatches.push_back(Mismatch{&record, verified.line, std::move(question), std::move(*found)});
            }
        }
    }
    report();

    std::fprintf(stderr,
                 "    compared %zu solutions and %zu verdicts of %zu problems with Gore %s: "
                 "%zu answers of %zu problems differ\n",
                 solutions, verdicts, recorded.records.size(), recorded.header.revision.c_str(), mismatches.size(),
                 differing_problems);
    std::fprintf(stderr,
                 "    the corpus has %zu problems with exclusions, %zu imported and %zu delegated keys, "
                 "%zu planned and %zu verified cycles, %zu incomplete and %zu vacuous verdicts\n",
                 with_exclusions, imported, delegated, cycles_planned, cycles_found, incomplete, vacuous);
    CHECK_EQ(mismatches.size(), 0u);

    // a truncated corpus fails here
    CHECK_EQ(recorded.records.size(), recorded.header.problems);
    CHECK_EQ(solutions, recorded.header.solutions);
    CHECK_EQ(verdicts, recorded.header.verdicts);
    CHECK(with_exclusions > 0);
    CHECK(imported > 0);
    CHECK(delegated > 0);
    CHECK(cycles_planned > 0);
    CHECK(cycles_found > 0);
    // both answers to the question that Gore does not answer are held
    CHECK(vacuous > 0);
    CHECK(vacuous < verdicts);
    CHECK(incomplete > 0);
}
