// Probe: reflection of the constructors of an ordinary class (P2996R13 with P3096R12): their
// enumeration, the predicates that tell them apart, their parameters, and in-place construction of
// a type that can be neither copied nor moved through a pack of spliced parameter types.
#include <meta>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace probe {

struct Clock {
    long now = 7;
};

class Session {
  public:
    Session(Clock& clock, std::string user) : clock_(&clock), user_(std::move(user)) {}
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    template <class T> explicit Session(T) = delete;

    long started() const { return clock_->now; }
    const std::string& user() const { return user_; }

  private:
    explicit Session(int) : clock_(nullptr) {}
    Clock* clock_;
    std::string user_;
};

consteval std::vector<std::meta::info> injectable_constructors(std::meta::info type) {
    std::vector<std::meta::info> out;
    for (auto m : std::meta::members_of(type, std::meta::access_context::unchecked())) {
        if (!std::meta::is_constructor(m) || std::meta::is_template(m)) {
            continue;
        }
        if (std::meta::is_copy_constructor(m) || std::meta::is_move_constructor(m)) {
            continue;
        }
        if (std::meta::is_deleted(m) || !std::meta::is_public(m)) {
            continue;
        }
        out.push_back(m);
    }
    return out;
}

static_assert(injectable_constructors(^^Session).size() == 1);

inline constexpr std::meta::info constructor = injectable_constructors(^^Session)[0];
static_assert(std::meta::parameters_of(constructor).size() == 2);
static_assert(std::meta::type_of(std::meta::parameters_of(constructor)[0]) == ^^Clock&);
// ^^std::string reflects the alias, not the type it names: comparisons need dealias
static_assert(std::meta::type_of(std::meta::parameters_of(constructor)[1]) != ^^std::string);
static_assert(std::meta::type_of(std::meta::parameters_of(constructor)[1]) == std::meta::dealias(^^std::string));
static_assert(std::meta::parent_of(constructor) == ^^Session);

// the default constructor of a class without declared constructors is found as well
struct Plain {
    int value = 3;
};
consteval bool has_default_constructor(std::meta::info type) {
    for (auto m : std::meta::members_of(type, std::meta::access_context::unchecked())) {
        if (std::meta::is_default_constructor(m)) {
            return true;
        }
    }
    return false;
}
static_assert(has_default_constructor(^^Plain));
static_assert(std::meta::is_aggregate_type(^^Plain));

template <std::meta::info Constructor>
inline constexpr auto parameters = std::define_static_array(std::meta::parameters_of(Constructor));

template <class P> decltype(auto) pass(void* erased) {
    using Object = std::remove_cvref_t<P>;
    if constexpr (std::is_lvalue_reference_v<P>) {
        return static_cast<P>(*static_cast<Object*>(erased));
    } else {
        return P(*static_cast<Object*>(erased));
    }
}

template <class T, std::meta::info Constructor, class Indices> struct Construct;
template <class T, std::meta::info Constructor, std::size_t... I>
struct Construct<T, Constructor, std::index_sequence<I...>> {
    static T* at(void* storage, void** arguments) {
        return ::new (storage)
            T(pass<typename[:std::meta::type_of(parameters<Constructor>[I]):]>(arguments[I])...);
    }
};

}  // namespace probe

int main() {
    using namespace probe;
    static_assert(!std::is_copy_constructible_v<Session> && !std::is_move_constructible_v<Session>);
    Clock clock;
    std::string user = "ada";
    void* arguments[] = {&clock, &user};
    alignas(Session) unsigned char storage[sizeof(Session)];
    Session* session =
        Construct<Session, constructor, std::make_index_sequence<parameters<constructor>.size()>>::at(storage, arguments);
    bool ok = session->started() == 7 && session->user() == "ada";
    session->~Session();
    return ok ? 0 : 1;
}
