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

// computed by the compiler, from what this unit sees of the type
constexpr std::uint64_t late_hash = dicxx::type_id<shared::Late>().hash();
constexpr std::uint64_t late_key_hash = dicxx::key_of<shared::Late>().hash();
}  // namespace

namespace definitions {

dicxx::Module widgets() {
    using namespace dicxx;
    return module(make<shared::Widget>().from_value(shared::Widget{"definitions.cpp"}), make<shared::Gadget>());
}

dicxx::TypeId widget_type() { return dicxx::type_id<shared::Widget>(); }
dicxx::Key gadget_key() { return dicxx::key_of<shared::Gadget>(); }
shared::LocalType local() { return {dicxx::type_id<Local>(), std::string(dicxx::type_id<Local>().name())}; }

shared::Compiled late_compiled() { return {late_hash, late_key_hash}; }
dicxx::Module late_module() {
    using namespace dicxx;
    return module(make<shared::Late>().from_value(shared::Late{}));
}

}  // namespace definitions
