// One of the two units of the spelling test; see spelling.hpp.
#include <cstddef>

#include "core/tu/spelling.hpp"

namespace {
// the default is written out: the first mention of the type in this unit
inline constexpr std::size_t first_mention = sizeof(spelled::Cache<spelled::User, spelled::Lru>);
}  // namespace

#include "core/tu/spelled_app.hpp"

namespace spelled_long {

namespace {
#if DICXX_DEFINE_STATIC
constexpr dicxx::StaticPlan made_here = dicxx::plan_static(spelled::app, {}, dicxx::roots<spelled::Reader>());
static_assert(made_here.ok(), made_here.message());
#endif
static_assert(first_mention > 0);
}  // namespace

spelled::Said said() {
    const dicxx::TypeId type = dicxx::type_id<spelled::UserCache>();
    return {std::string(type.name()), type.hash(), dicxx::key_of<spelled::UserCache>().hash()};
}

dicxx::Locator produce() {
    using namespace dicxx;
    return Injector().produce(plan(spelled::app(), Activation{}, roots<spelled::Reader, spelled::UserCache>()).value()).value();
}

bool finds(const dicxx::Locator& locator) {
    return locator.find<spelled::UserCache>() != nullptr && locator.has(dicxx::key_of<spelled::UserCache>());
}

#if DICXX_DEFINE_STATIC
const dicxx::StaticPlan& static_plan() { return made_here; }

std::string thaws(const dicxx::StaticPlan& plan) {
    const auto thawed = plan.thaw(spelled::app());
    return thawed.has_value() ? std::string() : thawed.error();
}
#endif

}  // namespace spelled_long
