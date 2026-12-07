// The translation unit that defines the module.
#include "core/tu/shared.hpp"

namespace {
struct Local {
    int here = 1;
};
}  // namespace

namespace definitions {

dicxx::Module widgets() {
    using namespace dicxx;
    return module(make<shared::Widget>().from_value(shared::Widget{"definitions.cpp"}), make<shared::Gadget>());
}

dicxx::TypeId widget_type() { return dicxx::type_id<shared::Widget>(); }
dicxx::Key gadget_key() { return dicxx::key_of<shared::Gadget>(); }
shared::LocalType local() { return {dicxx::type_id<Local>(), std::string(dicxx::type_id<Local>().name())}; }

}  // namespace definitions
