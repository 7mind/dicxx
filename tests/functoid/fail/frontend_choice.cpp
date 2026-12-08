// Which frontend a compiler gets must not be decided silently where it changes what a program
// means.
//
// An application that says something with an annotation is wired differently when nothing reads
// the annotation. GCC 16 has static reflection only with -freflection and accepts an annotation
// without it (probes/annotation_without_reflection.cpp). So with such a compiler the library does
// not compile without the flag, unless DICXX_NO_REFLECTION asks for the frontend without
// reflection; and in that frontend an annotation of the library does not compile.
//
// Without a macro this is an application for the frontend with reflection: the build compiles it
// without -freflection, which must fail, and with it. The other cases are for the frontend
// without reflection: ANNOTATION_NONE says everything in the forms that both frontends read, and
// every other ANNOTATION_* has one annotation of the library in its place.
#include <string>
#include <utility>

#include "dicxx/dicxx.hpp"

namespace choice {

struct Database {
    std::string url;
};

// copies from the primary database to the replica
#if defined(ANNOTATION_INJECT)

struct Replication {
    [[=dicxx::inject]] Replication(Database& primary, Database& replica) : text(primary.url + " -> " + replica.url) {}
    explicit Replication(std::string text) : text(std::move(text)) {}
    std::string text;
};

#elif defined(ANNOTATION_NONE) || defined(ANNOTATION_NAMED_AXIS) || defined(ANNOTATION_NO_CHOICE)

struct Replication {
    using dicxx_inject = void(Database&, dicxx::NamedParameter<Database&, "replica">);

    Replication(Database& primary, Database& replica) : text(primary.url + " -> " + replica.url) {}
    explicit Replication(std::string text) : text(std::move(text)) {}
    std::string text;
};

#else

struct Replication {
    Replication(Database& primary, [[=dicxx::named("replica")]] Database& replica) : text(primary.url + " -> " + replica.url) {}
    std::string text;
};

#endif

#if defined(ANNOTATION_NAMED_AXIS)
enum class [[=dicxx::named("repo")]] Repo { prod, dummy };
#elif defined(ANNOTATION_NO_CHOICE)
enum class Repo { prod, dummy, count [[=dicxx::no_choice]] };
#else
enum class Repo { prod, dummy };
#endif

}  // namespace choice

int main() {
    using namespace dicxx;
    const Module module = dicxx::module(make<choice::Database>().from_value(choice::Database{"primary"}),
                                        make<choice::Database>().named("replica").tagged(choice::Repo::prod).from_value(
                                            choice::Database{"replica"}),
                                        make<choice::Replication>());
    auto ran = Injector().run(module, Activation{choice::Repo::prod}, [](choice::Replication& made) { return made.text; });
    // the replica is the component with the name, not the primary database once more
    return ran.has_value() && *ran == "primary -> replica" ? 0 : 1;
}
