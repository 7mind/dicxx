// The translation unit that plans and produces what the other one defined.
#include "core/tu/shared.hpp"

namespace {
struct Local {
    double there = 2;
};
// definitions.cpp has a closure of the same form, in the same line and column
constexpr auto mark = [] { return 2; };
using Part = shared::Widget;
}  // namespace

namespace use {

dicxx::TypeId widget_type() { return dicxx::type_id<shared::Widget>(); }
dicxx::Key gadget_key() { return dicxx::key_of<shared::Gadget>(); }
shared::LocalType local() { return {dicxx::type_id<Local>(), std::string(dicxx::type_id<Local>().name())}; }
dicxx::TypeId stamp_type() { return dicxx::type_id<decltype(shared::stamp)>(); }
shared::LocalType local_closure() {
    return {dicxx::type_id<decltype(mark)>(), std::string(dicxx::type_id<decltype(mark)>().name())};
}
dicxx::TypeId part_type() { return dicxx::type_id<Part>(); }

shared::Hashes late_hashes() { return {dicxx::type_id<shared::Late>().hash(), dicxx::key_of<shared::Late>().hash()}; }

bool has_late(const dicxx::Module& module) {
    using namespace dicxx;
    const auto planned = plan(module, Activation{}, {key_of<shared::Late>()});
    if (!planned.has_value()) {
        return false;
    }
    const auto locator = Injector().produce(*planned);
    return locator.has_value() && locator->has(key_of<shared::Late>()) && locator->find<shared::Late>() != nullptr;
}

std::string finish_of(const dicxx::Module& module) {
    using namespace dicxx;
    auto ran = Injector().run(module, Activation{shared::Finish::glossy}, [](const shared::Widget& widget) { return widget.made_in; });
    return ran.has_value() ? *ran : ran.error().to_string();
}

std::string made_in(const dicxx::Module& module) {
    using namespace dicxx;
    auto ran = Injector().run(module, Activation{}, [](const shared::Gadget& gadget) { return gadget.widget->made_in; });
    return ran.has_value() ? *ran : ran.error().to_string();
}

}  // namespace use
