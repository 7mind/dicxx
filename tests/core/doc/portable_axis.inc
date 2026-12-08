// An axis is an enumeration. Its choices are the enumerators in the order of their values, which
// is the order of their declaration unless the values say otherwise: the values of a portable
// axis go up, and lie between -128 and 127.
enum class Mode { test, live };

// dicxx_axis, a function beside the enumeration, says what an annotation would say: another name
// for the axis, another name for a choice, and an enumerator that is no choice.
enum class Repo { prod, dummy, count };
constexpr auto dicxx_axis(Repo) {
    return dicxx::AxisDeclaration<Repo>().named("repo").choice(Repo::dummy, "memory").no_choice(Repo::count);
}
