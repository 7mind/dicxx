// The translation unit that plans and produces what the other one defined.
#include "core/tu/shared.hpp"

namespace {
struct Local {
    double there = 2;
};
}  // namespace

namespace use {

dicxx::TypeId widget_type() { return dicxx::type_id<shared::Widget>(); }
dicxx::Key gadget_key() { return dicxx::key_of<shared::Gadget>(); }
shared::LocalType local() { return {dicxx::type_id<Local>(), std::string(dicxx::type_id<Local>().name())}; }

std::string made_in(const dicxx::Module& module) {
    using namespace dicxx;
    auto ran = Injector().run(module, Activation{}, [](const shared::Gadget& gadget) { return gadget.widget->made_in; });
    return ran.has_value() ? *ran : ran.error().to_string();
}

}  // namespace use
