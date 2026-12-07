// The replay of the answers that upstream distage gave to the questions of the conformance corpus.
//
// A port of internal/conformance/corpus/replay_test.go of Gore (github.com/7mind/gore, MIT licence)
// at revision 742f5dd. The corpus is corpus/distage-1.2.25.txt.gz; the build unpacks it and gives
// the path of the text as DICXX_SOLVER_CORPUS.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <expected>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/solver/problem.hpp"
#include "dicxx/solver/solve.hpp"
#include "solver/model.hpp"
#include "solver/reporting.hpp"

#ifndef DICXX_SOLVER_CORPUS
#error "DICXX_SOLVER_CORPUS must be the path of the unpacked corpus"
#endif

namespace {

namespace solver = dicxx::solver;

using reporting::error;
using reporting::fatal;
using reporting::note;

// What Gore's docs/activation-semantics.md says about this corpus: 4,000 random modules, each
// planned under every partial activation of its axes.
constexpr std::size_t documented_models = 4000;
constexpr std::size_t documented_cases = 56459;
constexpr int documented_partial_activations = 39184;
// The cases with the same verdict, the same definition per key, the same mutators, the same set
// members and the same unbound keys.
constexpr int documented_agreements = 52885;
// The cases that upstream refuses for the module-wide reason and this port plans.
constexpr int documented_module_wide_refusals = 3574;
// Not in Gore's replay, which reads the file that its own recorder wrote: the artifact that the
// header of the corpus must name.
constexpr std::string_view recorded_oracle = "oracle: io.7mind.izumi:distage-core_2.13:1.2.25";
// The mismatches that are printed in full.
constexpr int shown_mismatches = 5;

std::string read(const char* path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        fatal(std::format("cannot open the corpus {}", path));
    }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) {
        fatal(std::format("cannot read the corpus {}", path));
    }
    return content;
}

// Gore: TestSolverMatchesUpstream. It replays every recorded question against the solver.
//
// A case counts as agreeing when the solver's answer, printed the way the oracle prints an upstream
// plan, equals the recorded line. The one designed exception is counted separately and must be the
// only kind of difference: upstream refuses a module that has a set element or a mutator on an
// unset axis anywhere, this port only when the key is reached.
//
// Where Gore checks that the corpus is not truncated, this test expects the numbers that Gore
// documents for it.
TEST(solver_matches_upstream) {
    namespace w = conformance::protocol_words;
    const std::string source = read(DICXX_SOLVER_CORPUS);
    const std::expected<conformance::Corpus, std::string> c = conformance::parse_corpus(source);
    if (!c) {
        fatal(c.error());
    }
    for (const std::string& h : c->header) {
        note(h);
    }
    std::vector<std::optional<conformance::Translation>> translations(c->models.size());
    int agree = 0;
    int module_wide = 0;
    int partial = 0;
    int upstream_err = 0;
    int mismatches = 0;
    for (const conformance::Case& cs : c->cases) {
        const conformance::Model& model = c->models.at(cs.model);
        std::optional<conformance::Translation>& tr = translations.at(cs.model);
        if (!tr) {
            std::expected<conformance::Translation, std::string> translated = conformance::translate(model);
            if (!translated) {
                fatal(std::format("model {}: {}", model.id, translated.error()));
            }
            tr = std::move(*translated);
        }
        const std::expected<solver::Activation, std::string> act = tr->activation(cs.activation);
        if (!act) {
            fatal(std::format("model {} {}: {}", model.id, cs.act_id, act.error()));
        }
        if (!solver::complete(*act)) {
            ++partial;
        }
        if (cs.upstream == w::refused) {
            ++upstream_err;
        }
        const std::expected<solver::Solution, std::string> sol = solver::solve(tr->compiled, *act);
        if (!sol) {
            fatal(std::format("model {} {}: {}", model.id, cs.act_id, sol.error()));
        }
        const std::string got = conformance::upstream_view(model, *tr, *sol);
        if (got == cs.upstream) {
            ++agree;
        } else if (cs.upstream == w::refused && conformance::upstream_module_wide_failure(model, *tr, *act)) {
            ++module_wide;
        } else {
            ++mismatches;
            if (mismatches <= shown_mismatches) {
                error(std::format("model {} under {{{}}}\n  upstream: {}\n  here:     {}\n{}", model.id,
                                  cs.activation.to_string(), cs.upstream, got, conformance::protocol(model, {}, {})));
            }
        }
    }
    note(std::format("{} cases of {} models ({} under a partial activation, upstream refuses {}): {} agree, {} differ "
                     "only by upstream's module-wide check, {} mismatches",
                     c->cases.size(), c->models.size(), partial, upstream_err, agree, module_wide, mismatches));
    if (mismatches > 0) {
        fatal(std::format("{} mismatches with upstream", mismatches));
    }
    CHECK_EQ(c->models.size(), documented_models);
    CHECK_EQ(c->cases.size(), documented_cases);
    CHECK_EQ(partial, documented_partial_activations);
    CHECK_EQ(agree, documented_agreements);
    CHECK_EQ(module_wide, documented_module_wide_refusals);
    CHECK(conformance::text::contains(c->header, recorded_oracle));
}

// Not in Gore, whose recorder writes the questions with the functions that this port has copies
// of: the copies must write the recorded questions again, byte for byte. Each model of the corpus
// is rendered with every partial activation of its axes, as the recorder does, and the texts
// together must be the input section of the file.
TEST(protocol_reproduces_the_recorded_questions) {
    namespace w = conformance::protocol_words;
    const std::string source = read(DICXX_SOLVER_CORPUS);
    const std::expected<conformance::Corpus, std::string> c = conformance::parse_corpus(source);
    if (!c) {
        fatal(c.error());
    }
    const std::string input_heading = std::string(w::section) + std::string(w::input_section) + "\n";
    const std::string output_heading = std::string(w::section) + std::string(w::output_section) + "\n";
    const std::size_t input = source.find(input_heading);
    const std::size_t output = source.find(output_heading);
    if (input == std::string::npos || output == std::string::npos || output < input) {
        fatal("the corpus does not have its two sections in order");
    }
    const std::string_view recorded =
        std::string_view(source).substr(input + input_heading.size(), output - input - input_heading.size());
    std::string written;
    written.reserve(recorded.size());
    for (const conformance::Model& model : c->models) {
        written += conformance::protocol(model, conformance::activations(model, true), {});
    }
    if (written != recorded) {
        std::size_t at = 0;
        while (at < written.size() && at < recorded.size() && written[at] == recorded[at]) {
            ++at;
        }
        fatal(std::format("the protocol text differs from the recorded questions at byte {} of {} (written: {} bytes)",
                          at, recorded.size(), written.size()));
    }
    CHECK_EQ(written.size(), recorded.size());
}

}  // namespace
