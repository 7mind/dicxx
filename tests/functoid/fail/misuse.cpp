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

// two constructors with the annotation: only static reflection has that mistake to refuse
#if DICXX_REFLECTION
struct TwoMarked {
    [[=dicxx::inject]] TwoMarked(int) {}
    [[=dicxx::inject]] TwoMarked(long, long) {}
};
#endif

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
// the data members are those of the base class
struct BaseWithMember {
    int x;
};
struct AggregateOfItsBase : BaseWithMember {};
// the base class and the class itself have data members
struct AggregateWithMembersInBoth : BaseWithMember {
    int y;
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
#elif defined(MISUSE_AGGREGATE_OF_ITS_BASE)
auto f = dicxx::constructor<AggregateOfItsBase>();
#elif defined(MISUSE_AGGREGATE_WITH_MEMBERS_IN_BOTH)
auto f = dicxx::constructor<AggregateWithMembersInBoth>();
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
// a copy fits both, and C++ refuses to choose. The library must not choose either. Without static
// reflection the member alias dicxx_inject names the constructor, with the same outcome.
struct Ambiguous {
#if DICXX_REFLECTION
    [[=dicxx::inject]] explicit Ambiguous(Component) {}
#else
    using dicxx_inject = void(Component);
    explicit Ambiguous(Component) {}
#endif
    explicit Ambiguous(const Component&) {}
};
auto f = dicxx::constructor<Ambiguous>();
#elif defined(MISUSE_INJECT_NOT_A_SIGNATURE)
// the member alias dicxx_inject is a function type
struct Declares {
    using dicxx_inject = Component&;
    explicit Declares(Component&) {}
};
auto f = dicxx::constructor<Declares>();
#elif defined(MISUSE_INJECT_NO_SUCH_CONSTRUCTOR)
struct Declares {
    using dicxx_inject = void(Component&, int);
    explicit Declares(Component&) {}
};
auto f = dicxx::constructor<Declares>();
#elif defined(MISUSE_INJECT_A_PRIVATE_CONSTRUCTOR)
class Declares {
    explicit Declares(Component&) {}

  public:
    using dicxx_inject = void(Component&);
};
auto f = dicxx::constructor<Declares>();
#elif defined(MISUSE_INJECT_OF_THE_BASE)
// a derived class has the alias of its base, and not the constructor that the alias names
struct Declares {
    using dicxx_inject = void(Component&);
    explicit Declares(Component&) {}
};
struct Derived : Declares {
    Derived(Component& c, int) : Declares(c) {}
};
auto f = dicxx::constructor<Derived>();
#elif defined(MISUSE_INJECT_OTHER_MEMBERS)
// in an aggregate the alias repeats the types of the data members
struct Declares {
    using dicxx_inject = void(Component&, long);
    Component& component;
    int number;
};
auto f = dicxx::constructor<Declares>();
#elif defined(MISUSE_INJECT_FEWER_MEMBERS)
struct Declares {
    using dicxx_inject = void(Component&);
    Component& component;
    int number;
};
auto f = dicxx::constructor<Declares>();
#elif defined(MISUSE_INJECT_AN_EMPTY_NAME)
struct Declares {
    using dicxx_inject = void(dicxx::NamedParameter<Component&, "">);
    explicit Declares(Component&) {}
};
auto f = dicxx::constructor<Declares>();
#elif defined(MISUSE_INJECT_AN_RVALUE)
struct Declares {
    using dicxx_inject = void(Component&&);
    explicit Declares(Component&&) {}
};
auto f = dicxx::constructor<Declares>();
#elif defined(MISUSE_INJECT_A_VALUE_THAT_CANNOT_BE_COPIED)
// A parameter that is taken by value receives a copy of the component. The alias names the
// constructor and does not change what a parameter can receive: both frontends refuse the class.
struct Declares {
    using dicxx_inject = void(OnlyMovable);
    explicit Declares(OnlyMovable) {}
};
auto f = dicxx::constructor<Declares>();
#elif defined(MISUSE_INJECT_INTO_AN_ABSTRACT_CLASS)
struct Declares {
    using dicxx_inject = void(Component&);
    explicit Declares(Component&) {}
    virtual ~Declares() = default;
    virtual void run() = 0;
};
auto f = dicxx::constructor<Declares>();
#elif defined(MISUSE_NONE)
auto f = dicxx::functoid([](Component& c) { return c.value; });
#else
#error "define the case to compile"
#endif

}  // namespace misuse

int main() { return 0; }
