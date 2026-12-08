// Found by review: without static reflection the name of a type was one variable for the program
// whose size followed what a translation unit printed. Two units that print one type with two
// lengths defined it with two sizes; the linker kept one of them, and the other unit read it with
// its own length, beyond its end. Every name must be what one of the units prints, byte for byte:
// the name of the type when the program runs, and the name inside what a provider and a plan say.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <string>

#include "core/tu/names_types.hpp"

#include "core/tu/names.hpp"

namespace {

// replaced returns a text with every occurrence of `what` replaced by `with`.
std::string replaced(std::string text, const std::string& what, const std::string& with) {
    for (std::size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + with.size())) {
        text.replace(at, what.size(), with);
    }
    return text;
}

// One type as the two units of the program speak of it.
struct Spoken {
    named::Said first;
    named::Said second;

    // is_a_name holds for a text that is the name as one of the units prints it
    bool is_a_name(const std::string& text) const { return text == first.printed || text == second.printed; }

    // with_one_name returns a text with a mark in the place of the name, whichever unit printed it:
    // two texts that differ only in that become equal. The longer name goes first: the shorter one
    // may be its beginning.
    std::string with_one_name(const std::string& text) const {
        const std::string mark = "<the type>";
        const bool first_is_longer = first.printed.size() > second.printed.size();
        const std::string& longer = first_is_longer ? first.printed : second.printed;
        const std::string& shorter = first_is_longer ? second.printed : first.printed;
        return replaced(replaced(text, longer, mark), shorter, mark);
    }
};

void check_names(const Spoken& spoken, const std::string& description, const std::string& step) {
    for (const named::Said* said : {&spoken.first, &spoken.second}) {
        CHECK(spoken.is_a_name(said->read));
        CHECK(spoken.is_a_name(said->name));
        // nothing but the name stands where the name stands: no byte of another object, and no end
        // of a text before the end
        CHECK_EQ(spoken.with_one_name(said->described), description);
        CHECK(spoken.with_one_name(said->plan).find(step) != std::string::npos);
        CHECK(said->described.find('\0') == std::string::npos);
        CHECK(said->plan.find('\0') == std::string::npos);
    }
}

}  // namespace

TEST(a_specialisation_that_two_units_write_differently_has_the_name_that_one_of_them_prints) {
    const Spoken cache{names_first::cache(), names_second::cache()};
    CHECK_EQ(cache.first.printed, "named::Cache<named::UserRecord>");
#if !defined(__clang__)
    // the premise, with the compiler that this was found with: the two units print two names
    CHECK_EQ(cache.second.printed, "named::Cache<named::UserRecord, named::LeastRecentlyUsedEvictionPolicy>");
#endif
    check_names(cache, "<the type>() -> <the type>", "make <the type> := <the type>() -> <the type> (");
}

TEST(a_closure_that_two_units_include_by_two_paths_has_the_name_that_one_of_them_prints) {
    const Spoken closure{names_first::closure(), names_second::closure()};
#if defined(__clang__)
    // the premise, with the compiler that this was found with: the two units print two names
    CHECK(closure.first.printed != closure.second.printed);
    CHECK(closure.second.printed.find("core/tu/../tu/names_types.hpp") != std::string::npos);
#endif
    check_names(closure, "<the type>(named::Config) -> named::Service",
                "make named::Service := <the type>(named::Config) -> named::Service (");
}
