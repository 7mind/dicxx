// Probe: an argument that converts to anything, for nobody but the code that constructs with it.
//
// The frontend without static reflection reads the parameters of a constructor from what such an
// argument is converted to (probes/constructor_parameters.cpp). A constructor template with a
// constraint that asks what its argument converts to would accept the argument too, and the
// conversion that the constraint tried would be taken for a parameter. So the conversion
// functions are private, and the code that constructs is their friend. The program prints what
// that rests on, and where the two compilers differ:
//
//   - a private conversion function converts in an expression of a friend, and not for a type
//     trait, a concept of the standard library or a requirement that the class under construction
//     writes itself: Clang 23 and GCC 16 agree;
//   - whether the exception specification of a conversion is looked at when a constraint tried
//     the conversion and found it inaccessible: GCC 16.2 does not look, Clang 23 does. A note
//     that is made there (friend injection) is therefore no proof that a parameter has that type;
//   - a constructor whose parameter needs a conversion function that is deleted, beside a
//     constructor that takes any argument by an ellipsis: GCC 16.2 chooses the first, and the
//     construction is ill-formed; Clang 23 leaves the first aside and constructs by the second.
#include <concepts>
#include <cstdio>
#include <type_traits>

namespace probe {

struct Reader;

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnon-template-friend"
#pragma GCC diagnostic ignored "-Wsfinae-incomplete"
#endif
// Tried<Tag> declares a function that Noted<Tag> defines when it is instantiated.
template <class Tag> struct Tried {
    friend auto tried(Tried);
};
template <class Tag> struct Noted {
    friend auto tried(Tried<Tag>) { return true; }
    static constexpr bool done = true;
};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

// Argument<T> converts to a reference to anything but a T, whose copy constructor is then no way
// to construct one, and it converts for its friend alone. The exception specification of the
// conversion notes that it was looked at.
template <class T> class Argument {
    friend struct Reader;
    template <class U>
        requires(!std::same_as<std::remove_cv_t<U>, T>)
    operator U&() && noexcept(Noted<T>::done);
};

// Without<T> converts in the same way, and its conversion to an int is deleted.
template <class T> class Without {
    friend struct Reader;
    template <class U>
        requires(!std::same_as<std::remove_cv_t<U>, T> && !std::same_as<U, int>)
    operator U&() && noexcept;
    template <class U>
        requires std::same_as<U, int>
    operator U&() && = delete;
};

struct Config {};

// one constructor, and a template beside it whose constraint asks what the argument converts to
struct BesideAConcept {
    explicit BesideAConcept(Config&) {}
    template <std::convertible_to<int> Number> explicit BesideAConcept(Number&&) {}
};
struct BesideARequirement {
    explicit BesideARequirement(Config&) {}
    template <class Number>
        requires requires(Number&& number) { int(static_cast<Number&&>(number)); }
    explicit BesideARequirement(Number&&) {}
};
// the template alone
struct OnlyATemplate {
    template <std::convertible_to<int> Number> explicit OnlyATemplate(Number&&) {}
};
// a constructor that takes an int, and one that takes anything by an ellipsis
struct BesideAnEllipsis {
    explicit BesideAnEllipsis(int&) {}
    explicit BesideAnEllipsis(...) {}
};

// one constructor and nothing else
struct Plain {
    explicit Plain(Config&) {}
};

struct Reader {
    template <class T, class A> static constexpr bool constructs = requires { T(A{}); };
};

template <class T> constexpr bool noted() {
    return requires { tried(Tried<T>{}); };
}

// the constructions are asked for here, before the notes are read
inline constexpr bool in_a_friend = Reader::constructs<Plain, Argument<Plain>>;
inline constexpr bool beside_a_concept = Reader::constructs<BesideAConcept, Argument<BesideAConcept>>;
inline constexpr bool beside_a_requirement = Reader::constructs<BesideARequirement, Argument<BesideARequirement>>;
inline constexpr bool only_a_template = Reader::constructs<OnlyATemplate, Argument<OnlyATemplate>>;
inline constexpr bool without_the_conversion = Reader::constructs<BesideAnEllipsis, Without<BesideAnEllipsis>>;

}  // namespace probe

int main() {
    using namespace probe;
    const auto say = [](bool yes) { return yes ? "yes" : "no"; };
    std::printf("a private conversion converts in an expression of a friend: %s\n", say(in_a_friend));
    std::printf("for a type trait: %s\n", say(std::is_convertible_v<Argument<Plain>, int>));
    std::printf("for a concept of the standard library: %s\n", say(std::convertible_to<Argument<Plain>, int>));
    std::printf("a class with a constructor beside such a template is constructed: %s, %s\n", say(beside_a_concept),
                say(beside_a_requirement));
    std::printf("a class with such a template alone is constructed: %s\n", say(only_a_template));
    std::printf("the conversion that a constraint could not use is noted: with the template alone %s\n",
                say(noted<OnlyATemplate>()));
    std::printf("a constructor that needs a deleted conversion, beside one with an ellipsis, leaves the class constructible: %s\n",
                say(without_the_conversion));
    return in_a_friend && beside_a_concept && beside_a_requirement && !only_a_template ? 0 : 1;
}
