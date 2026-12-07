// Runs a functoid once outside a locator: the test supplies the addresses of the components.
#pragma once

#include <initializer_list>
#include <memory>
#include <new>
#include <vector>

#include "dicxx/functoid.hpp"

namespace support {

// Called is one run of a functoid. It owns what the run constructed.
template <class X> class Called {
  public:
    using Stored = dicxx::detail::stored_t<X>;

    Called(const dicxx::Functoid<X>& functoid, std::initializer_list<void*> components) {
        std::vector<void*> arguments(components);
        ok_ = functoid.provider().invoke(dicxx::Invocation{arguments.data(), &failure_}, storage_);
    }
    Called(const Called&) = delete;
    Called& operator=(const Called&) = delete;
    ~Called() {
        if (ok_) {
            std::destroy_at(&value());
        }
    }

    bool ok() const { return ok_; }
    const dicxx::Failure& failure() const { return failure_; }
    Stored& value() { return *std::launder(reinterpret_cast<Stored*>(storage_)); }
    const void* storage() const { return storage_; }

  private:
    alignas(Stored) unsigned char storage_[sizeof(Stored)];
    bool ok_ = false;
    dicxx::Failure failure_;
};

template <> class Called<void> {
  public:
    Called(const dicxx::Functoid<void>& functoid, std::initializer_list<void*> components) {
        std::vector<void*> arguments(components);
        ok_ = functoid.provider().invoke(dicxx::Invocation{arguments.data(), &failure_}, nullptr);
    }
    bool ok() const { return ok_; }
    const dicxx::Failure& failure() const { return failure_; }

  private:
    bool ok_ = false;
    dicxx::Failure failure_;
};

template <class X> Called(const dicxx::Functoid<X>&, std::initializer_list<void*>) -> Called<X>;

}  // namespace support
