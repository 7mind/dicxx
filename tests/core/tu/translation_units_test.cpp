// One type has one identity in every translation unit of a program, and two types have two, also
// when they have one name.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include "core/tu/shared.hpp"

TEST(a_type_has_one_identity_in_every_translation_unit) {
    CHECK(definitions::widget_type() == use::widget_type());
    CHECK(definitions::widget_type() == dicxx::type_id<shared::Widget>());
    CHECK_EQ(definitions::widget_type().hash(), use::widget_type().hash());
    CHECK(definitions::gadget_key() == use::gadget_key());
    CHECK(!(definitions::widget_type() == dicxx::type_id<shared::Gadget>()));
}

TEST(a_module_of_one_translation_unit_is_planned_and_produced_in_another) {
    CHECK_EQ(use::made_in(definitions::widgets()), "definitions.cpp");
}

TEST(two_types_of_one_name_in_two_translation_units_are_two_types) {
    const shared::LocalType one = definitions::local();
    const shared::LocalType other = use::local();
    // they print alike, and the name is not the identity
    CHECK_EQ(one.name, other.name);
    CHECK(!(one.id == other.id));
}

TEST(a_closure_of_a_shared_header_is_one_type_in_every_translation_unit) {
    CHECK(definitions::stamp_type() == use::stamp_type());
    CHECK(definitions::stamp_type() == dicxx::type_id<decltype(shared::stamp)>());
    CHECK_EQ(definitions::stamp_type().hash(), use::stamp_type().hash());
}

TEST(two_closures_of_one_form_in_two_translation_units_are_two_types) {
    const shared::LocalType one = definitions::local_closure();
    const shared::LocalType other = use::local_closure();
    CHECK(!(one.id == other.id));
#if defined(__clang__)
    // Clang names a closure by the file that it stands in
    CHECK(one.name != other.name);
#else
    // GCC names it by its parameters: the two print alike
    CHECK_EQ(one.name, other.name);
#endif
}

TEST(an_alias_of_one_translation_unit_is_the_type_of_the_other) {
    CHECK(use::part_type() == definitions::widget_type());
    CHECK_EQ(use::part_type().hash(), definitions::widget_type().hash());
}

// Found by review: the identity of a type held the position of its declaration, which is another
// one in a unit that sees only a forward declaration. Two units then computed two descriptions of
// one type, and whichever the linker dropped left its hash behind in the code of its unit.
TEST(a_type_that_one_unit_only_declares_is_the_same_type_there) {
    // what the code of each unit computes when the program runs
    const shared::Hashes defined = definitions::late_hashes();
    const shared::Hashes declared = use::late_hashes();
    CHECK_EQ(declared.hash, defined.hash);
    CHECK_EQ(declared.key_hash, defined.key_hash);
    // a component made in the unit that defines the type is found in the unit that declares it
    CHECK(use::has_late(definitions::late_module()));
}

// Found by review: two units that used one enumeration as an axis did not link with
// AddressSanitizer. The descriptor of an axis held a std::source_location, and GCC 16.2 does not
// link an inline variable template with one in two units under -fsanitize=address
// (probes/asan_source_location).
TEST(an_axis_of_one_unit_is_chosen_in_another) {
    CHECK_EQ(use::finish_of(definitions::finished_widgets()), "glossy");
}
