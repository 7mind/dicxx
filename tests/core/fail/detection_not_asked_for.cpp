// The classes of detection_fixtures.hpp as a user of the frontend without static reflection
// compiles them: without DICXX_CONSTRUCTOR_DETECTION. A class that the detection would make by
// another constructor than static reflection does, or that the detection alone would read, does
// not compile as a component: no constructor is looked for, and the diagnostic names the ways
// out. It is the diagnostic of dicxx::constructor<T>(), whichever definition asks for the
// constructor.
//
// Each case is compiled on its own, with its macro and DICXX_NO_REFLECTION defined, and the build
// checks the text of the diagnostic (detection.cmake).
#include <any>
#include <string>

#include "core/detection_fixtures.hpp"
#include "dicxx/dicxx.hpp"

#if DICXX_REFLECTION
#error "these cases are about the frontend without static reflection: compile them with DICXX_NO_REFLECTION"
#endif
#if defined(DICXX_CONSTRUCTOR_DETECTION)
#error "these cases are about what a user has by default: compile them without DICXX_CONSTRUCTOR_DETECTION"
#endif

namespace misuse {

using namespace dicxx;
using namespace unseen;

#if defined(MISUSE_CACHED)
// the class of docs/reflection.md, as a component that is made by its own constructor
const Module app = module(make<Config>().from_value(Config{}), make<Logger>().from_value(Logger{}), make<Cached>());
#elif defined(MISUSE_AUDITED)
// as the implementation of a key
const Module app = module(make<Repository>().from<Audited>());
#elif defined(MISUSE_TWO_OF_WHICH_ONE_IS_SEEN)
// as a functoid
const auto made = constructor<TwoOfWhichOneIsSeen>();
#elif defined(MISUSE_NONE)
// the control: the class that declares its constructor, and a binding that names the parameter
// types of the constructor of a class that declares nothing
const Module app = module(make<Config>().from_value(Config{}), make<CachedAndDeclared>(),
                          make<Cached>().from(constructor_with<Cached, const Config&>()));
#else
#error "define the case to compile"
#endif

}  // namespace misuse

int main() {
#if defined(MISUSE_NONE)
    using namespace dicxx;
    const auto made = Injector().run(misuse::app, Activation{}, [](unseen::CachedAndDeclared& declared, unseen::Cached& bound) {
        return std::string(declared.how) + ", " + bound.how;
    });
    return made.has_value() && *made == "CachedAndDeclared(const Config&), Cached(const Config&)" ? 0 : 1;
#else
    return 0;
#endif
}
