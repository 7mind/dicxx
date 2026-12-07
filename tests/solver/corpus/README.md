# The distage conformance corpus

`distage-1.2.25.txt.gz` holds 56,459 questions about 4,000 small random modules and the answers of
the Scala implementation of distage, `io.7mind.izumi:distage-core_2.13:1.2.25`: for every module
and every partial activation of its axes, the plan that the upstream injector makes or the fact
that it refuses to plan. `../corpus_test.cpp` replays the questions against `dicxx::solver` and
compares the answers; it needs neither a JVM nor the network.

## Origin

The file is a byte-identical copy of `internal/conformance/corpus/distage-1.2.25.txt.gz` of
[Gore](https://github.com/7mind/gore) at revision `742f5ddd085f180423e81632705de8c88a2724f4`. Gore
is distributed under the MIT licence.

    sha256  182849c157e0c94f9618216bc84dee02ca5bd6081b1715c7d132f8334deae2f6  distage-1.2.25.txt.gz

## How Gore records it

`go run ./internal/conformance/cmd/record` in a checkout of Gore, with `scala-cli` on the path and,
the first time, the network:

1. it generates the modules with `conformance.Generate` (seed 20261206; a third of them without
   sets, a third with mutators, a quarter with up to 10 keys and 4 axes) and writes each one with
   every partial activation of its axes in the line protocol of `internal/conformance/protocol.go`;
2. the Scala driver `internal/conformance/oracle/oracle.scala` reads the protocol, builds every
   module with the released upstream artifact, plans it under every activation and prints one
   answer per question;
3. the recorder checks that there is one answer per question, that the driver threw on none, and
   that its own parser reads the result back, and stores the questions and the answers compressed.

The modules contain definitions, set elements and mutators, and no cycles. The corpus says nothing
about cycles, subcontexts, set elements that share an implementation, or mutators of a key that can
lose its definition.

## Format

Comment lines that begin with `#` name the artifact, the digest of the driver, the seed and the
date of the recording. The section `== INPUT` is the protocol text: `MODEL`, `SET`, `BIND`, `MUT`,
`SETEL`, `ROOTS`, one `ACT` line per question, `END`. The section `== OUTPUT` has one line per
question:

    PLAN <model> <activation> OK calls=<key>=<id>+<id>;... sets=<key>=[<id>+<id>];... imports=<key>,...
    PLAN <model> <activation> ERR <error classes>

`../model.hpp` has the parser and the description of every line.

## What the replay expects

The numbers of Gore's `docs/activation-semantics.md`:

| | Cases |
| --- | --- |
| same verdict, same definition per key, same mutators, same set members, same unbound keys | 52,885 |
| upstream refuses the module because a set element or a mutator anywhere in it is tagged on an axis without a choice; the solver examines such a binding only when its key is reached, and plans | 3,574 |
| any other difference | 0 |

39,184 of the questions use a partial activation.
