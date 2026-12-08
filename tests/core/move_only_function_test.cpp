// The function wrapper that stands in for std::move_only_function where the standard library has
// none: dicxx/detail/move_only_function.hpp.
//
// The replacement is compiled and run here with every standard library, also where the library
// itself uses the standard one. A case that FUNCTION_TEST declares runs with the replacement and,
// where the standard library has std::move_only_function, once more with that: the two do the same
// in everything that the standard promises. What the replacement promises beyond that has cases
// of its own at the end.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "dicxx/detail/move_only_function.hpp"
#include "dicxx/resource.hpp"

namespace {

namespace replacement = dicxx::detail::replacement;

#if DICXX_STD_MOVE_ONLY_FUNCTION
#define STANDARD_FUNCTION_TEST(name) \
    TEST(name##_as_the_standard_one_does) { name##_with<std::move_only_function>(); }
#else
#define STANDARD_FUNCTION_TEST(name)
#endif

#define FUNCTION_TEST(name)                                         \
    template <template <class> class Function> void name##_with();  \
    TEST(name) { name##_with<replacement::MoveOnlyFunction>(); }    \
    STANDARD_FUNCTION_TEST(name)                                    \
    template <template <class> class Function> void name##_with()

// Tally counts what happens to the function objects of one case.
struct Tally {
    int alive = 0;
    int copies = 0;
    int moves = 0;
    int calls = 0;
};

// Counted is a function object that tells its tally when one is made, copied, moved, called and
// destroyed.
struct Counted {
    explicit Counted(Tally& counts) : tally(&counts) { ++tally->alive; }
    Counted(const Counted& other) : tally(other.tally) {
        ++tally->alive;
        ++tally->copies;
    }
    Counted(Counted&& other) noexcept : tally(other.tally) {
        ++tally->alive;
        ++tally->moves;
    }
    Counted& operator=(const Counted&) = delete;
    ~Counted() { --tally->alive; }

    int operator()(int number) {
        ++tally->calls;
        return number + 1;
    }

    Tally* tally;
};

// Grudging is a function object whose copy fails.
struct Grudging {
    explicit Grudging(Tally& counts) : tally(&counts) { ++tally->alive; }
    Grudging(const Grudging& other) : tally(other.tally) { throw std::runtime_error("the function cannot be copied"); }
    Grudging& operator=(const Grudging&) = delete;
    ~Grudging() { --tally->alive; }

    void operator()() {}

    Tally* tally;
};

// Qualified says which of its call operators was called.
struct Qualified {
    std::string_view operator()() & { return "an lvalue"; }
    std::string_view operator()() const& { return "a const lvalue"; }
    std::string_view operator()() && { return "an rvalue"; }
};

struct OnlyAsRvalue {
    void operator()() && {}
};

struct OnlyWhenConst {
    void operator()() const {}
};

// Door is a class with a member function that could be a release function.
struct Door {
    std::string name;
    bool open = true;

    void close() { open = false; }
    std::size_t letters() const { return name.size(); }
};

int twice(int number) { return 2 * number; }
int answer() { return 42; }

// what a function wrapper is, whichever it is
template <template <class> class Function> consteval bool has_the_properties() {
    using Plain = Function<void()>;
    // it is moved, which throws nothing, and never copied
    static_assert(!std::is_copy_constructible_v<Plain> && !std::is_copy_assignable_v<Plain>);
    static_assert(std::is_nothrow_move_constructible_v<Plain> && std::is_nothrow_move_assignable_v<Plain>);
    static_assert(std::is_nothrow_default_constructible_v<Plain>);
    static_assert(std::is_nothrow_constructible_v<Plain, std::nullptr_t>);
    static_assert(std::is_nothrow_assignable_v<Plain&, std::nullptr_t>);
    // it is made from what can be called with the arguments of the signature, as an lvalue and as
    // an rvalue, and whose result converts to the declared one; a result is dropped for void
    static_assert(std::is_constructible_v<Plain, void (*)()> && std::is_constructible_v<Plain, int (*)()>);
    static_assert(std::is_constructible_v<Plain, OnlyWhenConst>);
    static_assert(std::is_constructible_v<Plain, const OnlyWhenConst&>);
    static_assert(std::is_convertible_v<void (*)(), Plain>);
    static_assert(!std::is_constructible_v<Plain, int>);
    static_assert(!std::is_constructible_v<Plain, OnlyAsRvalue>);
    static_assert(!std::is_constructible_v<Function<int()>, void (*)()>);
    static_assert(!std::is_constructible_v<Function<void(int&)>, void (*)(int&&)>);
    static_assert(std::is_constructible_v<Function<void(int)>, void (*)(int&&)>);
    static_assert(std::is_constructible_v<Function<long(int)>, int (*)(int)>);
    return true;
}

static_assert(has_the_properties<replacement::MoveOnlyFunction>());
#if DICXX_STD_MOVE_ONLY_FUNCTION
static_assert(has_the_properties<std::move_only_function>());
// the library uses the standard one where there is one
static_assert(std::same_as<dicxx::detail::MoveOnlyFunction<void(int&)>, std::move_only_function<void(int&)>>);
#else
static_assert(std::same_as<dicxx::detail::MoveOnlyFunction<void(int&)>, replacement::MoveOnlyFunction<void(int&)>>);
#endif
static_assert(std::same_as<decltype(dicxx::Resource<int>::release), dicxx::detail::MoveOnlyFunction<void(int&)>>);

FUNCTION_TEST(a_function_made_from_nothing_is_empty) {
    Function<int(int)> by_default;
    Function<int(int)> from_braces = {};
    Function<int(int)> from_nullptr = nullptr;
    CHECK(!by_default);
    CHECK(!from_braces);
    CHECK(!from_nullptr);
    CHECK(by_default == nullptr);
    CHECK(nullptr == by_default);

    // a pointer that points to no function is no function, and neither is an empty function of
    // another signature
    int (*no_function)(int) = nullptr;
    Function<int(int)> from_a_null_pointer = no_function;
    CHECK(!from_a_null_pointer);
    void (Door::*no_member_function)() = nullptr;
    Function<void(Door&)> from_a_null_member_function = no_member_function;
    CHECK(!from_a_null_member_function);
    bool Door::*no_member = nullptr;
    Function<bool(const Door&)> from_a_null_member = no_member;
    CHECK(!from_a_null_member);
    Function<long(int)> from_an_empty_function = Function<int(int)>();
    CHECK(!from_an_empty_function);

    Function<int(int)> full = &twice;
    CHECK(static_cast<bool>(full));
    CHECK(full != nullptr);
    Function<long(int)> from_a_full_function = std::move(full);
    CHECK(static_cast<bool>(from_a_full_function));
    CHECK_EQ(from_a_full_function(4), 8L);
}

FUNCTION_TEST(a_function_object_that_can_only_be_moved_is_kept_and_called) {
    auto owned = std::make_unique<int>(40);
    Function<int(int)> add = [owned = std::move(owned)](int number) { return *owned + number; };
    REQUIRE(static_cast<bool>(add));
    CHECK_EQ(add(1), 41);
    CHECK_EQ(add(2), 42);

    // the function goes where it is moved to
    Function<int(int)> moved = std::move(add);
    REQUIRE(static_cast<bool>(moved));
    CHECK_EQ(moved(3), 43);
    Function<int(int)> assigned;
    assigned = std::move(moved);
    REQUIRE(static_cast<bool>(assigned));
    CHECK_EQ(assigned(4), 44);

    // also out of the function that made it, and into an aggregate, as a release function is
    const auto make = [](int base) -> Function<int(int)> {
        return [kept = std::make_unique<int>(base)](int number) { return *kept + number; };
    };
    struct Holder {
        int value;
        Function<int(int)> function;
    };
    Holder holder{1, make(10)};
    CHECK_EQ(holder.function(holder.value), 11);
    Holder braces{2, {}};
    CHECK(!braces.function);
}

FUNCTION_TEST(a_call_passes_its_arguments_and_its_result_as_the_signature_declares_them) {
    // a reference is the object of the caller
    Function<void(std::string&)> append = [](std::string& text) { text += "!"; };
    std::string text = "now";
    append(text);
    CHECK_EQ(text, "now!");

    // a value that can only be moved is moved in, and an rvalue arrives as one
    Function<int(std::unique_ptr<int>)> read = [](std::unique_ptr<int> number) { return *number; };
    CHECK_EQ(read(std::make_unique<int>(7)), 7);
    Function<std::string(std::string&&)> take = [](std::string&& from) { return std::move(from); };
    std::string given = "a text that is long enough to live outside the object of the string";
    CHECK_EQ(take(std::move(given)), "a text that is long enough to live outside the object of the string");

    // the result converts to the declared one, and is dropped when that is void
    Function<long(int)> widened = &twice;
    CHECK_EQ(widened(21), 42L);
    int calls = 0;
    Function<void()> dropped = [&calls] { return ++calls; };
    dropped();
    CHECK_EQ(calls, 1);
    Function<std::unique_ptr<int>()> made = [] { return std::make_unique<int>(5); };
    CHECK_EQ(*made(), 5);
    int target = 0;
    Function<int&()> referred = [&target]() -> int& { return target; };
    referred() = 9;
    CHECK_EQ(target, 9);
}

FUNCTION_TEST(a_function_object_is_called_as_an_lvalue_that_is_not_const) {
    Function<std::string_view()> which = Qualified{};
    CHECK_EQ(which(), "an lvalue");

    // so it may change between calls, and the next call sees it
    Function<int()> count = [calls = 0]() mutable { return ++calls; };
    CHECK_EQ(count(), 1);
    CHECK_EQ(count(), 2);
    Function<int()> moved = std::move(count);
    CHECK_EQ(moved(), 3);
}

FUNCTION_TEST(pointers_to_functions_and_to_members_are_functions) {
    Function<int(int)> function = &twice;
    CHECK_EQ(function(4), 8);
    Function<int()> decayed = answer;
    CHECK_EQ(decayed(), 42);
    Door door{"front", true};
    Function<std::size_t(const Door&)> of_a_const_object = &Door::letters;
    CHECK_EQ(of_a_const_object(door), 5u);
    Function<bool(const Door&)> member = &Door::open;
    CHECK(member(door));
    Function<void(Door&)> member_function = &Door::close;
    member_function(door);
    CHECK(!member(door));
}

FUNCTION_TEST(an_lvalue_is_copied_and_an_rvalue_is_moved_in) {
    Tally tally;
    {
        Counted original(tally);
        Function<int(int)> of_a_copy = original;
        CHECK_EQ(tally.copies, 1);
        CHECK_EQ(tally.alive, 2);
        CHECK_EQ(of_a_copy(1), 2);

        const Counted constant(tally);
        Function<int(int)> of_a_copy_of_a_constant = constant;
        CHECK_EQ(tally.copies, 2);
        CHECK_EQ(tally.alive, 4);

        Function<int(int)> of_an_rvalue = Counted(tally);
        CHECK_EQ(tally.copies, 2);
        CHECK(tally.moves >= 1);
        CHECK_EQ(tally.alive, 5);
        CHECK_EQ(of_an_rvalue(2), 3);
        CHECK_EQ(tally.calls, 2);
    }
    CHECK_EQ(tally.alive, 0);
}

FUNCTION_TEST(a_function_object_is_destroyed_with_its_function) {
    Tally tally;
    {
        Function<int(int)> function = Counted(tally);
        CHECK_EQ(tally.alive, 1);
        CHECK_EQ(function(1), 2);
        CHECK_EQ(tally.alive, 1);
    }
    CHECK_EQ(tally.alive, 0);

    // once, wherever the function was moved to in between
    {
        Function<int(int)> first = Counted(tally);
        Function<int(int)> second = std::move(first);
        Function<int(int)> third;
        third = std::move(second);
        CHECK_EQ(third(1), 2);
        CHECK(tally.alive >= 1);
    }
    CHECK_EQ(tally.alive, 0);
}

FUNCTION_TEST(a_function_object_is_destroyed_when_its_function_is_assigned_to) {
    Tally tally;
    Function<int(int)> emptied = Counted(tally);
    CHECK_EQ(tally.alive, 1);
    emptied = nullptr;
    CHECK_EQ(tally.alive, 0);
    CHECK(!emptied);

    Tally first;
    Tally second;
    Function<int(int)> function = Counted(first);
    function = Function<int(int)>(Counted(second));
    CHECK_EQ(first.alive, 0);
    CHECK_EQ(second.alive, 1);
    CHECK_EQ(function(1), 2);
    CHECK_EQ(second.calls, 1);
    CHECK_EQ(first.calls, 0);

    function = &twice;
    CHECK_EQ(second.alive, 0);
    CHECK_EQ(function(4), 8);
}

FUNCTION_TEST(a_function_object_whose_copy_fails_leaves_no_function) {
    Tally tally;
    Grudging original(tally);
    bool thrown = false;
    try {
        Function<void()> function = original;
        static_cast<void>(function);
    } catch (const std::runtime_error& error) {
        thrown = true;
        CHECK_EQ(std::string_view(error.what()), "the function cannot be copied");
    }
    CHECK(thrown);
    CHECK_EQ(tally.alive, 1);
}

FUNCTION_TEST(an_exception_of_the_call_reaches_the_caller) {
    Tally tally;
    {
        Function<int(int)> function = [counted = Counted(tally)](int number) mutable {
            if (number < 0) {
                throw std::out_of_range("a negative number");
            }
            return counted(number);
        };
        const int alive = tally.alive;
        bool thrown = false;
        try {
            function(-1);
        } catch (const std::out_of_range& error) {
            thrown = true;
            CHECK_EQ(std::string_view(error.what()), "a negative number");
        }
        CHECK(thrown);

        // the function is as it was: it keeps its function object, and the next call runs
        CHECK(static_cast<bool>(function));
        CHECK_EQ(tally.alive, alive);
        CHECK_EQ(function(1), 2);
        CHECK_EQ(tally.calls, 1);
    }
    CHECK_EQ(tally.alive, 0);

    // an argument that was moved in is destroyed all the same
    auto shared = std::make_shared<int>(1);
    Function<void(std::shared_ptr<int>)> refuse = [](std::shared_ptr<int>) { throw std::runtime_error("refused"); };
    bool refused = false;
    try {
        refuse(shared);
    } catch (const std::runtime_error&) {
        refused = true;
    }
    CHECK(refused);
    CHECK_EQ(shared.use_count(), 1L);
}

// ---- what the replacement promises and the standard leaves open ----

TEST(the_call_of_an_empty_replacement_throws) {
    const auto throws = [](replacement::MoveOnlyFunction<int(int)>& function) {
        try {
            function(1);
        } catch (const std::bad_function_call&) {
            return true;
        }
        return false;
    };
    replacement::MoveOnlyFunction<int(int)> by_default;
    CHECK(throws(by_default));

    replacement::MoveOnlyFunction<int(int)> emptied = &twice;
    CHECK(!throws(emptied));
    emptied = nullptr;
    CHECK(throws(emptied));

    replacement::MoveOnlyFunction<int(int)> moved_from = &twice;
    replacement::MoveOnlyFunction<int(int)> moved_to = std::move(moved_from);
    CHECK(throws(moved_from));
    CHECK(!throws(moved_to));

    int (*no_function)(int) = nullptr;
    replacement::MoveOnlyFunction<int(int)> from_a_null_pointer = no_function;
    CHECK(throws(from_a_null_pointer));
}

TEST(a_replacement_that_was_moved_from_is_empty) {
    Tally tally;
    replacement::MoveOnlyFunction<int(int)> from = Counted(tally);
    replacement::MoveOnlyFunction<int(int)> to = std::move(from);
    CHECK(!from);
    CHECK(static_cast<bool>(to));
    CHECK_EQ(tally.alive, 1);

    replacement::MoveOnlyFunction<int(int)> assigned;
    assigned = std::move(to);
    CHECK(!to);
    CHECK(static_cast<bool>(assigned));
    CHECK_EQ(tally.alive, 1);

    // a function that is moved to itself stays what it was
    replacement::MoveOnlyFunction<int(int)>& itself = assigned;
    assigned = std::move(itself);
    CHECK(static_cast<bool>(assigned));
    CHECK_EQ(assigned(1), 2);
    CHECK_EQ(tally.alive, 1);
}

// A function object that knows where it is.
struct Placed {
    const Placed* operator()() const { return this; }
    // large enough to be kept outside a function wrapper that keeps small objects in itself
    char filler[256] = {};
};

TEST(moving_a_replacement_moves_no_function_object) {
    Tally tally;
    replacement::MoveOnlyFunction<int(int)> from = Counted(tally);
    const int moves = tally.moves;
    replacement::MoveOnlyFunction<int(int)> to = std::move(from);
    replacement::MoveOnlyFunction<int(int)> assigned;
    assigned = std::move(to);
    CHECK_EQ(tally.moves, moves);
    CHECK_EQ(tally.copies, 0);

    replacement::MoveOnlyFunction<const Placed*()> placed = Placed{};
    const Placed* before = placed();
    replacement::MoveOnlyFunction<const Placed*()> moved = std::move(placed);
    CHECK(moved() == before);

    // so a function object whose move may throw is moved in once, and never again
    struct MayThrowWhenMoved {
        MayThrowWhenMoved() = default;
        MayThrowWhenMoved(MayThrowWhenMoved&&) noexcept(false) {}
        void operator()() {}
    };
    static_assert(!std::is_nothrow_move_constructible_v<MayThrowWhenMoved>);
    replacement::MoveOnlyFunction<void()> careful = MayThrowWhenMoved();
    static_assert(noexcept(replacement::MoveOnlyFunction<void()>(std::move(careful))));
    replacement::MoveOnlyFunction<void()> kept = std::move(careful);
    kept();
}

// ---- the release function of a Resource, whichever of the two it is ----

TEST(a_resource_keeps_a_release_function_that_can_only_be_moved) {
    std::string log;
    {
        auto note = std::make_unique<std::string>("released ");
        dicxx::Resource<std::string> resource{"the handle", [&log, note = std::move(note)](std::string& value) {
                                                  log += *note + value;
                                              }};
        REQUIRE(static_cast<bool>(resource.release));
        dicxx::Resource<std::string> moved = std::move(resource);
        REQUIRE(static_cast<bool>(moved.release));
        moved.release(moved.value);
    }
    CHECK_EQ(log, "released the handle");

    dicxx::Resource<int> nothing_to_release{1, {}};
    CHECK(!nothing_to_release.release);
    dicxx::Resource deduced{2, [](int&) {}};
    static_assert(std::same_as<decltype(deduced), dicxx::Resource<int>>);
    CHECK(static_cast<bool>(deduced.release));
    void (*no_release)(int&) = nullptr;
    dicxx::Resource<int> null_release{3, no_release};
    CHECK(!null_release.release);
}

}  // namespace
