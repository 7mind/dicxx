constexpr dicxx::StaticReport wiring = dicxx::roles::check_static(shop, dicxx::roles::CheckConfig{});
static_assert(wiring.ok, wiring.message);
