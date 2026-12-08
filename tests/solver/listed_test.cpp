// What formats a std::vector in the messages of the ported tests where the standard library does
// not format a range: solver/listed.hpp. The function is compiled and run here with every
// standard library, and compared with std::format where that formats a range itself.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <format>
#include <string>
#include <vector>

#include "solver/listed.hpp"
#include "solver/reporting.hpp"

namespace {

// as_the_standard_library compares the two renderings of a list with what std::format gives for
// it, where the standard library formats ranges; elsewhere std::format is the formatter of
// listed.hpp, and the comparison says that the formatter calls the function.
template <class T> void as_std_format(const std::vector<T>& values) {
    CHECK_EQ(reporting::listed(values, true), std::format("{}", values));
    CHECK_EQ(reporting::listed(values, false), std::format("{:n}", values));
}

}  // namespace

TEST(a_list_is_written_between_brackets_with_commas) {
    const std::vector<int> numbers{1, -2, 3};
    CHECK_EQ(reporting::listed(numbers, true), "[1, -2, 3]");
    CHECK_EQ(reporting::listed(numbers, false), "1, -2, 3");
    CHECK_EQ(reporting::listed(std::vector<int>{}, true), "[]");
    CHECK_EQ(reporting::listed(std::vector<int>{}, false), "");
    CHECK_EQ(reporting::listed(std::vector<int>{7}, true), "[7]");
    as_std_format(numbers);
    as_std_format(std::vector<int>{});
    as_std_format(std::vector<long>{7});
}

TEST(texts_are_quoted_and_lists_are_nested) {
    const std::vector<std::string> texts{"repo",       "",           "two words",
                                         "a \"quoted\" one", "back\\slash", "a\ttab\nand a line"};
    CHECK_EQ(reporting::listed(texts, true),
             "[\"repo\", \"\", \"two words\", \"a \\\"quoted\\\" one\", \"back\\\\slash\", \"a\\ttab\\nand a line\"]");
    as_std_format(texts);

    const std::vector<std::vector<int>> nested{{1, 2}, {}, {3}};
    CHECK_EQ(reporting::listed(nested, true), "[[1, 2], [], [3]]");
    CHECK_EQ(reporting::listed(nested, false), "[1, 2], [], [3]");
    as_std_format(nested);

    const std::vector<std::vector<std::string>> nested_texts{{"a", "b"}, {"c"}};
    CHECK_EQ(reporting::listed(nested_texts, true), "[[\"a\", \"b\"], [\"c\"]]");
    as_std_format(nested_texts);
}

TEST(truth_values_and_the_values_of_the_solver_are_written_as_std_format_writes_them) {
    const std::vector<bool> truths{true, false, true};
    CHECK_EQ(reporting::listed(truths, true), "[true, false, true]");
    as_std_format(truths);

    // the formatter of a status is that of a text, and std::format writes it in quotes in a list
    using dicxx::solver::Status;
    const std::vector<Status> statuses{Status::unreached, Status::bound, Status::failed};
    CHECK_EQ(reporting::listed(statuses, true), "[\"unreached\", \"bound\", \"failed\"]");
    as_std_format(statuses);

    const std::vector<dicxx::solver::Issue> issues{dicxx::solver::Issue{}};
    CHECK_EQ(reporting::listed(issues, false), reporting::in_quotes(std::format("{}", issues[0])));
    as_std_format(issues);
}

TEST(a_list_in_a_message_is_formatted_with_the_other_values) {
    const std::vector<int> order{2, 0, 1};
    const std::vector<std::string> keys{"X", "Y"};
    CHECK_EQ(std::format("order {} of the keys {}, bare: {:n}", order, keys, order),
             "order [2, 0, 1] of the keys [\"X\", \"Y\"], bare: 2, 0, 1");
    CHECK_EQ(reporting::braced(order), "{2, 0, 1}");
}
