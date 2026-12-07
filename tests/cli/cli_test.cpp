// The parser of the command line, the declaration of options, the check of arguments against it,
// and the help text.
//
// After cli/cli_test.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal
// Mind) at revision 742f5dd. The name of every case is that of the Go test it ports.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstdio>
#include <initializer_list>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/cli/cli.hpp"

#include "cli/corpus.hpp"

namespace {

using namespace dicxx;

using Strings = std::vector<std::string>;
using Pairs = std::vector<std::pair<std::string, std::string>>;
using Values = std::vector<cli::RawValue>;

cli::EntrypointArgs ep(Strings raw, const Strings& flags, const Pairs& values, Strings free) {
    cli::EntrypointArgs out;
    out.raw = std::move(raw);
    out.free_args = std::move(free);
    for (const std::string& flag : flags) {
        out.flags.push_back(cli::RawFlag{flag});
    }
    for (const auto& [name, value] : values) {
        out.values.push_back(cli::RawValue{name, value});
    }
    return out;
}

cli::RoleArgs role(std::string id, cli::EntrypointArgs parameters) {
    return cli::RoleArgs{std::move(id), std::move(parameters)};
}

// parsed parses a command line that names no role twice.
cli::RoleAppArgs parsed(std::initializer_list<std::string_view> args) {
    auto got = cli::parse(args);
    REQUIRE(got.has_value());
    return std::move(*got);
}

std::vector<cli::RawFlag> flags(std::initializer_list<const char*> names) {
    std::vector<cli::RawFlag> out;
    for (const char* name : names) {
        out.push_back(cli::RawFlag{name});
    }
    return out;
}

// stripped removes the ANSI escape sequences that select a colour or a weight.
std::string stripped(std::string_view text) {
    constexpr std::string_view start = "\x1b[";
    std::string out;
    for (std::size_t i = 0; i < text.size();) {
        if (text.substr(i).starts_with(start)) {
            std::size_t end = i + start.size();
            while (end < text.size() && text[end] >= '0' && text[end] <= '9') {
                ++end;
            }
            if (end > i + start.size() && end < text.size() && text[end] == 'm') {
                i = end + 1;
                continue;
            }
        }
        out += text[i++];
    }
    return out;
}

// The schemas that internal/conformance/clicorpus/cli.scala of Gore builds for the upstream
// formatter, in the order of the corpus.
std::vector<std::pair<std::string, cli::ParserSchema>> doc_schemas() {
    const cli::ParserDef launcher =
        cli::options(cli::arg("log-level-root", "ll", "root log level", "{trace|debug|info|warn|error|critical}"),
                     cli::arg("log-format", "lf", "log format", "{text|json}"),
                     cli::flag("debug-dump-graph", "", "dump DI graph for debugging"),
                     cli::arg("use", "u", "activate a choice on functionality axis", "<axis>:<choice>"));
    const cli::ParserDef convert = cli::options(
        cli::arg("quality", "q", "output quality", "<0..100>"), cli::flag("force", "f", "overwrite the output"),
        cli::arg("format", "", "output format", "{jpg|png}"), cli::flag("quiet", "", "print nothing"));
    const cli::ParserDef multiline =
        cli::options(cli::arg("alpha", "a", "first line\nsecond line", "<v>"), cli::flag("beta", "", ""));

    const std::string base_doc = "izumi/distage role application launcher\n\nGeneral commandline format:\n\n"
                                 "  * launcher [launcher options] [:role-name [role options] -- <role-args>]";
    const std::string notes = "Notes:\n\n  * Example:\n\n    launcher :help :my-role -- my-role-arg :role2\n\n"
                              "Available functionality choices:\n  - repo:\n    - prod\n    - dummy";
    const cli::ParserDef none;
    return {
        {"launcher",
         cli::ParserSchema{cli::GlobalArgsSchema{launcher, base_doc, notes},
                           {cli::RoleParserSchema{"convert", convert, "convert images",
                                                  "Notes:\n\n  * the input is not modified", true},
                            cli::RoleParserSchema{"help", none, "show commandline help", "", false},
                            cli::RoleParserSchema{"bare", none, "", "", false},
                            cli::RoleParserSchema{"args-only", none, "", "", true}}}},
        {"empty", cli::ParserSchema{}},
        {"global-doc", cli::ParserSchema{cli::GlobalArgsSchema{none, "just a doc", ""}, {}}},
        {"roles-only", cli::ParserSchema{cli::GlobalArgsSchema{},
                                         {cli::RoleParserSchema{"a", convert, "", "", false},
                                          cli::RoleParserSchema{"b", none, "b doc", "b notes", true}}}},
        {"whitespace",
         cli::ParserSchema{
             cli::GlobalArgsSchema{multiline, "\n\n  doc with\n\n  blank lines \n\n", "\tnotes\twith tabs\t\n"},
             {cli::RoleParserSchema{"w", multiline, "  d  ", "n\n\nn2", true}}}},
        {"options-no-doc", cli::ParserSchema{cli::GlobalArgsSchema{convert, "", "notes only"},
                                             {cli::RoleParserSchema{"z", none, "", "only notes", false}}}},
    };
}

// ---- the same functions during constant evaluation ----

constexpr bool parses_during_constant_evaluation() {
    const auto got =
        cli::parse({"-u", "repo:dummy", "--log-format=json", ":api", "--listen=:8080", ":convert", "--", "in", "out"});
    if (!got.has_value() || got->roles.size() != 2) {
        return false;
    }
    const cli::ArgDef use = cli::arg("use", "u", "", "");
    const cli::ArgDef listen = cli::arg("listen", "l", "", "");
    const auto chosen = got->global_parameters.find_value(use);
    const auto address = got->roles[0].role_parameters.find_value(listen);
    return chosen.has_value() && chosen->value == "repo:dummy" && address.has_value() && address->value == ":8080" &&
           got->roles[1].role == "convert" && got->roles[1].role_parameters.free_args.size() == 2 &&
           !cli::parse({":a", ":b", ":a"}).has_value();
}
static_assert(parses_during_constant_evaluation());

constexpr bool checks_during_constant_evaluation() {
    const cli::ParserDef def =
        cli::options(cli::arg("listen", "l", "address", "<addr>"), cli::flag("verbose", "v", "more output"));
    const auto good = cli::parse({"-l", "a", "-v"});
    const auto bad = cli::parse({"-v", "file", "-x"});
    if (!def.defects().empty() || !def.check(good->global_parameters, false).has_value()) {
        return false;
    }
    const auto refused = def.check(bad->global_parameters, false);
    return !refused.has_value() && refused.error().problems.size() == 2 &&
           refused.error().problems[0] == "unknown option \"x\"" &&
           cli::options(cli::flag("x", "", ""), cli::flag("x", "", "")).defects().size() == 1;
}
static_assert(checks_during_constant_evaluation());

constexpr bool renders_during_constant_evaluation() {
    const cli::ParserDef def = cli::options(cli::arg("port", "p", "the port", "<n>"));
    const cli::ParserSchema schema{cli::GlobalArgsSchema{}, {cli::RoleParserSchema{"serve", def, "", "", true}}};
    return cli::make_docs(schema, false) ==
           ":serve [options] <args>\n\n  Options:\n  \n    -p <n>, --port=<n>\n        the port\n";
}
static_assert(renders_during_constant_evaluation());

}  // namespace

// Transcribed by Gore from upstream CliParserTest (izumi 27fc6cf7,
// fundamentals/fundamentals-platform/src/test/scala/izumi/fundamentals/platform/cli/CliParserTest.scala).
TEST(upstream_cli_parser_test) {
    const cli::EntrypointArgs global =
        ep({"--help", "--x=y", "--logs=json"}, {"help"}, {{"x", "y"}, {"logs", "json"}}, {});
    struct Expectation {
        std::vector<std::string_view> args;
        cli::RoleAppArgs want;
    };
    const std::vector<Expectation> expectations = {
        {{"--help", "--x=y", "--logs=json", ":role1", "--config=xxx", "arg1", "arg2", ":role2"},
         cli::RoleAppArgs{
             global,
             {role("role1", ep({"--config=xxx", "arg1", "arg2"}, {}, {{"config", "xxx"}}, {"arg1", "arg2"})),
              role("role2", {})}}},
        {{"--help", "--x=y", "--logs=json", ":role1", "--config=xxx", "arg1", "arg2", "--yyy=zzz", ":role2"},
         cli::RoleAppArgs{global,
                          {role("role1", ep({"--config=xxx", "arg1", "arg2", "--yyy=zzz"}, {},
                                            {{"config", "xxx"}, {"yyy", "zzz"}}, {"arg1", "arg2"})),
                           role("role2", {})}}},
        {{"--help", "--x=y", "--logsjson", ":role1", "--", "--config=xxx", "arg1", "arg2", "--yyy=zzz", ":role2"},
         cli::RoleAppArgs{ep({"--help", "--x=y", "--logsjson"}, {"help", "logsjson"}, {{"x", "y"}}, {}),
                          {role("role1", ep({"--", "--config=xxx", "arg1", "arg2", "--yyy=zzz"}, {}, {},
                                            {"--config=xxx", "arg1", "arg2", "--yyy=zzz"})),
                           role("role2", {})}}},
        {{"-x", "-aa", "bb", "-x", ":role1", "-x", "-x", "y", "-x", "--xx=yy"},
         cli::RoleAppArgs{ep({"-x", "-aa", "bb", "-x"}, {"x", "x"}, {{"aa", "bb"}}, {}),
                          {role("role1", ep({"-x", "-x", "y", "-x", "--xx=yy"}, {"x", "x"},
                                            {{"x", "y"}, {"xx", "yy"}}, {}))}}},
        {{":init", "./tmp"}, cli::RoleAppArgs{{}, {role("init", ep({"./tmp"}, {}, {}, {"./tmp"}))}}},
        {{":init", "--target=./tmp"},
         cli::RoleAppArgs{{}, {role("init", ep({"--target=./tmp"}, {}, {{"target", "./tmp"}}, {}))}}},
        {{":init", "-t", "./tmp"}, cli::RoleAppArgs{{}, {role("init", ep({"-t", "./tmp"}, {}, {{"t", "./tmp"}}, {}))}}},
    };
    for (const Expectation& expected : expectations) {
        const auto got = cli::parse(expected.args);
        REQUIRE(got.has_value());
        CHECK_EQ(clicorpus::canon(*got), clicorpus::canon(expected.want));
        CHECK(*got == expected.want);
    }
    CHECK(parsed({"-x"}).global_parameters.flags == flags({"x"}));
    CHECK(parsed({"-x", "value"}).global_parameters.values == (Values{{"x", "value"}}));
    CHECK(parsed({"--x=value"}).global_parameters.values == (Values{{"x", "value"}}));
}

// The rules that the documentation of cli::parse states.
TEST(parse_rules) {
    // a role starts wherever its name stands, also after "--"
    cli::RoleAppArgs got = parsed({":a", "--", "x", ":b", "y"});
    REQUIRE_EQ(got.roles.size(), std::size_t{2});
    CHECK_EQ(got.roles[1].role, "b");
    CHECK(got.roles[0].role_parameters.free_args == Strings{"x"});

    // a lone colon is an argument, and a role name may contain colons
    got = parsed({":", ":a:b", ":"});
    CHECK(got.global_parameters.free_args == Strings{":"});
    REQUIRE_EQ(got.roles.size(), std::size_t{1});
    CHECK_EQ(got.roles[0].role, "a:b");
    CHECK(got.roles[0].role_parameters.free_args == Strings{":"});

    // "--name value" is a value too; a single dash never splits at "="
    got = parsed({"--name", "value", "-a=b", "free"});
    CHECK(got.global_parameters.values == (Values{{"name", "value"}, {"a=b", "free"}}));
    CHECK(got.global_parameters.free_args.empty());

    // free arguments and options interleave; a flag at the end stays a flag
    got = parsed({"one", "-f", "--g", "--h=1", "two", "-k"});
    CHECK(got.global_parameters.free_args == (Strings{"one", "two"}));
    CHECK(got.global_parameters.flags == flags({"f", "g", "k"}));
    CHECK(got.global_parameters.values == (Values{{"h", "1"}}));

    // only the first "=" splits; names and values may be empty
    got = parsed({"--a=b=c", "--=v", "--x=", "-"});
    CHECK(got.global_parameters.values == (Values{{"a", "b=c"}, {"", "v"}, {"x", ""}}));
    CHECK(got.global_parameters.flags == flags({""}));

    // nothing at all
    got = parsed({});
    CHECK(got.roles.empty());
    CHECK(got.global_parameters.raw.empty());

    // the arguments are kept as they were given
    got = parsed({"-a", ":r", "--", "-b"});
    CHECK(got.global_parameters.raw == Strings{"-a"});
    REQUIRE_EQ(got.roles.size(), std::size_t{1});
    CHECK(got.roles[0].role_parameters.raw == (Strings{"--", "-b"}));
}

// A command line comes as the arguments of main, as texts that own their characters, or as views.
TEST(parse_takes_any_range_of_texts) {
    const char* const argv[] = {"program", "-v", ":a", "x"};
    const auto from_argv = cli::parse(std::span<const char* const>(argv).subspan(1));
    const auto from_strings = cli::parse(Strings{"-v", ":a", "x"});
    Strings owned{"-v", ":a", "x"};
    const auto from_lvalue = cli::parse(owned);
    REQUIRE(from_argv.has_value());
    REQUIRE(from_strings.has_value());
    REQUIRE(from_lvalue.has_value());
    CHECK(*from_argv == *from_strings);
    CHECK(*from_argv == *from_lvalue);
    CHECK(*from_argv == parsed({"-v", ":a", "x"}));
}

TEST(duplicated_roles) {
    const auto got = cli::parse({":b", "-x", ":a", ":b", ":c", ":a", ":a"});
    REQUIRE(!got.has_value());
    CHECK(got.error().roles == (Strings{"a", "b"}));
    CHECK_EQ(got.error().to_string(), "duplicated roles: a, b");
    // the arguments are returned with the error
    CHECK_EQ(got.error().parsed.roles.size(), std::size_t{6});
    CHECK(got.error().parsed.roles[0].role_parameters.flags == flags({"x"}));
}

// The text that follows the report of a malformed command line is Gore's, byte for byte.
TEST(example_of_the_format) {
    const std::string want = "General commandline format:\n"
                             "\n"
                             "  [OPTION...] [ROLE...]\n"
                             "\n"
                             "    OPTION is one of the following:\n"
                             "\n"
                             "      --flag-name\n"
                             "      --value-name=value\n"
                             "      -flag\n"
                             "      -shortname value\n"
                             "\n"
                             "    ROLE is :role-name [OPTION...] [--] [<role-argument>...]\n"
                             "\n"
                             "Example:\n"
                             "\n"
                             "  -with-flag --option=value :my-role\n"
                             "  -with-flag --option=value :my-role --role-config=myconfig.json :other-role\n"
                             "  -with-flag --option=value :first-role --role-config=myconfig.json -- "
                             "--role-option=value role args here \\\n"
                             "    :convert -- input.txt output.jpg\n"
                             "\n"
                             "Try ':help' to get application specific help";
    CHECK_EQ(std::string(cli::example), want);
}

// Every recorded answer of the upstream parser.
TEST(corpus) {
    constexpr std::size_t recorded_cases = 34425;
    constexpr int reported_mismatches = 5;
    const auto corpus = clicorpus::load(DICXX_CLI_CORPUS);
    REQUIRE(corpus.has_value());
    for (const std::string& line : corpus->header) {
        std::fprintf(stderr, "    %s\n", line.c_str());
    }
    std::size_t with_roles = 0;
    std::size_t duplicated = 0;
    std::size_t agreeing = 0;
    std::size_t differing = 0;
    for (const clicorpus::Case& recorded : corpus->cases) {
        const auto outcome = cli::parse(recorded.args);
        const std::string got = clicorpus::canon(outcome);
        const cli::RoleAppArgs& arguments = outcome.has_value() ? *outcome : outcome.error().parsed;
        duplicated += outcome.has_value() ? 0 : 1;
        with_roles += arguments.roles.empty() ? 0 : 1;
        if (got == recorded.upstream) {
            ++agreeing;
            continue;
        }
        if (++differing <= reported_mismatches) {
            std::fprintf(stderr, "    parse(%s)\n      upstream: %s\n      here:     %s\n",
                         clicorpus::list(recorded.args).c_str(), recorded.upstream.c_str(), got.c_str());
        }
    }
    std::fprintf(stderr, "    %zu command lines (%zu with roles, %zu with duplicated roles): %zu agree, %zu differ\n",
                 corpus->cases.size(), with_roles, duplicated, agreeing, differing);
    // the corpus has not lost its subject
    CHECK_EQ(corpus->cases.size(), recorded_cases);
    CHECK(duplicated > 0);
    CHECK(with_roles > 0);
    bool names_the_oracle = false;
    for (const std::string& line : corpus->header) {
        names_the_oracle = names_the_oracle || line == "oracle: io.7mind.izumi:fundamentals-platform_2.13:1.2.25";
    }
    CHECK(names_the_oracle);
    CHECK_EQ(differing, std::size_t{0});
    CHECK_EQ(agreeing, recorded_cases);
}

TEST(help_is_upstreams_byte_for_byte) {
    const auto corpus = clicorpus::load(DICXX_CLI_CORPUS);
    REQUIRE(corpus.has_value());
    const auto schemas = doc_schemas();
    REQUIRE_EQ(corpus->docs.size(), schemas.size());
    for (const auto& [name, schema] : schemas) {
        const std::string* want = corpus->doc(name);
        REQUIRE(want != nullptr);
        const std::string got = cli::make_docs(schema, false);
        if (!CHECK(got == *want)) {
            std::fprintf(stderr, "    schema %s\n--- upstream\n%s\n--- here\n%s\n", name.c_str(), want->c_str(),
                         got.c_str());
        }
    }
    // the recorded help is what the test thinks it is
    const std::string* launcher = corpus->doc("launcher");
    REQUIRE(launcher != nullptr);
    CHECK(launcher->find("  Options:\n  \n    -ll {trace|debug|info|warn|error|critical}, "
                         "--log-level-root={trace|debug|info|warn|error|critical}\n        root log level\n") !=
          std::string::npos);
}

// With colors the text is the same, with names wrapped in escape sequences.
TEST(help_colors) {
    for (const auto& [name, schema] : doc_schemas()) {
        const std::string plain = cli::make_docs(schema, false);
        const std::string colored = cli::make_docs(schema, true);
        CHECK_EQ(stripped(colored), plain);
        CHECK(plain.find('\x1b') == std::string::npos);
    }
    const cli::ParserDef def =
        cli::options(cli::arg("port", "p", "the port", "<n>"), cli::flag("quiet", "", "say nothing"));
    const cli::ParserSchema schema{cli::GlobalArgsSchema{}, {cli::RoleParserSchema{"serve", def, "", "", true}}};
    const std::string got = cli::make_docs(schema, true);
    const std::string want = "\x1b[32m\x1b[1m:serve\x1b[0m\x1b[33m [options]\x1b[0m\x1b[35m <args>\x1b[0m\n\n"
                             "  Options:\n  \n    \x1b[33m-p\x1b[0m <n>, \x1b[33m--port\x1b[0m=<n>\n"
                             "        the port\n    \n    \x1b[33m-quiet\x1b[0m\n        say nothing\n";
    CHECK_EQ(got, want);
}

TEST(parser_def) {
    const cli::ArgDef listen = cli::arg("listen", "l", "address", "<addr>");
    const cli::ArgDef verbose = cli::flag("verbose", "v", "more output");
    const cli::ArgDef plain = cli::flag("plain", "", "no short name");
    const cli::ParserDef def = cli::options(listen, verbose, plain);
    CHECK(def.defects().empty());
    CHECK(!def.empty());
    CHECK(def.enumerate() == (std::vector<cli::ArgDef>{listen, verbose, plain}));
    // a definition is a value: a further option makes another definition
    const cli::ParserDef longer = def.flag("more", "m", "one more");
    CHECK_EQ(def.enumerate().size(), std::size_t{3});
    CHECK_EQ(longer.enumerate().size(), std::size_t{4});
    CHECK(def.arg("a", "", "", "<v>").flag("b", "", "").enumerate().back() == cli::flag("b", "", ""));

    struct Match {
        cli::ArgDef def;
        std::string_view name;
        bool want;
    };
    for (const Match& match : {Match{listen, "listen", true}, Match{listen, "l", true}, Match{listen, "li", false},
                               Match{plain, "plain", true}, Match{plain, "", false}}) {
        CHECK_EQ(match.def.matches(match.name), match.want);
    }
    CHECK_EQ(listen.to_string(), "-l, --listen");
    CHECK_EQ(verbose.to_string(), "-v, -verbose");
    CHECK_EQ(plain.to_string(), "-plain");

    const cli::EntrypointArgs args = parsed({"-l", "a", "--verbose", "--listen=b", "-x", "c", "-v"}).global_parameters;
    const auto first = args.find_value(listen);
    REQUIRE(first.has_value());
    CHECK_EQ(first->value, "a");
    CHECK(args.find_values(listen) == (Values{{"l", "a"}, {"listen", "b"}}));
    CHECK(!args.find_value(verbose).has_value());
    CHECK(args.has_flag(verbose));
    CHECK(!args.has_flag(plain));
    CHECK(!args.has_flag(listen));
    CHECK(args.find_values(plain).empty());

    // the definition without options declares nothing and can be asked everything
    const cli::ParserDef none;
    CHECK(none.empty());
    CHECK(none.enumerate().empty());
    CHECK(none.defects().empty());
    CHECK(none.check(cli::EntrypointArgs{}, false).has_value());
    CHECK(!none.find("x").has_value());
    // an option is declared without a definition too
    CHECK_EQ(cli::flag("x", "", "doc").name, "x");
}

TEST(parser_def_mistakes) {
    const std::map<std::string, cli::ParserDef> mistakes = {
        {"an option needs a name", cli::options(cli::flag("", "x", ""))},
        {"the long name \"--port\" of an option must be given without dashes",
         cli::options(cli::arg("--port", "", "", ""))},
        {"the short name \"-p\" of an option must be given without dashes",
         cli::options(cli::arg("port", "-p", "", ""))},
        {"the long name \"a=b\" of an option must not contain '=' or a space", cli::options(cli::flag("a=b", "", ""))},
        {"the short name \"a b\" of an option must not contain '=' or a space",
         cli::options(cli::flag("ab", "a b", ""))},
        {"the option \"x\" has the same short and long name", cli::options(cli::flag("x", "x", ""))},
        {"the option name \"port\" is declared twice",
         cli::options(cli::arg("port", "", "", ""), cli::flag("port", "", ""))},
        {"the option name \"p\" is declared twice",
         cli::options(cli::arg("port", "p", "", ""), cli::flag("path", "p", ""))},
        {"the option name \"u\" is declared twice", cli::options(cli::arg("use", "u", "", ""), cli::flag("u", "", ""))},
    };
    for (const auto& [want, def] : mistakes) {
        bool reported = false;
        for (const std::string& defect : def.defects()) {
            reported = reported || defect == want;
        }
        if (!CHECK(reported)) {
            std::fprintf(stderr, "    want \"%s\", got %zu defects\n", want.c_str(), def.defects().size());
        }
    }
    // a correct definition after a faulty one does not hide the fault, and the fault does not spread
    const cli::ParserDef def = cli::options(cli::flag("", "", ""), cli::flag("fine", "f", ""));
    CHECK(def.defects() == Strings{"an option needs a name"});
    // a name that quotes or breaks a line is shown so that the message stays one line
    CHECK(cli::options(cli::flag("a\n\"b", "", "")).defects() ==
          Strings{"the long name \"a\\n\\\"b\" of an option must not contain '=' or a space"});
}

// What a message quotes is shown as Go's %q shows it: a message stays one line whatever a command
// line holds.
TEST(quoting) {
    using cli::detail::quote;
    static_assert(quote("plain") == "\"plain\"");
    CHECK_EQ(quote(""), "\"\"");
    CHECK_EQ(quote("a \"b\" \\ c"), "\"a \\\"b\\\" \\\\ c\"");
    CHECK_EQ(quote("line\nbreak\ttab\r"), "\"line\\nbreak\\ttab\\r\"");
    CHECK_EQ(quote(std::string_view("\x01\x7f", 2)), "\"\\x01\\x7f\"");
    // text beyond ASCII is kept when it is well-formed UTF-8, and a stray byte is written out
    CHECK_EQ(quote("gr\xc3\xbc\xc3\x9f dich"), "\"gr\xc3\xbc\xc3\x9f dich\"");
    CHECK_EQ(quote("\xe2\x82\xac"), "\"\xe2\x82\xac\"");
    CHECK_EQ(quote("a\xff" "b"), "\"a\\xffb\"");
    CHECK_EQ(quote("cut \xc3"), "\"cut \\xc3\"");
}

TEST(check) {
    const cli::ParserDef def =
        cli::options(cli::arg("listen", "l", "address", "<addr>"), cli::flag("verbose", "v", "more output"));

    CHECK(def.check(parsed({"-l", "a", "--listen=b", "-v", "--verbose"}).global_parameters, false).has_value());
    // free arguments where they are accepted
    CHECK(def.check(parsed({"-v", "--", "x", "y"}).global_parameters, true).has_value());

    struct Refusal {
        std::vector<std::string_view> args;
        bool free;
        Strings want;
    };
    const std::vector<Refusal> refusals = {
        {{"-x"}, false, {"unknown option \"x\""}},
        {{"--y=1"}, false, {"unknown option \"y\""}},
        {{"-l"}, false, {"the option -l, --listen needs a value"}},
        {{"--listen"}, false, {"the option -l, --listen needs a value"}},
        {{"-v", "file"},
         true,
         {"the flag -v, -verbose takes no value, but was given \"file\"; write free arguments after \"--\""}},
        {{"--verbose=1"},
         false,
         {"the flag -v, -verbose takes no value, but was given \"1\"; write free arguments after \"--\""}},
        {{"a", "b"}, false, {"unexpected arguments: a b"}},
        {{"x", "-q", "--z=1", "-l"},
         false,
         {"unknown option \"q\"", "the option -l, --listen needs a value", "unknown option \"z\"",
          "unexpected arguments: x"}},
    };
    for (const Refusal& refusal : refusals) {
        const auto arguments = cli::parse(refusal.args);
        REQUIRE(arguments.has_value());
        const auto checked = def.check(arguments->global_parameters, refusal.free);
        REQUIRE(!checked.has_value());
        CHECK(checked.error().problems == refusal.want);
        std::string joined;
        for (const std::string& problem : refusal.want) {
            joined += (joined.empty() ? "" : "\n") + problem;
        }
        CHECK_EQ(checked.error().to_string(), joined);
    }
}
