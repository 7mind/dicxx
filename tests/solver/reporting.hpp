// What the ported tests need besides the harness: a failure with a computed message, as t.Fatalf
// and t.Errorf give it to the Go tests, a line of output as t.Logf gives it, and the text of the
// solver's values for those messages.
#pragma once

#include <cstdio>
#include <format>
#include <source_location>
#include <string>
#include <string_view>
#include <vector>

#include "dicxx/solver/problem.hpp"
#include "dicxx/solver/solve.hpp"
#include "dicxx/solver/verify.hpp"
#include "solver/listed.hpp"
#include "support/testing.hpp"

namespace reporting {

// fatal records a failure with its message and ends the case.
[[noreturn]] inline void fatal(std::string_view message, std::source_location where = std::source_location::current()) {
    testing::report(where, message);
    throw testing::Abort{};
}

// error records a failure with its message; the case goes on.
inline void error(std::string_view message, std::source_location where = std::source_location::current()) {
    testing::report(where, message);
}

// note prints a line about a case, whether it fails or not.
inline void note(std::string_view message) {
    std::fprintf(stderr, "    %.*s\n", static_cast<int>(message.size()), message.data());
}

constexpr std::string_view name(dicxx::solver::Status status) {
    using dicxx::solver::Status;
    switch (status) {
    case Status::unreached:
        return "unreached";
    case Status::bound:
        return "bound";
    case Status::imported:
        return "imported";
    case Status::delegated:
        return "delegated";
    case Status::failed:
        return "failed";
    }
    return "unknown status";
}

constexpr std::string_view name(dicxx::solver::Kind kind) {
    using dicxx::solver::Kind;
    switch (kind) {
    case Kind::define:
        return "define";
    case Kind::mutate:
        return "mutate";
    case Kind::element:
        return "element";
    }
    return "unknown kind";
}

// enumerator returns the name of a kind of issue in the source.
constexpr std::string_view enumerator(dicxx::solver::IssueKind kind) {
    using dicxx::solver::IssueKind;
    switch (kind) {
    case IssueKind::missing:
        return "missing";
    case IssueKind::conflict:
        return "conflict";
    case IssueKind::undetermined_element:
        return "undetermined_element";
    case IssueKind::undetermined_mutator:
        return "undetermined_mutator";
    case IssueKind::mutator_without_definition:
        return "mutator_without_definition";
    case IssueKind::cycle:
        return "cycle";
    }
    return "unknown kind of issue";
}

// braced renders the elements of a range between braces, as C++ source has them.
template <class Range> std::string braced(const Range& range) { return std::format("{{{:n}}}", range); }

// indices renders indices between braces, with the name that -1 has where they are used: `none`
// for a key or a binding, `unset` for an axis of an activation.
inline std::string indices(const std::vector<dicxx::solver::Index>& xs, std::string_view minus_one) {
    std::string out = "{";
    for (std::size_t i = 0; i < xs.size(); ++i) {
        out += i == 0 ? "" : ", ";
        out += xs[i] == -1 ? std::string(minus_one) : std::format("{}", xs[i]);
    }
    return out + "}";
}

// joined renders the elements of a range with a function, separated by commas, between braces.
template <class Range, class Render> std::string joined(const Range& range, Render&& render) {
    std::string out = "{";
    bool first = true;
    for (const auto& element : range) {
        out += first ? "" : ", ";
        first = false;
        out += render(element);
    }
    return out + "}";
}

inline std::string source(const std::vector<dicxx::solver::Point>& points) {
    std::string out = "{";
    for (std::size_t i = 0; i < points.size(); ++i) {
        out += std::format("{}{{{}, {}}}", i == 0 ? "" : ", ", points[i].axis, points[i].choice);
    }
    return out + "}";
}

// source renders exclusions as the C++ expression that builds them.
inline std::string source(const std::vector<std::vector<dicxx::solver::Point>>& exclusions) {
    std::string out = "{";
    for (std::size_t i = 0; i < exclusions.size(); ++i) {
        out += (i == 0 ? "" : ", ") + source(exclusions[i]);
    }
    return out + "}";
}

// source renders a problem as the C++ expression that builds it, so that a failure on a generated
// problem can be kept as a test.
inline std::string source(const dicxx::solver::Problem& p) {
    std::string bindings;
    for (std::size_t i = 0; i < p.bindings.size(); ++i) {
        const dicxx::solver::Binding& b = p.bindings[i];
        bindings += std::format("{}{{{}, Kind::{}, {}, {}}}", i == 0 ? "" : ", ", b.key, name(b.kind), source(b.tags),
                                braced(b.deps));
    }
    return std::format("Problem{{.axes = {}, .keys = {}, .bindings = {{{}}}, .is_set = {}, .provided = {}, "
                       ".fallback = {}, .roots = {}}}",
                       braced(p.axes), p.keys, bindings, braced(p.is_set), braced(p.provided), braced(p.fallback),
                       braced(p.roots));
}

inline std::string source(const dicxx::solver::Issue& issue) {
    return std::format("{{IssueKind::{}, {}, {}, {}, {}}}", enumerator(issue.kind), issue.key, braced(issue.bindings),
                       issue.axis == dicxx::solver::none ? "none" : std::format("{}", issue.axis), braced(issue.cycle));
}

// source renders a solution as the C++ expression that builds it: the form of an expected value.
inline std::string source(const dicxx::solver::Solution& s) {
    auto list = [](const std::vector<dicxx::solver::Index>& xs) { return braced(xs); };
    return std::format("Solution{{.status = {}, .def = {}, .mutators = {}, .members = {}, .order = {}, .parent = {}, "
                       ".undetermined = {}, .issues = {}}}",
                       braced(s.status), indices(s.def, "none"), joined(s.mutators, list), joined(s.members, list),
                       braced(s.order), indices(s.parent, "none"), braced(s.undetermined),
                       joined(s.issues, [](const dicxx::solver::Issue& issue) { return source(issue); }));
}

inline std::string source(const dicxx::solver::Finding& f) {
    return std::format("{{{}, {}, {}, {}}}", source(f.issue), indices(f.cube, "unset"), braced(f.example), f.regions);
}

// source renders a verdict as the C++ expression that builds it: the form of an expected value.
inline std::string source(const dicxx::solver::Verdict& v) {
    auto finding = [](const dicxx::solver::Finding& f) { return source(f); };
    return std::format("Verdict{{.findings = {}, .reached = {}, .used = {}, .unused = {}, .incomplete = {}, "
                       ".examined = {}, .all = {}}}",
                       joined(v.findings, finding), braced(v.reached), braced(v.used), braced(v.unused), v.incomplete,
                       v.examined, joined(v.all, finding));
}

}  // namespace reporting

// The formatters take any context, as std::formattable asks of them: a range of these values is
// formatted through another context than std::format_context.

template <> struct std::formatter<dicxx::solver::Status> : std::formatter<std::string_view> {
    template <class Context> auto format(dicxx::solver::Status status, Context& context) const {
        return std::formatter<std::string_view>::format(reporting::name(status), context);
    }
};

template <> struct std::formatter<dicxx::solver::IssueKind> : std::formatter<std::string_view> {
    template <class Context> auto format(dicxx::solver::IssueKind kind, Context& context) const {
        return std::formatter<std::string_view>::format(dicxx::solver::to_string(kind), context);
    }
};

template <> struct std::formatter<dicxx::solver::Issue> : std::formatter<std::string> {
    template <class Context> auto format(const dicxx::solver::Issue& issue, Context& context) const {
        const std::string text = std::format("{{{} of key {}, bindings {}, axis {}, cycle {}}}", issue.kind, issue.key,
                                             issue.bindings, issue.axis, issue.cycle);
        return std::formatter<std::string>::format(text, context);
    }
};

template <> struct std::formatter<dicxx::solver::Finding> : std::formatter<std::string> {
    template <class Context> auto format(const dicxx::solver::Finding& finding, Context& context) const {
        const std::string text = std::format("{{{}, cube {}, example {}, regions {}}}", finding.issue, finding.cube,
                                             finding.example, finding.regions);
        return std::formatter<std::string>::format(text, context);
    }
};
