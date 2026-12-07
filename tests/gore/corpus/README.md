# The recorded answers of Gore's solver

`gore-solver-742f5dd.txt.gz` holds what the solver of [Gore](https://github.com/7mind/gore)
answers on generated problems: the package `internal/solver` at revision
`742f5ddd085f180423e81632705de8c88a2724f4`. `include/dicxx/solver/` is a transcription of that
package, and `tests/gore/replay_test.cpp` asks it the same questions and compares every recorded
field of every answer.

Gore is distributed under the MIT licence. The corpus is the output of its solver on problems that
come from the generators of its test `internal/solver/verify_test.go`; the recorder,
`tools/record-gore/main.go`, carries copies of them.

## What is recorded

| Problems | Questions about each |
| --- | --- |
| 2,400 random problems: `randomProblem` and `randomExclusions` with the eight shapes of `TestVerifyAgreesWithExhaustivePlanning` in turn, 300 per shape, and with the seed of that test, so that they are its first 2,400 problems | `Solve` under the empty activation, under every complete activation (under 16 chosen ones if there are more) and under the activations that are neither empty nor complete (under 8 chosen ones if there are more); `Verify` with the exclusions of the problem, once with the default budget and once with a budget of 7 pairs |
| the 3 problems of `TestVerifyScale`: `layered` with seed 1 and with 2,000 keys, 8 axes and 3 choices, with 5,000, 16 and 2, and with 20,000, 20 and 3 | `Verify` with the default budget |

That is 2,403 problems, 28,827 solutions and 4,803 verdicts. The shapes have what the corpus of
distage does not have: dependency cycles, exclusions, provided keys and fallbacks, beside sets and
mutators. Every problem and every question is valid: the errors of `Compile`, `Solve` and `Verify`
are not recorded.

## The format

The text is a sequence of lines, and a line is a sequence of tokens with one space between them.
Every line begins with a keyword. There are no comments and no empty lines, and both parsers, the
one in the recorder and `tests/gore/corpus.hpp`, refuse a line that the grammar does not expect.

```
corpus    = header record*
header    = "corpus gore-solver 1"
            "gore" REVISION
            "recorder" DIGEST                                   SHA-256 of tools/record-gore/main.go
            "seeds problems" N "activations" N "scale" N
            "counts problems" N "solutions" N "verdicts" N
record    = "problem" NAME
            "axes" N*                                           the choices of every axis
            "keys" N
            "sets" FLAG{keys}
            "provided" FLAG{keys}
            "fallback" OPT{keys}
            "roots" N*
            ("binding" N KIND "tags" POINT* "deps" N*)*         its key first; in declaration order
            ("exclusion" POINT+)*
            solution* verdict*
            "end"
solution  = "solve" OPT{axes}                                   the activation
            "status" STATUS{keys}
            "def" OPT{keys}
            "mutators" LIST{keys}
            "members" LIST{keys}
            "order" N*
            "parent" OPT{keys}
            "undetermined" N*
            ("issue" issue)*
verdict   = "verify budget" N                                   0 is the default budget
            ("finding" finding)*                                Findings
            ("on-finding" finding)*                             what OnFinding received, in that order
            "reached" FLAG{keys}
            "used" FLAG{bindings}
            "unused" N*
            "incomplete" FLAG
            "examined" N
issue     = ISSUE "key" N "bindings" N* "axis" OPT "cycle" N*
finding   = issue "cube" OPT{axes} "example" OPT{axes} "regions" N
```

`X{keys}` is one `X` per key, and likewise for the axes and the bindings of the problem. Each rule
of `header`, `record`, `solution` and `verdict` that begins with a quoted keyword is one line.

| Token | Is |
| --- | --- |
| `N` | a decimal number without a sign and without leading zeros |
| `OPT` | `N`, or `-` for `None` and for `Unset` |
| `LIST` | numbers joined by commas, or `-` for the empty list |
| `POINT` | an axis and a choice, as `N:N` |
| `FLAG` | `0` or `1` |
| `KIND` | `define`, `mutate` or `element` |
| `STATUS` | `u` unreached, `b` bound, `i` imported, `d` delegated or `f` failed |
| `ISSUE` | `missing`, `conflict`, `undetermined-element`, `undetermined-mutator`, `mutator-without-definition` or `cycle` |
| `NAME` | lower-case letters, digits and dashes |
| `REVISION`, `DIGEST` | 40 and 64 hexadecimal digits in lower case |

The fields have the names of the Go types `Problem`, `Solution`, `Issue`, `Verdict` and `Finding`.
In dicxx the `on-finding` lines are `Verdict::all` under `VerifyOptions::keep_all_findings`.

## Recording again

```sh
tools/record-gore/record.sh <path to a Gore checkout>
```

The script needs git and the development shell of the flake, for Go, tar and gzip, and no network.
It refuses a checkout that does not have the pinned commit. It only reads the checkout: the
revision is exported into a temporary directory, the recorder is built and run as a package of
that export, because it imports an internal package of Gore, and the text is compressed with
`gzip -n`.

Before the recorder prints anything, it checks that

- its copies of the generators have the text of their originals in the exported revision;
- Gore examines 16,827, 30,772 and 1,104,113 pairs for the three problems of `TestVerifyScale`,
  the numbers which that test expects;
- its own parser reads the text back, and Gore gives the recorded answers again when it is asked
  from the text alone.

With the tools of the flake the script reproduces the file byte for byte. The header of the corpus
holds the SHA-256 digest of the recorder, and the replay compares it with the file in the tree:
after any change of `tools/record-gore/main.go` the corpus has to be recorded again.
