// A reference count that works during constant evaluation and is atomic at run time.
//
// Definitions are shared between modules, plans and locators, and modules are built by constexpr
// functions that the compiler may evaluate. std::shared_ptr is not usable there.
#pragma once

#include <atomic>
#include <utility>

namespace dicxx::detail {

template <class T> class Rc;

// Counted is the base of everything an Rc points to.
class Counted {
  public:
    constexpr Counted() = default;
    Counted(const Counted&) = delete;
    Counted& operator=(const Counted&) = delete;
    constexpr virtual ~Counted() = default;

  private:
    template <class T> friend class Rc;

    constexpr void retain() const noexcept {
        if consteval {
            ++references_;
        } else {
            std::atomic_ref<int>(references_).fetch_add(1, std::memory_order_relaxed);
        }
    }

    // release reports whether the last reference is gone.
    constexpr bool release() const noexcept {
        if consteval {
            return --references_ == 0;
        } else {
            return std::atomic_ref<int>(references_).fetch_sub(1, std::memory_order_acq_rel) == 1;
        }
    }

    mutable int references_ = 0;
};

// Rc is a shared, immutable object. Two Rc are equal when they point to the same object: that is
// the identity of a definition.
template <class T> class Rc {
  public:
    constexpr Rc() noexcept = default;
    constexpr Rc(const Rc& other) noexcept : object_(other.object_) { retain(); }
    constexpr Rc(Rc&& other) noexcept : object_(std::exchange(other.object_, nullptr)) {}
    template <class U>
        requires std::is_convertible_v<const U*, const T*>
    constexpr Rc(const Rc<U>& other) noexcept : object_(other.get()) {
        retain();
    }
    constexpr Rc& operator=(Rc other) noexcept {
        std::swap(object_, other.object_);
        return *this;
    }
    constexpr ~Rc() {
        if (object_ != nullptr && object_->release()) {
            delete object_;
        }
    }

    // make creates the object and the first reference to it.
    template <class... Args> static constexpr Rc make(Args&&... args) { return Rc(new T(std::forward<Args>(args)...)); }

    constexpr const T* get() const noexcept { return object_; }
    constexpr const T& operator*() const noexcept { return *object_; }
    constexpr const T* operator->() const noexcept { return object_; }
    constexpr explicit operator bool() const noexcept { return object_ != nullptr; }

    constexpr bool operator==(const Rc& other) const noexcept { return object_ == other.object_; }

  private:
    constexpr explicit Rc(const T* object) noexcept : object_(object) { retain(); }
    constexpr void retain() const noexcept {
        if (object_ != nullptr) {
            object_->retain();
        }
    }

    const T* object_ = nullptr;
};

}  // namespace dicxx::detail
