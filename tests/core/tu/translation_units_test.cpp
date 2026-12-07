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
