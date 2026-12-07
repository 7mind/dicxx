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

namespace {
// computed by the compiler, from what this unit sees of the type
constexpr std::uint64_t late_hash = dicxx::type_id<shared::Late>().hash();
constexpr std::uint64_t late_key_hash = dicxx::key_of<shared::Late>().hash();
}  // namespace

shared::Compiled late_compiled() { return {late_hash, late_key_hash}; }

bool has_late(const dicxx::Module& module) {
    using namespace dicxx;
    const auto planned = plan(module, Activation{}, {key_of<shared::Late>()});
    if (!planned.has_value()) {
        return false;
    }
    const auto locator = Injector().produce(*planned);
    return locator.has_value() && locator->has(key_of<shared::Late>()) && locator->find<shared::Late>() != nullptr;
}

std::string made_in(const dicxx::Module& module) {
    using namespace dicxx;
    auto ran = Injector().run(module, Activation{}, [](const shared::Gadget& gadget) { return gadget.widget->made_in; });
    return ran.has_value() ? *ran : ran.error().to_string();
}

}  // namespace use
