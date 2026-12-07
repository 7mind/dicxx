// Misuse that the library refuses at compile time. Each case is compiled on its own, with its
// macro defined, and the build checks the text of the diagnostic.
#include <memory>

#include "dicxx/functoid.hpp"

namespace misuse {

struct Component {
    int value = 0;
};

struct OnlyMovable {
    std::unique_ptr<int> p;
};

struct TwoConstructors {
    TwoConstructors(int) {}
    TwoConstructors(long, long) {}
};

struct TwoMarked {
    [[=dicxx::inject]] TwoMarked(int) {}
    [[=dicxx::inject]] TwoMarked(long, long) {}
};

struct Abstract {
    virtual ~Abstract() = default;
    virtual void run() = 0;
};

class Hidden {
    Hidden() = default;
};

struct Base {};
struct AggregateWithBase : Base {
    int x;
};

inline Component global;

#if defined(MISUSE_RVALUE_PARAMETER)
auto f = dicxx::functoid([](Component&& c) { return c.value; });
#elif defined(MISUSE_VALUE_OF_NONCOPYABLE)
auto f = dicxx::functoid([](OnlyMovable m) { return m.p != nullptr; });
#elif defined(MISUSE_GENERIC_LAMBDA)
auto f = dicxx::functoid([](auto c) { return c; });
#elif defined(MISUSE_MUTABLE_LAMBDA)
auto f = dicxx::functoid([n = 0](Component& c) mutable { return c.value + ++n; });
#elif defined(MISUSE_NOT_CALLABLE)
auto f = dicxx::functoid(42);
#elif defined(MISUSE_SEVERAL_CONSTRUCTORS)
auto f = dicxx::constructor<TwoConstructors>();
#elif defined(MISUSE_SEVERAL_MARKED)
auto f = dicxx::constructor<TwoMarked>();
#elif defined(MISUSE_ABSTRACT)
auto f = dicxx::constructor<Abstract>();
#elif defined(MISUSE_NO_PUBLIC_CONSTRUCTOR)
auto f = dicxx::constructor<Hidden>();
#elif defined(MISUSE_AGGREGATE_WITH_BASE)
auto f = dicxx::constructor<AggregateWithBase>();
#elif defined(MISUSE_NOT_A_CLASS)
auto f = dicxx::constructor<int>();
#elif defined(MISUSE_RVALUE_RESULT)
auto f = dicxx::functoid([](Component& c) -> Component&& { return static_cast<Component&&>(c); });
#elif defined(MISUSE_CONST_REFERENCE_RESULT)
auto f = dicxx::functoid([]() -> const Component& { return global; });
#elif defined(MISUSE_MEMBER_FUNCTION)
struct Service {
    int run(Component& c) { return c.value; }
};
auto f = dicxx::functoid<&Service::run>();
#elif defined(MISUSE_NOT_A_FUNCTION)
auto f = dicxx::functoid<42>();
#elif defined(MISUSE_NO_SUCH_CONSTRUCTOR)
auto f = dicxx::constructor_with<TwoConstructors, int, int, int>();
#elif defined(MISUSE_SIGNATURE_NOT_CALLABLE)
auto f = dicxx::functoid<int(Component&)>([](const auto& text) { return text.size(); });
#elif defined(MISUSE_SIGNATURE_OF_A_NUMBER)
auto f = dicxx::functoid<int(int)>(42);
#elif defined(MISUSE_AMBIGUOUS_CONSTRUCTOR_CALL)
// The annotated constructor takes its component by value, another one by reference: the call with
// a copy fits both, and C++ refuses to choose. The library must not choose either.
struct Ambiguous {
    [[=dicxx::inject]] explicit Ambiguous(Component) {}
    explicit Ambiguous(const Component&) {}
};
auto f = dicxx::constructor<Ambiguous>();
#elif defined(MISUSE_NONE)
auto f = dicxx::functoid([](Component& c) { return c.value; });
#else
#error "define the case to compile"
#endif

}  // namespace misuse

int main() { return 0; }
