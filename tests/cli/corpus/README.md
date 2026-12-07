# The command-line conformance corpus

`upstream-1.2.25.txt.gz` holds 34,425 command lines with the answers of the command-line parser of
the distage role launcher, and the help text that its formatter renders for six schemas. The
answers are those of the Scala implementation,
`io.7mind.izumi:fundamentals-platform_2.13:1.2.25`. `../cli_test.cpp` asks `dicxx::cli` the same
questions and compares the answers; it needs neither a JVM nor the network.

## Origin

The file is a byte-identical copy of `internal/conformance/clicorpus/upstream-1.2.25.txt.gz` of
[Gore](https://github.com/7mind/gore) at revision `742f5ddd085f180423e81632705de8c88a2724f4`. Gore
is distributed under the MIT licence.

    sha256  6282c2c9104988ed92373329cc49491ebcd23e33a97c7100afa63d02aa2e93b4  upstream-1.2.25.txt.gz

## How Gore records it

`go run ./internal/conformance/cmd/recordcli` in a checkout of Gore, with `scala-cli` on the path
and, the first time, the network:

1. `clicorpus.Questions` (`internal/conformance/clicorpus/clicorpus.go`) generates the command
   lines from 24 tokens that cover every shape the parser tells apart, and the borders between
   them: `x`, `y`, `-x`, `-y`, `--x`, `--y=1`, `--x=y`, `--`, `:r`, `:q`, `:`, `-`, `--=`, `--=v`,
   `-a=b`, `::`, `:r:x`, `a:b`, the empty argument, `=`, `---x`, `--x=`, `--x=a=b` and a blank.
   The questions are the empty command line, every sequence of one, two and three tokens (14,424
   of them), and 20,000 random sequences of four to ten tokens (seed 20261207);
2. the Scala driver `internal/conformance/clicorpus/cli.scala` parses every command line with the
   released upstream artifact and renders the help of its six schemas;
3. the recorder checks that there is one answer per question and that its own parser reads the
   result back, and stores the questions with the answers, compressed.

The command lines are made of ASCII tokens only. The parser treats other arguments by the same
rules, but no recording shows that upstream agrees on them.

## Format

Comment lines begin with `# ` and name the artifact, the SHA-256 digest of the driver, the seed,
the counts and the date of the recording. Every other line is one answer:

    P <arguments> => OK <entrypoint>[ | <role> <entrypoint>]...
    P <arguments> => ERR <roles>
    D <name> <text>

`P` is a command line: `OK` with the arguments of the application and of each role in order, or
`ERR` with the sorted names of the roles that are named more than once. `D` is the help of the
schema of that name.

| Token | Is |
| --- | --- |
| a text | its bytes in hexadecimal, lower case; `.` for the empty text |
| `<arguments>`, `<roles>` | texts joined by commas; `-` for none |
| `<entrypoint>` | `r=<raw arguments>;f=<flags>;v=<values>;a=<free arguments>`, each a list like `<arguments>` |
| a value | `<name>:<value>`, two texts |
| `<role>` | the name of the role, a text |

`../corpus.hpp` has the reader and renders an answer of `dicxx::cli::parse` in the same canonical
form, as `clicorpus.Canon` of Gore does; the comparison is of these texts.

## What the replay expects

| | Cases |
| --- | --- |
| command lines | 34,425 |
| of them with roles | 20,071 |
| of them with a role named twice, which is the only error of the parser | 2,929 |
| the same answer as upstream | 34,425 |
| any difference | 0 |

The six help texts (`launcher`, `empty`, `global-doc`, `roles-only`, `whitespace`,
`options-no-doc`) are compared byte for byte with what `dicxx::cli::make_docs` renders for the same
schemas, which `../cli_test.cpp` builds as `cli.scala` does.
