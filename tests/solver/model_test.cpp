// The tests of the test model: what the protocol writes, the parser of a corpus reads back, and the
// parser refuses what the model cannot represent.
//
// A port of internal/conformance/protocol_test.go of Gore (github.com/7mind/gore, MIT licence) at
// revision 742f5dd; each of its cases names the Go test it comes from. The other cases are not in
// Gore: they test what this port has in place of Go's standard library, the functions on text and
// the random source.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "solver/model.hpp"
#include "solver/random.hpp"
#include "solver/reporting.hpp"

namespace {

using reporting::error;
using reporting::fatal;

using Strings = std::vector<std::string>;

// The random models of TestProtocolRoundTrip.
constexpr std::uint64_t round_trip_seed = 3;
constexpr int round_trip_models = 200;
constexpr conformance::GenOptions round_trip_options{.sets = true, .mutators = true, .max_keys = 8, .max_axes = 4};

// Gore: TestProtocolRoundTrip. What the protocol writes, the parser of a corpus reads back: the
// same models and the same activations.
TEST(protocol_round_trip) {
    const std::string refused = "ERR";
    const std::string planned = "OK calls= sets= imports=";
    sampling::Source r(round_trip_seed);
    std::string in;
    std::string out;
    std::vector<conformance::Model> models;
    std::vector<std::vector<conformance::Activation>> acts;
    for (int i = 0; i < round_trip_models; ++i) {
        conformance::Model m = conformance::generate(r, std::format("m{}", i), round_trip_options);
        std::vector<conformance::Activation> as = conformance::activations(m, true);
        in += conformance::protocol(m, as, {});
        for (std::size_t j = 0; j < as.size(); ++j) {
            if (j % 2 == 0) {
                out += std::format("PLAN {} a{} {} ConflictResolutionFailed\n", m.id, j, refused);
            } else {
                out += std::format("PLAN {} a{} {}\n", m.id, j, planned);
            }
        }
        models.push_back(std::move(m));
        acts.push_back(std::move(as));
    }
    const std::expected<conformance::Corpus, std::string> c =
        conformance::parse_corpus("# a header\n== INPUT\n" + in + "== OUTPUT\n" + out);
    if (!c) {
        fatal(c.error());
    }
    if (c->models.size() != models.size() || c->header != Strings{"a header"}) {
        fatal(std::format("models {}, header {}", c->models.size(), c->header));
    }
    std::size_t n = 0;
    for (std::size_t i = 0; i < models.size(); ++i) {
        const conformance::Model& m = models[i];
        const conformance::Model& got = c->models[i];
        // an axis is known to the parser only through the tags that mention it, which is all a
        // generated model declares
        if (got.id != m.id || got.axes != m.axes || got.sets != m.sets || got.roots != m.roots ||
            got.binds.size() != m.binds.size()) {
            fatal(std::format("model {} read back differently:\n{}\n{}", m.id, conformance::protocol(got, {}, {}),
                              conformance::protocol(m, {}, {})));
        }
        for (std::size_t j = 0; j < m.binds.size(); ++j) {
            const conformance::Bind& b = m.binds[j];
            const conformance::Bind& g = got.binds[j];
            if (g.id != b.id || g.kind != b.kind || g.key != b.key ||
                conformance::tags_string(g.tags) != conformance::tags_string(b.tags) ||
                conformance::list_string(g.deps) != conformance::list_string(b.deps)) {
                fatal(std::format("model {} binding {} read back as {} {} {} {}", m.id, b.id, g.id, g.key,
                                  conformance::tags_string(g.tags), conformance::list_string(g.deps)));
            }
        }
        for (std::size_t j = 0; j < acts[i].size(); ++j) {
            if (n >= c->cases.size()) {
                fatal(std::format("{} cases parsed, more expected", c->cases.size()));
            }
            const conformance::Case& cs = c->cases[n];
            ++n;
            const std::string& want = j % 2 == 0 ? refused : planned;
            if (cs.model != i || cs.activation.to_string() != acts[i][j].to_string() || cs.upstream != want) {
                fatal(std::format("case {} of model {} read back as model {}, activation {}, answer {}", j, m.id,
                                  c->models.at(cs.model).id, cs.activation.to_string(), cs.upstream));
            }
        }
    }
    if (n != c->cases.size()) {
        fatal(std::format("{} cases expected, {} parsed", n, c->cases.size()));
    }
}

// Gore: TestParseCorpusRejectsWhatItCannotRepresent.
TEST(parse_corpus_rejects_what_it_cannot_represent) {
    struct Bad {
        std::string_view name;
        std::string_view text;
    };
    const std::vector<Bad> bad{
        {"answer missing", "== INPUT\nMODEL m\nROOTS k\nACT a0 -\nEND\n== OUTPUT\n"},
        {"shared implementation", "== INPUT\nMODEL m\nSET s\nSETEL e1 other s - -\nEND\n== OUTPUT\n"},
        {"line outside a section", "MODEL m\n"},
        {"binding outside a model", "== INPUT\nBIND b k - -\n"},
        {"oracle threw", "== INPUT\nMODEL m\nROOTS k\nACT a0 -\nEND\n== OUTPUT\nPLAN m a0 THROW RuntimeException\n"},
        {"malformed point", "== INPUT\nMODEL m\nBIND b k novalue -\nEND\n== OUTPUT\n"},
    };
    for (const Bad& b : bad) {
        if (conformance::parse_corpus(b.text)) {
            error(std::format("{}: accepted", b.name));
        }
    }
    // Not in Gore: the smallest corpus that the parser must accept, so that a parser which refuses
    // everything does not pass the cases above.
    const std::expected<conformance::Corpus, std::string> smallest = conformance::parse_corpus(
        "== INPUT\nMODEL m\nROOTS k\nACT a0 -\nEND\n== OUTPUT\nPLAN m a0 ERR MissingImport\n");
    if (!smallest) {
        fatal(smallest.error());
    }
    CHECK_EQ(smallest->cases.size(), std::size_t{1});
    CHECK_EQ(smallest->cases.at(0).upstream, "ERR");
}

// Not in Gore: the functions on text behave as those of Go's package strings that they stand for.
TEST(text_functions_follow_go) {
    namespace text = conformance::text;
    CHECK_EQ(text::fields("  a  b\tc \n"), (Strings{"a", "b", "c"}));
    CHECK_EQ(text::fields(""), Strings{});
    CHECK_EQ(text::fields("   "), Strings{});
    CHECK_EQ(text::split("a,,b", ','), (Strings{"a", "", "b"}));
    CHECK_EQ(text::split("", ','), Strings{""});
    CHECK_EQ(text::split("a,", ','), (Strings{"a", ""}));
    CHECK_EQ(text::split_n("PLAN m a0 OK calls= sets= imports=", ' ', 4),
             (Strings{"PLAN", "m", "a0", "OK calls= sets= imports="}));
    CHECK_EQ(text::split_n("PLAN m a0", ' ', 4), (Strings{"PLAN", "m", "a0"}));
    CHECK_EQ(text::split_n("a b", ' ', 1), Strings{"a b"});
    const text::Cut found = text::cut("x0:v1:w", ':');
    CHECK(found.found);
    CHECK_EQ(found.before, "x0");
    CHECK_EQ(found.after, "v1:w");
    const text::Cut absent = text::cut("novalue", ':');
    CHECK(!absent.found);
    CHECK_EQ(absent.before, "novalue");
    CHECK_EQ(absent.after, "");
    CHECK_EQ(text::trim_space(" \ta header \r\n"), "a header");
    CHECK_EQ(text::trim_prefix("== INPUT", "== "), "INPUT");
    CHECK_EQ(text::trim_prefix("INPUT", "== "), "INPUT");
    CHECK_EQ(text::join(Strings{"a", "b", "c"}, "+"), "a+b+c");
    CHECK_EQ(text::join(Strings{}, "+"), "");
    CHECK_EQ(text::decimal(0), "0");
    CHECK_EQ(text::decimal(-12), "-12");
    CHECK_EQ(text::decimal(std::size_t{56459}), "56459");
    CHECK_EQ(text::lines("a\r\nb\n\nc"), (std::vector<std::string_view>{"a", "b", "", "c"}));
    CHECK_EQ(text::lines("a\n"), std::vector<std::string_view>{"a"});
    CHECK_EQ(text::lines(""), std::vector<std::string_view>{});
}

// Not in Gore: an activation is written with its points sorted as texts, and the activations of a
// model are enumerated axis by axis, the axis without a choice first.
TEST(activations_are_enumerated_and_written_in_order) {
    using notation::act;
    CHECK_EQ(act("").to_string(), "-");
    CHECK_EQ(act("b:1 a:2").to_string(), "a:2,b:1");
    // the points are sorted as texts, not by axis: ':' sorts after '0'
    CHECK_EQ(act("a1:x a10:x").to_string(), "a10:x,a1:x");
    CHECK_EQ(act("a:1 a:2").to_string(), "a:2");
    const conformance::Model m =
        notation::model("K", "", {notation::def("a", "K", "x1:v0"), notation::def("b", "K", "x0:v1"),
                                  notation::def("c", "K", "x0:v0")});
    Strings partial;
    for (const conformance::Activation& a : conformance::activations(m, true)) {
        partial.push_back(a.to_string());
    }
    CHECK_EQ(partial, (Strings{"-", "x1:v0", "x0:v0", "x0:v0,x1:v0", "x0:v1", "x0:v1,x1:v0"}));
    Strings complete;
    for (const conformance::Activation& a : conformance::activations(m, false)) {
        complete.push_back(a.to_string());
    }
    CHECK_EQ(complete, (Strings{"x0:v0,x1:v0", "x0:v1,x1:v0"}));
}

// Not in Gore: the random source gives numbers within its bounds, and the same numbers for the same
// seed. Its first numbers are written down: the problems of every random test are a function of
// them, and a change of the source would silently replace the problems.
TEST(random_source) {
    constexpr int draws = 10000;
    constexpr std::uint64_t seed = 1;
    for (int bound : {1, 2, 3, 7, 40}) {
        sampling::Source r(seed);
        std::vector<int> seen(static_cast<std::size_t>(bound), 0);
        for (int i = 0; i < draws; ++i) {
            const int value = r.intn(bound);
            REQUIRE(value >= 0 && value < bound);
            ++seen[static_cast<std::size_t>(value)];
        }
        for (int count : seen) {
            // every value is drawn about as often as the others
            CHECK(count > draws / bound / 2 && count < draws / bound * 2 + 1);
        }
    }
    sampling::Source r(seed);
    for (int i = 0; i < draws; ++i) {
        const double value = r.float64();
        REQUIRE(value >= 0.0 && value < 1.0);
    }
    sampling::Source first(seed);
    sampling::Source second(seed);
    for (int i = 0; i < draws; ++i) {
        REQUIRE_EQ(first.intn(draws), second.intn(draws));
    }
    sampling::Source pinned(seed);
    std::vector<int> integers;
    for (int i = 0; i < 6; ++i) {
        integers.push_back(pinned.intn(1000));
    }
    CHECK_EQ(integers, (std::vector<int>{528, 462, 930, 246, 384, 409}));
    CHECK_EQ(pinned.float64(), 0.4707521324902324);
    CHECK_EQ(pinned.float64(), 0.074425040071166682);
    bool refused = false;
    try {
        pinned.intn(0);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    CHECK(refused);
}

}  // namespace
