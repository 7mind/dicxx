// What the compiler says when a module does not verify.
//
// A verification during constant evaluation is worth what its message says: a static assertion
// that fails can show only the text that was computed for it. Here the text is computed from the
// verdict: the kind of every failure, its key, and one activation under which it occurs.
//
// The file is a part of the program test_solver_constexpr. Compiled with
// DICXX_SOLVER_TEST_FAILING_ASSERTION it asserts that a module verifies which does not, and the
// build has a test that the compiler prints the message.
#include <cstddef>
#include <expected>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "dicxx/solver/problem.hpp"
#include "dicxx/solver/solve.hpp"
#include "dicxx/solver/verify.hpp"
#include "solver/model.hpp"
#include "solver/static_text.hpp"
#include "support/testing.hpp"

namespace {

namespace solver = dicxx::solver;

using notation::declare;
using notation::def;
using notation::model;

// named renders a complete activation of the solver with the names of a model.
constexpr std::string named(const conformance::Translation& tr, const solver::Activation& activation) {
    std::vector<std::string> points;
    for (std::size_t axis = 0; axis < activation.size(); ++axis) {
        const std::size_t choice = conformance::position(activation[axis]);
        points.push_back(tr.axes.at(axis) + ":" + tr.choices.at(axis).at(choice));
    }
    return conformance::text::join(points, ",");
}

// report describes why a module does not verify: the kind of every failure, its key and one
// activation under which it occurs. It is empty for a module that verifies.
constexpr std::string report(const conformance::Model& m) {
    const std::expected<conformance::Translation, std::string> tr = conformance::translate(m);
    if (!tr) {
        throw std::logic_error(tr.error());
    }
    const std::expected<solver::Verdict, std::string> v = solver::verify(tr->compiled, solver::VerifyOptions{});
    if (!v) {
        throw std::logic_error(v.error());
    }
    if (v->ok()) {
        return {};
    }
    std::string out = "the module does not verify: ";
    for (const solver::Finding& f : v->findings) {
        out += std::string(solver::to_string(f.issue.kind)) + " of " + tr->keys.at(conformance::position(f.issue.key)) +
               " under " + named(*tr, f.example) + "; ";
    }
    return out;
}

// holes binds K in two corners of two axes and leaves the other two uncovered.
constexpr conformance::Model holes() {
    return model("K", "", {def("b10", "K", "x0:v1 x1:v0"), def("b11", "K", "x0:v0 x1:v1")});
}

// circle has a cycle of X and Y under repo:prod only, and no binding of Z, which Y needs under
// repo:dummy.
constexpr conformance::Model circle() {
    return model("Y", "",
                 {def("xp", "X", "repo:prod", "Y"), def("xd", "X", "repo:dummy", "Z"), def("y", "Y", "", "X")});
}

// covered binds T under every choice of repo.
constexpr conformance::Model covered() {
    conformance::Model m = model("T", "", {def("default", "T", ""), def("prod", "T", "repo:prod")});
    declare(m, "repo", "dummy");
    return m;
}

constexpr std::string_view holes_report = "the module does not verify: missing binding of K under x0:v0,x1:v0; ";
constexpr std::string_view circle_report =
    "the module does not verify: missing binding of Z under repo:dummy; dependency cycle of X under repo:prod; ";

// Each report is computed once and kept.
#if DICXX_DEFINE_STATIC
constexpr std::string_view report_of_holes = static_text::stored(report(holes()));
constexpr std::string_view report_of_circle = static_text::stored(report(circle()));
constexpr std::string_view report_of_covered = static_text::stored(report(covered()));
#else
constexpr std::string_view report_of_holes = static_text::kept<[] { return report(holes()); }>();
constexpr std::string_view report_of_circle = static_text::kept<[] { return report(circle()); }>();
constexpr std::string_view report_of_covered = static_text::kept<[] { return report(covered()); }>();
#endif

static_assert(report_of_holes == holes_report);
static_assert(report_of_circle == circle_report);
static_assert(report_of_covered.empty(), report_of_covered);

#ifdef DICXX_SOLVER_TEST_FAILING_ASSERTION
static_assert(report_of_holes.empty(), report_of_holes);
#endif

TEST(message_of_a_failed_verification_at_run_time) {
    CHECK_EQ(report(holes()), holes_report);
    CHECK_EQ(report(circle()), circle_report);
    CHECK_EQ(report(covered()), "");
}

}  // namespace
