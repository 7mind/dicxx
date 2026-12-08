// The translation unit that defines the module.
#include "core/tu/shared.hpp"

// the definition of the type that the shared header only declares
struct shared::Late {
    int value = 7;
};

namespace {
struct Local {
    int here = 1;
};
// use.cpp has a closure of the same form, in the same line and column
constexpr auto mark = [] { return 1; };
}  // namespace

namespace definitions {

dicxx::Module widgets() {
    using namespace dicxx;
    return module(make<shared::Widget>().from_value(shared::Widget{"definitions.cpp"}), make<shared::Gadget>());
}

dicxx::TypeId widget_type() { return dicxx::type_id<shared::Widget>(); }
dicxx::Key gadget_key() { return dicxx::key_of<shared::Gadget>(); }
shared::LocalType local() { return {dicxx::type_id<Local>(), std::string(dicxx::type_id<Local>().name())}; }
dicxx::TypeId stamp_type() { return dicxx::type_id<decltype(shared::stamp)>(); }
shared::LocalType local_closure() {
    return {dicxx::type_id<decltype(mark)>(), std::string(dicxx::type_id<decltype(mark)>().name())};
}

shared::Hashes late_hashes() { return {dicxx::type_id<shared::Late>().hash(), dicxx::key_of<shared::Late>().hash()}; }
dicxx::Module late_module() {
    using namespace dicxx;
    return module(make<shared::Late>().from_value(shared::Late{}));
}

dicxx::Module finished_widgets() {
    using namespace dicxx;
    return module(make<shared::Widget>().tagged(shared::Finish::matte).from_value(shared::Widget{"matte"}),
                  make<shared::Widget>().tagged(shared::Finish::glossy).from_value(shared::Widget{"glossy"}));
}

}  // namespace definitions
