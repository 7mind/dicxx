// Declarations of roles that do not compile, and what the compiler says: a class is a task or a
// service by what its member function start returns, and a role is declared as what it is. The
// build checks the words; see ../CMakeLists.txt. Without a definition that selects a misuse the
// file compiles: that is the control.
#include "dicxx/roles/roles.hpp"

namespace {

// Report is a task: its start returns nothing.
struct Report {
    void start(const dicxx::cli::EntrypointArgs&) {}
};

// Listener is a service: its start returns what stops it.
struct Listener {
    dicxx::roles::Stop start(const dicxx::cli::EntrypointArgs&) { return {}; }
};

// Idle cannot be started.
struct Idle {};

dicxx::roles::Roles declared() {
    using namespace dicxx;
#if defined(MISUSE_TASK_AS_SERVICE)
    return roles::service<Report>(roles::Descriptor{.id = "report"});
#elif defined(MISUSE_SERVICE_AS_TASK)
    return roles::task<Listener>(roles::Descriptor{.id = "listener"});
#elif defined(MISUSE_NOTHING_TO_START)
    return roles::task<Idle>(roles::Descriptor{.id = "idle"});
#else
    return roles::Roles(roles::task<Report>(roles::Descriptor{.id = "report"}),
                        roles::service<Listener>(roles::Descriptor{.id = "listener"}));
#endif
}

}  // namespace

int main() { return declared().size() == 2 ? 0 : 1; }
