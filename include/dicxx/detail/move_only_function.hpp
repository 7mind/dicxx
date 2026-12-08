// MoveOnlyFunction<R(Args...)>: what keeps a function that is called later and that need not be
// copyable, such as the release function of a Resource.
//
// It is std::move_only_function (P0288) where the standard library has one. The standard library
// of LLVM 23 has none; there it is replacement::MoveOnlyFunction, which has what the library
// uses of the standard one and does the same with it. The replacement is declared with every
// standard library, so that its tests run with each of them.
#pragma once

#include <concepts>
#include <cstddef>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

#include "dicxx/detail/config.hpp"

namespace dicxx::detail {

namespace replacement {

template <class Signature> class MoveOnlyFunction;

template <class F> inline constexpr bool is_move_only_function = false;
template <class Signature> inline constexpr bool is_move_only_function<MoveOnlyFunction<Signature>> = true;

// names_no_function tells whether a function is to be made from something that names none: a null
// pointer to a function or to a member, or an empty MoveOnlyFunction of another signature. What is
// made from it is empty, as a std::move_only_function is.
template <class F> constexpr bool names_no_function(const F& function) noexcept {
    if constexpr (std::is_pointer_v<F> || std::is_member_pointer_v<F>) {
        return function == nullptr;
    } else if constexpr (is_move_only_function<F>) {
        return !function;
    } else {
        return false;
    }
}

// MoveOnlyFunction<R(Args...)> is empty or owns a function object, which it calls as an lvalue
// with Args and whose result converts to R. It is moved and never copied. The function object is
// destroyed with it, or when another function or nullptr is assigned to it. Of the signatures of
// std::move_only_function only this form exists: no const, no reference qualifier, no noexcept.
//
// The function object lives in memory of its own: moving a MoveOnlyFunction moves no function
// object and throws nothing.
template <class R, class... Args> class MoveOnlyFunction<R(Args...)> {
  public:
    MoveOnlyFunction() noexcept = default;
    MoveOnlyFunction(std::nullptr_t) noexcept {}

    // A function object is taken by value: a copy of an lvalue, or what an rvalue was moved to.
    // When making that throws, no function exists and nothing is left to destroy.
    template <class F, class Kept = std::decay_t<F>>
        requires(!std::same_as<Kept, MoveOnlyFunction>) && std::is_invocable_r_v<R, Kept, Args...> &&
                std::is_invocable_r_v<R, Kept&, Args...>
    MoveOnlyFunction(F&& function) {
        static_assert(std::is_constructible_v<Kept, F>,
                      "dicxx: a function object is kept as a copy of what was given, or as what that was moved to, "
                      "and this one can be made in neither way");
        if (!names_no_function(function)) {
            call_ = std::make_unique<CallOf<Kept>>(std::forward<F>(function));
        }
    }

    MoveOnlyFunction(MoveOnlyFunction&&) noexcept = default;
    MoveOnlyFunction& operator=(MoveOnlyFunction&&) noexcept = default;
    MoveOnlyFunction& operator=(std::nullptr_t) noexcept {
        call_.reset();
        return *this;
    }

    // The conversion to bool tells whether there is a function to call.
    explicit operator bool() const noexcept { return call_ != nullptr; }
    friend bool operator==(const MoveOnlyFunction& function, std::nullptr_t) noexcept { return !function; }

    // The call of an empty MoveOnlyFunction is a violated precondition. std::move_only_function
    // leaves open what happens then; this one throws.
    R operator()(Args... args) {
        if (call_ == nullptr) {
            throw std::bad_function_call();
        }
        return call_->run(std::forward<Args>(args)...);
    }

  private:
    struct Call {
        virtual ~Call() = default;
        virtual R run(Args&&... args) = 0;
    };
    template <class F> struct CallOf final : Call {
        template <class Given> explicit CallOf(Given&& given) : function(std::forward<Given>(given)) {}
        R run(Args&&... args) override { return std::invoke_r<R>(function, std::forward<Args>(args)...); }

        F function;
    };

    std::unique_ptr<Call> call_;
};

}  // namespace replacement

#if DICXX_STD_MOVE_ONLY_FUNCTION
template <class Signature> using MoveOnlyFunction = std::move_only_function<Signature>;
#else
template <class Signature> using MoveOnlyFunction = replacement::MoveOnlyFunction<Signature>;
#endif

}  // namespace dicxx::detail
