// The expectations that Gore transcribed from the tests of upstream distage at izumi 27fc6cf7:
// distage-core/src/test/scala/izumi/distage/injector/AxisTest.scala and PlanVerifierTest.scala.
// They are tables here, so that the tests at run time and the constant evaluation in
// constexpr_test.cpp check the same cases.
//
// A port of the tables of TestUpstreamInjectorExpectations (internal/solver/solve_test.go) and of
// TestUpstreamVerifierExpectations (internal/solver/verify_test.go) of Gore (github.com/7mind/gore,
// MIT licence) at revision 742f5dd.
#pragma once

#include <string_view>
#include <utility>
#include <vector>

#include "solver/model.hpp"

namespace upstream {

// Expect is the plan that upstream's injector makes under one activation.
struct Expect {
    std::string_view act;
    // want is "FAIL", or the selections "key=id", the sets "set=[a+b]" and the keys "import:key"
    // that upstream leaves as imports, in sorted order.
    std::string_view want;
};

// InjectorCase is a module of an upstream test with the plans that the test expects.
struct InjectorCase {
    std::string_view name;
    conformance::Model model;
    std::vector<Expect> cases;
};

// injector_cases returns the modules of AxisTest and the injector assertions inside
// PlanVerifierTest.
constexpr std::vector<InjectorCase> injector_cases() {
    using namespace notation;
    return {
        {"AxisTest: choose between dependency implementations",
         model("T", "", {def("I0", "T", "repo:dummy"), def("I1", "T", "repo:prod")}),
         {{"repo:prod", "T=I1"}, {"repo:dummy", "T=I0"}}},
        {"AxisTest: remove the sole existing implementation if the opposite axis is the current choice",
         model("T", "", {def("I0", "T", "repo:dummy")}),
         {{"repo:prod", "import:T"}}},
        {"AxisTest: an implementation with no axis and one with the current/opposite/unset choice",
         model("T", "", {def("I0", "T", ""), def("I1", "T", "repo:prod")}),
         {{"repo:prod", "T=I1"}, {"repo:dummy", "T=I0"}, {"", "FAIL"}, {"mode:prod", "FAIL"}}},
        {"AxisTest: an implementation with no axis and one with more choices than the current choice",
         model("T", "", {def("I0", "T", ""), def("I1", "T", "repo:prod mode:prod")}),
         {{"mode:prod", "FAIL"}}},
        {"AxisTest: a sole existing implementation with an axis is selected unless contradicted",
         model("T", "", {def("I1", "T", "repo:prod mode:prod")}),
         {{"repo:prod", "T=I1"}, {"mode:prod", "T=I1"}, {"", "T=I1"}}},
        {"AxisTest #1221: choose set elements with expected axis tag",
         model("S", "S", {elem("e1", "S", "repo:prod"), elem("e2", "S", "repo:dummy"), elem("e5", "S", "")}),
         {{"repo:dummy", "S=[e2+e5]"}}},
        {"AxisTest #1221: throw on elements with at least one undefined axis",
         model("S", "S", {elem("e1", "S", "repo:prod"), elem("e5", "S", "")}),
         {{"", "FAIL"}}},
        {"AxisTest #1221: throw on elements with an undefined axis (several elements)",
         model("S", "S",
               {elem("e1", "S", "repo:prod"), elem("e2", "S", "repo:dummy"), elem("e3", "S", "repo:dummy mode:test"),
                elem("e5", "S", "")}),
         {{"", "FAIL"}}},
        {"AxisTest: exclude set elements with unselected unsaturated axis",
         model("S", "S", {elem("e1", "S", "repo:prod")}),
         {{"repo:dummy", "S=[]"}, {"repo:prod", "S=[e1]"}}},
        {"AxisTest: choose according to specificity rules, defaults module",
         model("C", "", {def("Green", "C", ""), def("RED", "C", "style:allcaps")}),
         {{"style:allcaps", "C=RED"}, {"style:normal", "C=Green"}, {"", "FAIL"}}},
        {"AxisTest: choose according to specificity rules, specificity module",
         model("C", "",
               {def("Blue", "C", "mode:test"), def("Green", "C", "mode:prod"),
                def("RED", "C", "mode:prod style:allcaps")}),
         {{"mode:prod style:allcaps", "C=RED"},
          {"mode:test style:allcaps", "C=Blue"},
          {"mode:prod style:normal", "C=Green"},
          {"mode:test", "C=Blue"},
          {"style:normal", "FAIL"}}},
        {"PlanVerifierTest: Verifier flags conflicting activations",
         model("F1", "",
               {def("1", "F1", "a1:a"), def("2", "F1", "a1:b"), def("3", "F1", "a2:c"), def("4", "F1", "a2:d")}),
         {{"a1:b a2:d", "FAIL"}, {"a1:b", "FAIL"}}},
        {"PlanVerifierTest: Verifier flags conflicting activations in dependency",
         model("F1", "",
               {def("B", "F1", "a1:a", "F2"), def("B2", "F1", "a1:b", "F2"), def("C", "F2", "a1:a"),
                def("D", "F2", "a1:b"), def("C2", "F2", "a2:c"), def("D2", "F2", "a2:d")}),
         {{"a1:b a2:d", "FAIL"}}},
        {"PlanVerifierTest: Verifier flags conflicting activations with partially shared axis",
         model("F1", "",
               {def("1", "F1", "a1:a a3:e"), def("2", "F1", "a1:b a3:f"), def("3", "F1", "a1:a a2:c"),
                def("4", "F1", "a1:b a2:d")}),
         {{"a1:b a2:d", "FAIL"}, {"a1:b", "FAIL"}}},
        {"PlanVerifierTest: Verifier flags shadowed activations",
         model("F1", "",
               {def("A", "F1", "a1:a"), def("A2", "F1", "a1:a a2:c"), def("A3", "F1", "a1:a a2:d"),
                def("A4", "F1", "a1:b")}),
         {{"a1:a a2:c", "F1=A2"}, {"a1:a", "FAIL"}}},
        {"PlanVerifierTest: Verifier flags shadowed defaults",
         model("F1", "", {def("A", "F1", ""), def("A2", "F1", "a1:a"), def("A3", "F1", "a1:b")}),
         {{"a1:b", "F1=A3"}, {"", "FAIL"}}},
        {"PlanVerifierTest: Verifier handles less-specific activations",
         model("F1", "",
               {def("A", "F1", "a1:a"), def("A2", "F1", "a1:a a2:c"), def("B", "F1", "a1:b", "F2"),
                def("C", "F2", "a2:c"), def("D", "F2", "a2:d")}),
         {{"a1:a", "FAIL"},
          {"a1:a a2:d", "F1=A"},
          {"a1:a a2:c", "F1=A2"},
          {"a1:b", "FAIL"},
          {"a1:b a2:c", "F1=B F2=C"},
          {"a1:b a2:d", "F1=B F2=D"}}},
        {"PlanVerifierTest: Verifier flags shadowed activations in specificity activation chains",
         model("F1", "",
               {def("A", "F1", "a1:a"), def("A5", "F1", "a1:a a2:d"), def("A2", "F1", "a1:a a2:c"),
                def("A3", "F1", "a1:a a2:c a3:e"), def("A4", "F1", "a1:a a2:c a3:f"), def("A6", "F1", "a1:b")}),
         {{"a1:a", "FAIL"},
          {"a1:a a2:d", "F1=A5"},
          {"a1:a a2:d a3:f", "F1=A5"},
          {"a1:a a2:c", "FAIL"},
          {"a1:a a2:c a3:e", "F1=A3"},
          {"a1:a a2:c a3:f", "F1=A4"},
          {"a1:b", "F1=A6"},
          {"a1:b a2:d", "F1=A6"},
          {"a1:b a2:c", "F1=A6"},
          {"a1:b a2:c a3:e", "F1=A6"}}},
        {"PlanVerifierTest: Verifier handles specificity activation chains",
         model("F1", "",
               {def("A2", "F1", "a1:a"), def("A5", "F1", "a1:a a2:d"), def("A4", "F1", "a1:a a2:c a3:f"),
                def("B", "F1", "a1:b a2:c", "F2"), def("A6", "F1", "a1:b a2:d"), def("CE", "F2", "a2:c a3:e"),
                def("C", "F2", "a2:c")}),
         {{"a1:a", "FAIL"},
          {"a1:a a2:d", "F1=A5"},
          {"a1:a a2:d a3:f", "F1=A5"},
          {"a1:a a2:c", "FAIL"},
          {"a1:a a2:c a3:e", "F1=A2"},
          {"a1:a a2:c a3:f", "F1=A4"},
          {"a1:b", "FAIL"},
          {"a1:b a2:d", "F1=A6"},
          {"a1:b a2:c", "FAIL"},
          {"a1:b a2:c a3:e", "F1=B F2=CE"},
          {"a1:b a2:c a3:f", "F1=B F2=C"},
          {"a1:b a2:d a3:e", "F1=A6"},
          {"a1:b a2:d a3:f", "F1=A6"}}},
    };
}

// VerifierCase is a module of upstream's PlanVerifierTest with what verification says here.
struct VerifierCase {
    std::string_view name;
    conformance::Model model;
    bool ok = false;
    // unused lists the identifiers of the bindings that are never selected, sorted.
    std::string_view unused;
    // upstream is what the upstream verifier answers.
    std::string_view upstream;
};

// verifier_cases returns the modules of PlanVerifierTest.
//
// Where the upstream verifier fails a module because a binding can never be selected
// (ShadowedActivation), every complete activation still plans: here that is the list of unused
// bindings, not a failure. Where it fails with UnsaturatedAxis, the bindings in question are
// unreachable under every activation, and are unused here. A binding that is only ever part of a
// conflict is never selected either, so it is unused as well.
constexpr std::vector<VerifierCase> verifier_cases() {
    using namespace notation;
    auto f1 = [](std::vector<conformance::Bind> more) {
        std::vector<conformance::Bind> binds{def("A", "F1", "a1:a"), def("B", "F1", "a1:b", "F2")};
        for (conformance::Bind& b : more) {
            binds.push_back(std::move(b));
        }
        return binds;
    };
    return {
        {"simple axis", model("F1", "", f1({def("C", "F2", "a2:c"), def("D", "F2", "a2:d")})), true, "", "passes"},
        {"axis fork that mentions the only applicable axis",
         model("F1", "", f1({def("C", "F2", "a1:b a2:c"), def("D", "F2", "a1:b a2:d")})), true, "", "passes"},
        {"only choice along the only applicable axis", model("F1", "", f1({def("C", "F2", "a1:b")})), true, "",
         "passes"},
        {"axis fork with inapplicable axes",
         model("F1", "", f1({def("C", "F2", "a1:a a2:c"), def("D", "F2", "a1:a a2:d")})), false, "C D",
         "UnsaturatedAxis"},
        {"only choice along inapplicable axis", model("F1", "", f1({def("C", "F2", "a1:a")})), false, "C",
         "UnsaturatedAxis"},
        {"missing import only for ImplB", model("F1", "", f1({})), false, "", "MissingImport"},
        {"conflicting activations",
         model("F1", "",
               {def("1", "F1", "a1:a"), def("2", "F1", "a1:b"), def("3", "F1", "a2:c"), def("4", "F1", "a2:d")}),
         false, "1 2 3 4", "UnsolvableConflict"},
        {"axis-less unsolvable conflicts", model("F1", "", {def("1", "F1", ""), def("2", "F1", "")}), false, "1 2",
         "DuplicateActivations"},
        {"less-specific activations",
         model("F1", "",
               {def("A", "F1", "a1:a"), def("A2", "F1", "a1:a a2:c"), def("B", "F1", "a1:b", "F2"),
                def("C", "F2", "a2:c"), def("D", "F2", "a2:d")}),
         true, "", "passes"},
        {"specificity activation chains",
         model("F1", "",
               {def("A2", "F1", "a1:a"), def("A5", "F1", "a1:a a2:d"), def("A4", "F1", "a1:a a2:c a3:f"),
                def("B", "F1", "a1:b a2:c", "F2"), def("A6", "F1", "a1:b a2:d"), def("CE", "F2", "a2:c a3:e"),
                def("C", "F2", "a2:c")}),
         true, "", "passes"},
        {"shadowed activations",
         model("F1", "",
               {def("A", "F1", "a1:a"), def("A2", "F1", "a1:a a2:c"), def("A3", "F1", "a1:a a2:d"),
                def("A4", "F1", "a1:b")}),
         true, "A", "ShadowedActivation"},
        {"shadowed defaults", model("F1", "", {def("A", "F1", ""), def("A2", "F1", "a1:a"), def("A3", "F1", "a1:b")}),
         true, "A", "ShadowedActivation"},
        {"shadowed activations in specificity chains",
         model("F1", "",
               {def("A", "F1", "a1:a"), def("A5", "F1", "a1:a a2:d"), def("A2", "F1", "a1:a a2:c"),
                def("A3", "F1", "a1:a a2:c a3:e"), def("A4", "F1", "a1:a a2:c a3:f"), def("A6", "F1", "a1:b")}),
         true, "A A2", "ShadowedActivation, twice"},
    };
}

}  // namespace upstream
